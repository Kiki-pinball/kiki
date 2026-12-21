/* KIKI_CPU_DOMAIN_ANNOUNCED_CODE_WRITES: the kernel publishes guest-written
 * code with kiki_cpu_invalidate, so a backend may skip detecting the store
 * itself. Whatever a backend does with the flag, permissions stay enforced and
 * an announced write always takes effect; without the flag, the store alone
 * must be enough. */
#include "cpu/cpu.h"
#include "cpu/cpu_internal.h"
#include "cpu/cpu_dynarmic.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAGE_BYTES 4096u
#define CODE_ADDRESS UINT64_C(0x10000)  /* readable, writable, executable */
#define STORE_ADDRESS UINT64_C(0x20000) /* readable, executable */
#define MOV_R0_1 UINT32_C(0xe3a00001)
#define MOV_R0_2 UINT32_C(0xe3a00002)
#define STR_R1_AT_R2 UINT32_C(0xe5821000)

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #condition); \
    result = 1; goto cleanup; } } while (0)
#define OK(expression) CHECK((expression) == KIKI_CPU_OK)

static kiki_cpu_status_t set_gpr(kiki_cpu_t *cpu, uint32_t index, uint32_t value)
{
    return kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, index},
        &value, sizeof(value));
}

static uint32_t gpr(kiki_cpu_t *cpu, uint32_t index)
{
    uint32_t value = UINT32_MAX;
    (void)kiki_cpu_read_register(cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, index},
        &value, sizeof(value));
    return value;
}

static kiki_cpu_status_t run_one(kiki_cpu_t *cpu, uint64_t address)
{
    const kiki_cpu_run_t run = {address, address + 4, 0, 0};
    return kiki_cpu_execute(cpu, &run);
}

/* Run the code once so it is translated, then overwrite it from the guest. */
static int store_over_translated_code(bool announced)
{
    int result = 0;
    kiki_cpu_domain_t *domain = NULL;
    kiki_cpu_t *cpu = NULL;
    uint32_t word = MOV_R0_1;
    OK(kiki_cpu_domain_create_ex(kiki_cpu_dynarmic_backend(), KIKI_CPU_ARMV7,
        announced ? KIKI_CPU_DOMAIN_ANNOUNCED_CODE_WRITES : 0, &domain));
    OK(kiki_cpu_create(domain, &cpu));
    OK(kiki_cpu_map_anonymous(cpu, CODE_ADDRESS, PAGE_BYTES,
        KIKI_CPU_READ | KIKI_CPU_WRITE | KIKI_CPU_EXEC));
    OK(kiki_cpu_map_anonymous(cpu, STORE_ADDRESS, PAGE_BYTES,
        KIKI_CPU_READ | KIKI_CPU_EXEC));
    OK(kiki_cpu_write_memory(cpu, CODE_ADDRESS, &word, sizeof(word)));
    word = STR_R1_AT_R2;
    OK(kiki_cpu_write_memory(cpu, STORE_ADDRESS, &word, sizeof(word)));

    OK(run_one(cpu, CODE_ADDRESS));
    CHECK(gpr(cpu, 0) == 1);

    OK(set_gpr(cpu, 1, MOV_R0_2));
    OK(set_gpr(cpu, 2, (uint32_t)CODE_ADDRESS));
    OK(run_one(cpu, STORE_ADDRESS));
    OK(kiki_cpu_read_memory(cpu, CODE_ADDRESS, &word, sizeof(word)));
    CHECK(word == MOV_R0_2);
    if (announced) OK(kiki_cpu_invalidate(cpu, CODE_ADDRESS, sizeof(word)));
    OK(run_one(cpu, CODE_ADDRESS));
    CHECK(gpr(cpu, 0) == 2);

    /* The flag never relaxes permissions: read-only code still faults. */
    OK(set_gpr(cpu, 2, (uint32_t)STORE_ADDRESS));
    CHECK(run_one(cpu, STORE_ADDRESS) == KIKI_CPU_WRITE_PROTECTED);
    OK(kiki_cpu_read_memory(cpu, STORE_ADDRESS, &word, sizeof(word)));
    CHECK(word == STR_R1_AT_R2);

cleanup:
    kiki_cpu_destroy(cpu);
    if (domain) (void)kiki_cpu_domain_destroy(domain);
    return result;
}

static int domain_flags(void)
{
    int result = 0;
    kiki_cpu_domain_t *domain = NULL;
    CHECK(kiki_cpu_domain_create_ex(kiki_cpu_dynarmic_backend(), KIKI_CPU_ARMV7, 8u, &domain) ==
        KIKI_CPU_INVALID_ARGUMENT);
    OK(kiki_cpu_domain_create_ex(kiki_cpu_dynarmic_backend(), KIKI_CPU_ARMV7,
        KIKI_CPU_DOMAIN_ANNOUNCED_CODE_WRITES | KIKI_CPU_DOMAIN_SHARED_EXCLUSIVES, &domain));
    OK(kiki_cpu_domain_set_shared_exclusives(domain, false));
    CHECK(domain->flags == KIKI_CPU_DOMAIN_ANNOUNCED_CODE_WRITES);
    OK(kiki_cpu_domain_set_shared_exclusives(domain, true));
    CHECK(domain->flags ==
        (KIKI_CPU_DOMAIN_ANNOUNCED_CODE_WRITES | KIKI_CPU_DOMAIN_SHARED_EXCLUSIVES));

cleanup:
    if (domain) (void)kiki_cpu_domain_destroy(domain);
    return result;
}

static void zero_backing_cb(void *backing, size_t size, void *user)
{
    (void)user;
    memset(backing, 0, size);
}

static void write_word_backing_cb(void *backing, size_t size, void *user)
{
    uint32_t word = *(const uint32_t *)user;
    if (size >= sizeof(word)) memcpy(backing, &word, sizeof(word));
}

typedef struct {
    uint64_t target_address;
    uint32_t next_value;
    int calls;
} write_hook_state_t;

static bool write_hook_mutate_folded(kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
    (void)event;
    write_hook_state_t *state = (write_hook_state_t *)user;
    state->calls++;
    (void)kiki_cpu_write_memory(cpu, state->target_address, &state->next_value, sizeof(state->next_value));
    return false;
}

/* Verify IsReadOnlyMemory constant folding (triggered by PC-relative loads in
 * Dynarmic's A32ConstantMemoryReads pass) preserves coherence across host
 * writes, protect, unmap+remap, kiki_cpu_mutate_backing, peer-CPU writes and
 * writable aliases, borrowed R-- / R-X buffers, same-CPU host-backing aliases,
 * cross-page reads into adjacent RW pages, and mid-block MEMORY_WRITE hooks. */
static int readonly_constant_folding_coherence(void)
{
    int result = 0;
    kiki_cpu_domain_t *domain = NULL;
    kiki_cpu_t *cpu = NULL;
    kiki_cpu_t *peer = NULL;
    kiki_cpu_hook_t *write_hook = NULL;
    uint8_t *mutate_ram = (uint8_t *)calloc(1, PAGE_BYTES);
    uint8_t *peer_ram = (uint8_t *)calloc(1, PAGE_BYTES);
    uint8_t *borrowed_ro = (uint8_t *)calloc(1, PAGE_BYTES);
    uint8_t *borrowed_rx = (uint8_t *)calloc(1, PAGE_BYTES);
    uint8_t *aliased_ram = (uint8_t *)calloc(1, PAGE_BYTES);
    uint8_t *boundary_ro = (uint8_t *)calloc(1, PAGE_BYTES);
    uint8_t *boundary_rw = (uint8_t *)calloc(1, PAGE_BYTES);
    CHECK(mutate_ram && peer_ram && borrowed_ro && borrowed_rx && aliased_ram &&
        boundary_ro && boundary_rw);

    OK(kiki_cpu_domain_create_ex(kiki_cpu_dynarmic_backend(), KIKI_CPU_ARMV7,
        KIKI_CPU_DOMAIN_ANNOUNCED_CODE_WRITES, &domain));
    OK(kiki_cpu_create(domain, &cpu));
    OK(kiki_cpu_create(domain, &peer));

    /* Helper store gadget on both CPUs: 0x08000: str r1, [r2] */
    uint32_t st = STR_R1_AT_R2;
    OK(kiki_cpu_map_anonymous(cpu, 0x08000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_EXEC));
    OK(kiki_cpu_write_memory(cpu, 0x08000, &st, sizeof(st)));
    OK(kiki_cpu_map_anonymous(peer, 0x08000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_EXEC));
    OK(kiki_cpu_write_memory(peer, 0x08000, &st, sizeof(st)));

    /* 1. PC-relative literal pool in R-X anonymous code page:
     *    0x10000: ldr r0, [pc, #0]  (0xe59f0000 -> reads [0x10008])
     *    0x10004: nop               (0xe1a00000)
     *    0x10008: .word 0x11223344 */
    OK(kiki_cpu_map_anonymous(cpu, 0x10000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_EXEC));
    uint32_t prog[3] = { UINT32_C(0xe59f0000), UINT32_C(0xe1a00000), UINT32_C(0x11223344) };
    OK(kiki_cpu_write_memory(cpu, 0x10000, prog, sizeof(prog)));
    OK(run_one(cpu, 0x10000));
    CHECK(gpr(cpu, 0) == UINT32_C(0x11223344));

    /* Host write to folded RO literal pool must invalidate folded constant. */
    uint32_t v2 = UINT32_C(0x55667788);
    OK(kiki_cpu_write_memory(cpu, 0x10008, &v2, sizeof(v2)));
    OK(run_one(cpu, 0x10000));
    CHECK(gpr(cpu, 0) == v2);

    /* Protect RO -> RW -> guest write -> RO must invalidate folded constant. */
    OK(kiki_cpu_protect(cpu, 0x10000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_WRITE | KIKI_CPU_EXEC));
    OK(set_gpr(cpu, 1, UINT32_C(0x99aabbcc)));
    OK(set_gpr(cpu, 2, 0x10008));
    OK(run_one(cpu, 0x08000));
    OK(kiki_cpu_protect(cpu, 0x10000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_EXEC));
    OK(run_one(cpu, 0x10000));
    CHECK(gpr(cpu, 0) == UINT32_C(0x99aabbcc));

    /* 2. Unmap + remap folded R-- page via PC-relative load at 0x20ff8
     *    (PC+8 = 0x21000, crossing onto the separate R-- data page). */
    uint32_t ldr_pc0 = UINT32_C(0xe59f0000);
    OK(kiki_cpu_map_anonymous(cpu, 0x20000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_EXEC));
    OK(kiki_cpu_write_memory(cpu, 0x20ff8, &ldr_pc0, sizeof(ldr_pc0)));
    OK(kiki_cpu_map_anonymous(cpu, 0x21000, PAGE_BYTES, KIKI_CPU_READ));
    uint32_t d1 = UINT32_C(0xdeadbeef);
    OK(kiki_cpu_write_memory(cpu, 0x21000, &d1, sizeof(d1)));
    OK(run_one(cpu, 0x20ff8));
    CHECK(gpr(cpu, 0) == d1);
    OK(kiki_cpu_unmap(cpu, 0x21000, PAGE_BYTES));
    OK(kiki_cpu_map_anonymous(cpu, 0x21000, PAGE_BYTES, KIKI_CPU_READ));
    uint32_t d2 = UINT32_C(0xcafebabe);
    OK(kiki_cpu_write_memory(cpu, 0x21000, &d2, sizeof(d2)));
    OK(run_one(cpu, 0x20ff8));
    CHECK(gpr(cpu, 0) == d2);

    /* 3. kiki_cpu_mutate_backing (e.g. MADV_DONTNEED) zeroing a folded RO page
     *    must invalidate folded constants, and mutating a previously fetched
     *    executable page must invalidate translated code. */
    OK(kiki_cpu_unmap(cpu, 0x21000, PAGE_BYTES));
    memcpy(mutate_ram, &d1, sizeof(d1));
    OK(kiki_cpu_map_host_ram(cpu, 0x21000, PAGE_BYTES, KIKI_CPU_READ, mutate_ram));
    OK(run_one(cpu, 0x20ff8));
    CHECK(gpr(cpu, 0) == d1);
    OK(kiki_cpu_mutate_backing(cpu, mutate_ram, PAGE_BYTES, zero_backing_cb, NULL));
    OK(run_one(cpu, 0x20ff8));
    CHECK(gpr(cpu, 0) == 0u);
    OK(kiki_cpu_unmap(cpu, 0x21000, PAGE_BYTES));
    uint32_t exec_w1 = MOV_R0_1, exec_w2 = MOV_R0_2;
    memcpy(mutate_ram, &exec_w1, sizeof(exec_w1));
    OK(kiki_cpu_map_host_ram(cpu, 0x21000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_EXEC, mutate_ram));
    OK(run_one(cpu, 0x21000));
    CHECK(gpr(cpu, 0) == 1u);
    OK(kiki_cpu_mutate_backing(cpu, mutate_ram, PAGE_BYTES, write_word_backing_cb, &exec_w2));
    OK(run_one(cpu, 0x21000));
    CHECK(gpr(cpu, 0) == 2u);
    OK(kiki_cpu_mutate_backing(cpu, mutate_ram, PAGE_BYTES, write_word_backing_cb, &exec_w1));
    OK(run_one(cpu, 0x21000));
    CHECK(gpr(cpu, 0) == 1u);

    /* 4. Peer CPU coherence in the same domain:
     *    0x30ff8: ldr r0, [pc, #0] -> reads shared HOST_RAM page at 0x31000. */
    uint32_t p1 = UINT32_C(0x11111111), p2 = UINT32_C(0x22222222), p3 = UINT32_C(0x33333333);
    memcpy(peer_ram, &p1, sizeof(p1));
    OK(kiki_cpu_map_anonymous(cpu, 0x30000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_EXEC));
    OK(kiki_cpu_write_memory(cpu, 0x30ff8, &ldr_pc0, sizeof(ldr_pc0)));
    OK(kiki_cpu_map_host_ram(cpu, 0x31000, PAGE_BYTES, KIKI_CPU_READ, peer_ram));
    OK(kiki_cpu_map_host_ram(peer, 0x31000, PAGE_BYTES, KIKI_CPU_READ, peer_ram));
    OK(run_one(cpu, 0x30ff8));
    CHECK(gpr(cpu, 0) == p1);

    /* 4a. Peer host write while reader is idle must invalidate reader's fold. */
    OK(kiki_cpu_write_memory(peer, 0x31000, &p2, sizeof(p2)));
    OK(run_one(cpu, 0x30ff8));
    CHECK(gpr(cpu, 0) == p2);

    /* 4b. Peer maps the same backing RW and writes via guest store -> must
     *     invalidate reader's fold and prevent re-folding while RW alias lives. */
    OK(kiki_cpu_map_host_ram(peer, 0x35000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_WRITE, peer_ram));
    OK(set_gpr(peer, 1, p3));
    OK(set_gpr(peer, 2, 0x35000));
    OK(run_one(peer, 0x08000));
    OK(run_one(cpu, 0x30ff8));
    CHECK(gpr(cpu, 0) == p3);

    /* 5a. Non-HOST_RAM borrowed R-- buffer (kiki_cpu_map) must NOT be folded. */
    uint32_t b1 = UINT32_C(0x10101010), b2 = UINT32_C(0x20202020);
    memcpy(borrowed_ro, &b1, sizeof(b1));
    OK(kiki_cpu_map_anonymous(cpu, 0x40000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_EXEC));
    OK(kiki_cpu_write_memory(cpu, 0x40ff8, &ldr_pc0, sizeof(ldr_pc0)));
    OK(kiki_cpu_map(cpu, 0x41000, PAGE_BYTES, KIKI_CPU_READ, borrowed_ro));
    OK(run_one(cpu, 0x40ff8));
    CHECK(gpr(cpu, 0) == b1);
    memcpy(borrowed_ro, &b2, sizeof(b2)); /* direct host mutation without API write */
    OK(run_one(cpu, 0x40ff8));
    CHECK(gpr(cpu, 0) == b2);

    /* 5b. Non-HOST_RAM borrowed R-X mapping (e.g. MAP_SHARED file view) must NOT fold. */
    uint32_t rx_prog[3] = { UINT32_C(0xe59f0000), UINT32_C(0xe1a00000), b1 };
    memcpy(borrowed_rx, rx_prog, sizeof(rx_prog));
    OK(kiki_cpu_map(cpu, 0x44000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_EXEC, borrowed_rx));
    OK(run_one(cpu, 0x44000));
    CHECK(gpr(cpu, 0) == b1);
    memcpy(borrowed_rx + 8, &b2, sizeof(b2)); /* simulate external shared-file write */
    OK(run_one(cpu, 0x44000));
    CHECK(gpr(cpu, 0) == b2);

    /* 6. Same-CPU host-backing alias (HOST_RAM RO at 0x51000, RW at 0x52000)
     *    must invalidate on alias map and refuse folding while aliased. */
    uint32_t a1 = UINT32_C(0x33333333), a2 = UINT32_C(0x44444444);
    memcpy(aliased_ram, &a1, sizeof(a1));
    OK(kiki_cpu_map_anonymous(cpu, 0x50000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_EXEC));
    OK(kiki_cpu_write_memory(cpu, 0x50ff8, &ldr_pc0, sizeof(ldr_pc0)));
    OK(kiki_cpu_map_host_ram(cpu, 0x51000, PAGE_BYTES, KIKI_CPU_READ, aliased_ram));
    OK(run_one(cpu, 0x50ff8)); /* warm & fold 0x51000 */
    CHECK(gpr(cpu, 0) == a1);
    OK(kiki_cpu_map_host_ram(cpu, 0x52000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_WRITE, aliased_ram));
    OK(set_gpr(cpu, 1, a2));
    OK(set_gpr(cpu, 2, 0x52000));
    OK(run_one(cpu, 0x08000));
    OK(run_one(cpu, 0x50ff8));
    CHECK(gpr(cpu, 0) == a2);

    /* 7. Cross-page PC-relative read at 0x61ffe (ldr r0, [pc, #0xffe] at 0x60ff8)
     *    straddling RO 0x61000 into adjacent RW 0x62000 must NOT fold. */
    uint16_t lo = 0x1234u, hi1 = 0x5678u, hi2 = 0x9abcu;
    memcpy(boundary_ro + PAGE_BYTES - 2, &lo, sizeof(lo));
    memcpy(boundary_rw, &hi1, sizeof(hi1));
    uint32_t ldr_cross = UINT32_C(0xe59f0ffe); /* PC=0x61000 -> [0x61ffe] */
    OK(kiki_cpu_map_anonymous(cpu, 0x60000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_EXEC));
    OK(kiki_cpu_write_memory(cpu, 0x60ff8, &ldr_cross, sizeof(ldr_cross)));
    OK(kiki_cpu_map_host_ram(cpu, 0x61000, PAGE_BYTES, KIKI_CPU_READ, boundary_ro));
    OK(kiki_cpu_map_host_ram(cpu, 0x62000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_WRITE, boundary_rw));
    OK(run_one(cpu, 0x60ff8));
    CHECK(gpr(cpu, 0) == ((uint32_t)hi1 << 16 | lo));
    OK(set_gpr(cpu, 1, hi2));
    OK(set_gpr(cpu, 2, 0x62000));
    OK(run_one(cpu, 0x08000));
    OK(run_one(cpu, 0x60ff8));
    CHECK(gpr(cpu, 0) == ((uint32_t)hi2 << 16 | lo));

    /* 8. MEMORY_WRITE hook updating a previously folded RO page mid-block via
     *    kiki_cpu_write_memory: 0x70ff4: str r1, [r2]; 0x70ff8: ldr r0, [pc, #0] */
    uint32_t hook_prog[2] = { STR_R1_AT_R2, UINT32_C(0xe59f0000) };
    uint32_t h1 = UINT32_C(0xaaaa0001), h2 = UINT32_C(0xaaaa0002), h3 = UINT32_C(0xaaaa0003);
    OK(kiki_cpu_map_anonymous(cpu, 0x70000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_EXEC));
    OK(kiki_cpu_write_memory(cpu, 0x70ff4, hook_prog, sizeof(hook_prog)));
    OK(kiki_cpu_map_anonymous(cpu, 0x71000, PAGE_BYTES, KIKI_CPU_READ));
    OK(kiki_cpu_write_memory(cpu, 0x71000, &h1, sizeof(h1)));
    OK(kiki_cpu_map_anonymous(cpu, 0x72000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_WRITE));
    OK(set_gpr(cpu, 1, 0x1234));
    OK(set_gpr(cpu, 2, 0x72000));
    const kiki_cpu_run_t run_hook = {0x70ff4, 0x70ffc, 0, 0};
    OK(kiki_cpu_execute(cpu, &run_hook)); /* warm & fold [0x71000] = h1 */
    CHECK(gpr(cpu, 0) == h1);

    write_hook_state_t hook_state = { 0x71000, h2, 0 };
    OK(kiki_cpu_hook_add(cpu, KIKI_CPU_EVENT_MEMORY_WRITE, 0x72000, 0x73000,
        write_hook_mutate_folded, &hook_state, &write_hook));
    OK(kiki_cpu_execute(cpu, &run_hook));
    CHECK(hook_state.calls == 1);
    CHECK(gpr(cpu, 0) == h2);

    hook_state.next_value = h3;
    OK(kiki_cpu_execute(cpu, &run_hook));
    CHECK(hook_state.calls == 2);
    CHECK(gpr(cpu, 0) == h3);

cleanup:
    if (write_hook) kiki_cpu_hook_remove(write_hook);
    kiki_cpu_destroy(peer);
    kiki_cpu_destroy(cpu);
    if (domain) (void)kiki_cpu_domain_destroy(domain);
    free(mutate_ram);
    free(peer_ram);
    free(borrowed_ro);
    free(borrowed_rx);
    free(aliased_ram);
    free(boundary_ro);
    free(boundary_rw);
    return result;
}

static bool count_writes_cb(kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
    (void)cpu;
    (void)event;
    (*(int *)user)++;
    return false;
}

static int shared_address_space_coherence(void)
{
    int result = 0;
    kiki_cpu_domain_t *domain = NULL;
    kiki_cpu_t *cpu = NULL;
    kiki_cpu_t *peer = NULL;
    kiki_cpu_hook_t *watch = NULL;

    OK(kiki_cpu_domain_create_ex(kiki_cpu_dynarmic_backend(), KIKI_CPU_ARMV7,
        KIKI_CPU_DOMAIN_ANNOUNCED_CODE_WRITES | KIKI_CPU_DOMAIN_SHARED_ADDRESS_SPACE,
        &domain));
    OK(kiki_cpu_create(domain, &cpu));
    OK(kiki_cpu_create(domain, &peer));

    /* Mapping on cpu is immediately visible to peer; duplicate map rejects. */
    OK(kiki_cpu_map_anonymous(cpu, 0x10000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_EXEC));
    CHECK(kiki_cpu_map_anonymous(peer, 0x10000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_EXEC) ==
        KIKI_CPU_MAP_ERROR);
    OK(kiki_cpu_map_anonymous(cpu, 0x20000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_WRITE));

    /* 0x10000: ldr r0, [pc, #0] -> reads literal 0x10008 */
    uint32_t prog[3] = { UINT32_C(0xe59f0000), UINT32_C(0xe1a00000), UINT32_C(0x12345678) };
    OK(kiki_cpu_write_memory(cpu, 0x10000, prog, sizeof(prog)));
    OK(run_one(cpu, 0x10000));
    OK(run_one(peer, 0x10000));
    CHECK(gpr(cpu, 0) == UINT32_C(0x12345678));
    CHECK(gpr(peer, 0) == UINT32_C(0x12345678));

    /* Host write invalidates folded RO constant on BOTH cpu and peer. */
    uint32_t updated = UINT32_C(0x87654321);
    OK(kiki_cpu_write_memory(cpu, 0x10008, &updated, sizeof(updated)));
    OK(run_one(cpu, 0x10000));
    OK(run_one(peer, 0x10000));
    CHECK(gpr(cpu, 0) == updated);
    CHECK(gpr(peer, 0) == updated);

    /* Per-CPU MEMORY_WRITE watch fires ONLY for the hooked CPU while keeping
     * shared memory coherent for both. */
    uint32_t st = STR_R1_AT_R2;
    OK(kiki_cpu_map_anonymous(cpu, 0x30000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_EXEC));
    OK(kiki_cpu_write_memory(cpu, 0x30000, &st, sizeof(st)));
    int watch_hits = 0;
    OK(kiki_cpu_hook_add(cpu, KIKI_CPU_EVENT_MEMORY_WRITE, 0x20000, 0x21000,
        count_writes_cb, &watch_hits, &watch));
    OK(set_gpr(cpu, 1, 0xaaaa1111u));
    OK(set_gpr(cpu, 2, 0x20000));
    OK(run_one(cpu, 0x30000));
    CHECK(watch_hits == 1);
    OK(set_gpr(peer, 1, 0xbbbb2222u));
    OK(set_gpr(peer, 2, 0x20000));
    OK(run_one(peer, 0x30000));
    CHECK(watch_hits == 1);
    uint32_t observed = 0;
    OK(kiki_cpu_read_memory(cpu, 0x20000, &observed, sizeof(observed)));
    CHECK(observed == 0xbbbb2222u);

    /* Destroying peer keeps shared mappings alive for cpu. */
    kiki_cpu_destroy(peer);
    peer = NULL;
    OK(run_one(cpu, 0x10000));
    CHECK(gpr(cpu, 0) == updated);

    /* Unmap drops mapping cleanly. */
    OK(kiki_cpu_unmap(cpu, 0x10000, PAGE_BYTES));
    CHECK(run_one(cpu, 0x10000) == KIKI_CPU_FETCH_UNMAPPED);

cleanup:
    if (watch) kiki_cpu_hook_remove(watch);
    kiki_cpu_destroy(peer);
    kiki_cpu_destroy(cpu);
    if (domain) (void)kiki_cpu_domain_destroy(domain);
    return result;
}

int main(void)
{
    int failures = domain_flags();
    failures |= store_over_translated_code(false);
    failures |= store_over_translated_code(true);
    failures |= readonly_constant_folding_coherence();
    failures |= shared_address_space_coherence();
    if (failures) {
        fprintf(stderr, "ANNOUNCED CODE WRITES FAIL\n");
        return 1;
    }
    printf("ANNOUNCED CODE WRITES PASS\n");
    return 0;
}
