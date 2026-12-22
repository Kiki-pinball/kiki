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
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#include <unistd.h>
#endif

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

#ifdef _WIN32
typedef struct {
    kiki_cpu_t *cpu;
    volatile LONG *ready;
    HANDLE handle;
} stop_thread_ctx_t;

static DWORD WINAPI stop_cpu_delayed(LPVOID arg)
{
    stop_thread_ctx_t *ctx = (stop_thread_ctx_t *)arg;
    for (int i = 0; i < 5000 && InterlockedCompareExchange(ctx->ready, 0, 0) == 0; ++i)
        Sleep(1);
    Sleep(10);
    (void)kiki_cpu_request_stop(ctx->cpu);
    return 0;
}
#else
#include <stdatomic.h>
typedef struct {
    kiki_cpu_t *cpu;
    atomic_int *ready;
    pthread_t handle;
    int started;
} stop_thread_ctx_t;

static void *stop_cpu_delayed(void *arg)
{
    stop_thread_ctx_t *ctx = (stop_thread_ctx_t *)arg;
    for (int i = 0; i < 5000 && atomic_load(ctx->ready) == 0; ++i)
        usleep(1000);
    usleep(10000);
    (void)kiki_cpu_request_stop(ctx->cpu);
    return NULL;
}
#endif

static bool signal_stop_thread(kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
    (void)cpu;
    (void)event;
    stop_thread_ctx_t *ctx = (stop_thread_ctx_t *)user;
#ifdef _WIN32
    InterlockedExchange(ctx->ready, 1);
#else
    atomic_store(ctx->ready, 1);
#endif
    return false;
}

static uint32_t cpsr_reg(kiki_cpu_t *cpu)
{
    uint32_t value = 0;
    (void)kiki_cpu_read_register(cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0},
        &value, sizeof(value));
    return value;
}

static uint32_t pc_reg(kiki_cpu_t *cpu)
{
    uint32_t value = 0;
    (void)kiki_cpu_read_register(cpu, (kiki_cpu_register_t){KIKI_CPU_PC, 0},
        &value, sizeof(value));
    return value;
}

static bool count_svc_cb(kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
    (void)cpu;
    (void)event;
    (*(int *)user)++;
    return false;
}

typedef struct {
    int hits;
    uint32_t observed_r0;
    uint32_t observed_value;
} watch_inspect_t;

static bool inspect_watch_cb(kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
    watch_inspect_t *st = (watch_inspect_t *)user;
    st->hits++;
    st->observed_r0 = gpr(cpu, 0);
    st->observed_value = (uint32_t)event->value;
    return false;
}

static bool request_stop_on_write_cb(kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
    (void)event;
    (*(int *)user)++;
    (void)kiki_cpu_request_stop(cpu);
    return false;
}

/* Verify FastDispatch + RSB + LinkBlock obey instruction limits and
 * asynchronous stop requests with observable guest progress. */
static int fast_dispatch_halt_and_cycles(void)
{
    int result = 0;
    kiki_cpu_domain_t *domain = NULL;
    kiki_cpu_t *cpu = NULL;
    kiki_cpu_hook_t *progress_hook = NULL;
    kiki_cpu_hook_t *stop_hook = NULL;
#ifdef _WIN32
    volatile LONG ready1 = 0;
    stop_thread_ctx_t t1 = {NULL, &ready1, NULL};
#else
    atomic_int ready1 = 0;
    stop_thread_ctx_t t1 = {NULL, &ready1, 0, 0};
#endif
    OK(kiki_cpu_domain_create_ex(kiki_cpu_dynarmic_backend(), KIKI_CPU_ARMV7,
        KIKI_CPU_DOMAIN_ANNOUNCED_CODE_WRITES, &domain));
    OK(kiki_cpu_create(domain, &cpu));
    OK(kiki_cpu_map_anonymous(cpu, 0x10000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_EXEC));

    /* 0x10000: add r1, r1, #1 (0xe2811001); bx r0 (0xe12fff10)
     * 0x10008: add r1, r1, #1 (0xe2811001); b 0x10008 (0xeafffffd)
     * 0x10010: bl 0x10018 (0xeb000000); b 0x10010 (0xeafffffd)
     * 0x10018: add r1, r1, #1 (0xe2811001); bx lr (0xe12fff1e) */
    uint32_t prog[] = {
        UINT32_C(0xe2811001), UINT32_C(0xe12fff10),
        UINT32_C(0xe2811001), UINT32_C(0xeafffffd),
        UINT32_C(0xeb000000), UINT32_C(0xeafffffd),
        UINT32_C(0xe2811001), UINT32_C(0xe12fff1e),
    };
    OK(kiki_cpu_write_memory(cpu, 0x10000, prog, sizeof(prog)));

    /* 1. Counted indirect-branch loop must retire bounded iterations and stop. */
    OK(set_gpr(cpu, 0, 0x10000));
    OK(set_gpr(cpu, 1, 0));
    const kiki_cpu_run_t counted_indirect = {0x10000, 0, 0, 64};
    OK(kiki_cpu_execute(cpu, &counted_indirect));
    uint32_t iters = gpr(cpu, 1);
    CHECK(iters >= 16u && iters <= 64u);

    /* 2. Counted RSB hit loop (bl + bx lr) must also obey cycle budget. */
    OK(set_gpr(cpu, 1, 0));
    const kiki_cpu_run_t counted_rsb = {0x10010, 0, 0, 64};
    OK(kiki_cpu_execute(cpu, &counted_rsb));
    uint32_t rsb_iters = gpr(cpu, 1);
    CHECK(rsb_iters >= 8u && rsb_iters <= 64u);

    /* 3. Signal the stopper only after the first indirect branch reaches the
     * one-shot block. It jumps back to the uninstrumented loop at 0x10000. */
    uint32_t progress_prog[] = {
        UINT32_C(0xe3a00801), /* 0x10030: mov r0, #0x10000 */
        UINT32_C(0xe12fff10), /* 0x10034: bx r0 */
    };
    OK(kiki_cpu_write_memory(cpu, 0x10030, progress_prog, sizeof(progress_prog)));
    OK(kiki_cpu_hook_add(cpu, KIKI_CPU_EVENT_BLOCK, 0x10030, 0x10034,
        signal_stop_thread, &t1, &progress_hook));
    OK(set_gpr(cpu, 0, 0x10030));
    OK(set_gpr(cpu, 1, 0));
    const kiki_cpu_run_t uncounted_indirect = {0x10000, 0, 0, 0};
    t1.cpu = cpu;
#ifdef _WIN32
    t1.handle = CreateThread(NULL, 0, stop_cpu_delayed, &t1, 0, NULL);
    CHECK(t1.handle != NULL);
    OK(kiki_cpu_execute(cpu, &uncounted_indirect));
    CHECK(WaitForSingleObject(t1.handle, INFINITE) == WAIT_OBJECT_0);
    CloseHandle(t1.handle);
    t1.handle = NULL;
#else
    CHECK(pthread_create(&t1.handle, NULL, stop_cpu_delayed, &t1) == 0);
    t1.started = 1;
    OK(kiki_cpu_execute(cpu, &uncounted_indirect));
    pthread_join(t1.handle, NULL);
    t1.started = 0;
#endif
    kiki_cpu_hook_remove(progress_hook);
    progress_hook = NULL;
    CHECK(ready1 != 0);
    CHECK(gpr(cpu, 1) > 0u);

    /* 4. Counted direct-branch loop halts immediately inside ONE JIT run slice
     *    when halt_reason is set (via kiki_cpu_request_stop in MEMORY_WRITE hook).
     *    0x10020: str r1, [r4] (0xe5841000)
     *    0x10024: add r1, r1, #1 (0xe2811001)
     *    0x10028: b 0x10020 (0xeafffffc) */
    OK(kiki_cpu_map_anonymous(cpu, 0x20000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_WRITE));
    uint32_t direct_halt_prog[] = {
        UINT32_C(0xe5841000),
        UINT32_C(0xe2811001),
        UINT32_C(0xeafffffc),
    };
    OK(kiki_cpu_write_memory(cpu, 0x10020, direct_halt_prog, sizeof(direct_halt_prog)));
    int stop_hits = 0;
    OK(kiki_cpu_hook_add(cpu, KIKI_CPU_EVENT_MEMORY_WRITE, 0x20000, 0x21000,
        request_stop_on_write_cb, &stop_hits, &stop_hook));
    OK(set_gpr(cpu, 1, 0));
    OK(set_gpr(cpu, 4, 0x20000));
    const kiki_cpu_run_t counted_direct = {0x10020, 0, 0, UINT64_C(500000)};
    OK(kiki_cpu_execute(cpu, &counted_direct));
    kiki_cpu_hook_remove(stop_hook);
    stop_hook = NULL;
    /* Without LinkBlock halt_reason check in counted mode, all 500k instructions
     * (~166k iterations) would run; with it, execution halts right after iter 1. */
    CHECK(stop_hits == 1);
    CHECK(gpr(cpu, 1) == 1u);

cleanup:
    if (stop_hook) kiki_cpu_hook_remove(stop_hook);
    if (progress_hook) kiki_cpu_hook_remove(progress_hook);
#ifdef _WIN32
    if (t1.handle) {
        InterlockedExchange(&ready1, 1);
        WaitForSingleObject(t1.handle, 5000);
        CloseHandle(t1.handle);
    }
#else
    if (t1.started) { atomic_store(&ready1, 1); pthread_join(t1.handle, NULL); }
#endif
    kiki_cpu_destroy(cpu);
    if (domain) (void)kiki_cpu_domain_destroy(domain);
    return result;
}

/* Verify A32GetSetElimination + DCE with check_halt_on_memory_access preserves
 * faulting loads (even when their destination is overwritten!) and exact
 * pre-fault GPRs, CPSR/C/Q/GE flags, VFP/NEON registers, and Thumb IT state. */
static int precise_abort_get_set_elimination(void)
{
    int result = 0;
    kiki_cpu_domain_t *domain = NULL;
    kiki_cpu_t *cpu = NULL;
    kiki_cpu_hook_t *svc_hook = NULL;
    kiki_cpu_hook_t *write_hook = NULL;
    OK(kiki_cpu_domain_create_ex(kiki_cpu_dynarmic_backend(), KIKI_CPU_ARMV7,
        KIKI_CPU_DOMAIN_ANNOUNCED_CODE_WRITES, &domain));
    OK(kiki_cpu_create(domain, &cpu));
    OK(kiki_cpu_map_anonymous(cpu, 0x10000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_EXEC));
    OK(kiki_cpu_map_anonymous(cpu, 0x20000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_WRITE));

    int svc_hits = 0;
    OK(kiki_cpu_hook_add(cpu, KIKI_CPU_EVENT_SVC, 0, 0, count_svc_cb, &svc_hits, &svc_hook));

    /* 1. Overwritten load destination MUST NOT be dead-code-eliminated!
     *   0x10000: mov r0, #0x11   (0xe3a00011)
     *   0x10004: ldr r0, [r3]    (0xe5930000) -> faults (r3=0x40000 unmapped)
     *   0x10008: mov r0, #0x42   (0xe3a00042) -> overwrites load dest r0!
     *   0x1000c: str r0, [r4]    (0xe5840000) -> must NOT run! */
    uint32_t dead_load_prog[] = {
        UINT32_C(0xe3a00011),
        UINT32_C(0xe5930000),
        UINT32_C(0xe3a00042),
        UINT32_C(0xe5840000),
    };
    OK(kiki_cpu_write_memory(cpu, 0x10000, dead_load_prog, sizeof(dead_load_prog)));
    uint32_t sentinel = UINT32_C(0xfeedface);
    OK(kiki_cpu_write_memory(cpu, 0x20000, &sentinel, sizeof(sentinel)));
    OK(set_gpr(cpu, 0, 0x99u));
    OK(set_gpr(cpu, 3, 0x40000u));
    OK(set_gpr(cpu, 4, 0x20000u));
    const kiki_cpu_run_t run_dead_load = {0x10000, 0x10010, 0, 0};
    CHECK(kiki_cpu_execute(cpu, &run_dead_load) == KIKI_CPU_READ_UNMAPPED);
    CHECK(pc_reg(cpu) == 0x10004u);
    CHECK(gpr(cpu, 0) == 0x11u);
    uint32_t mem_after = 0;
    OK(kiki_cpu_read_memory(cpu, 0x20000, &mem_after, sizeof(mem_after)));
    CHECK(mem_after == sentinel);

    /* 2. ARM block: pre-fault GPR + CPSR NZCV/C/Q/GE + post-fault overwrite/store/SVC.
     *   0x10040: mov  r0, #0x11          (0xe3a00011)
     *   0x10044: adds r1, r0, #0         (0xe2901000) -> r1=0x11, Z=0, C=0
     *   0x10048: qadd r5, r6, r6         (0xe1065056) -> saturates 0x7fffffff -> Q=1
     *   0x1004c: ldr  r2, [r3]           (0xe5932000) -> faults
     *   0x10050: mov  r0, #0x22          (0xe3a00022)
     *   0x10054: subs r1, r1, r1         (0xe0511001) -> Z=1, C=1
     *   0x10058: str  r0, [r4]           (0xe5840000)
     *   0x1005c: svc  #0                 (0xef000000) */
    uint32_t arm_prog[] = {
        UINT32_C(0xe3a00011),
        UINT32_C(0xe2901000),
        UINT32_C(0xe1065056),
        UINT32_C(0xe5932000),
        UINT32_C(0xe3a00022),
        UINT32_C(0xe0511001),
        UINT32_C(0xe5840000),
        UINT32_C(0xef000000),
    };
    OK(kiki_cpu_write_memory(cpu, 0x10040, arm_prog, sizeof(arm_prog)));
    OK(set_gpr(cpu, 0, 0x99u));
    OK(set_gpr(cpu, 1, 0x88u));
    OK(set_gpr(cpu, 6, UINT32_C(0x7fffffff)));
    OK(set_gpr(cpu, 3, 0x40000u));
    OK(set_gpr(cpu, 4, 0x20000u));
    uint32_t init_cpsr = UINT32_C(0x60000010); /* Z=1, C=1, Q=0 before block */
    OK(kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0},
        &init_cpsr, sizeof(init_cpsr)));
    const kiki_cpu_run_t run_arm = {0x10040, 0x10060, 0, 0};
    CHECK(kiki_cpu_execute(cpu, &run_arm) == KIKI_CPU_READ_UNMAPPED);
    CHECK(pc_reg(cpu) == 0x1004cu);
    CHECK(gpr(cpu, 0) == 0x11u);
    CHECK(gpr(cpu, 1) == 0x11u);
    CHECK((cpsr_reg(cpu) & UINT32_C(0x60000000)) == 0u); /* Z=0, C=0 */
    CHECK((cpsr_reg(cpu) & UINT32_C(0x08000000)) != 0u); /* Q=1 preserved */
    OK(kiki_cpu_read_memory(cpu, 0x20000, &mem_after, sizeof(mem_after)));
    CHECK(mem_after == sentinel);
    CHECK(svc_hits == 0);

    /* 3. Thumb + IT block + overwritten destination load fault:
     *   0x10100: movs r0, #0x33          (0x2033) -> r0=0x33, Z=0
     *   0x10102: it   ne                 (0xbf18)
     *   0x10104: ldr  r0, [r3, #0]       (0x6818) -> executes (Z=0), faults!
     *   0x10106: movs r0, #0x00          (0x2000) -> post-fault overwrite + Z=1 */
    uint16_t thumb_prog[] = { 0x2033u, 0xbf18u, 0x6818u, 0x2000u };
    OK(kiki_cpu_write_memory(cpu, 0x10100, thumb_prog, sizeof(thumb_prog)));
    OK(set_gpr(cpu, 0, 0x77u));
    OK(set_gpr(cpu, 3, 0x40000u));
    uint32_t thumb_cpsr = UINT32_C(0x40000030); /* T=1, Z=1 */
    OK(kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0},
        &thumb_cpsr, sizeof(thumb_cpsr)));
    const kiki_cpu_run_t run_thumb = {0x10101, 0x10108, 0, 0};
    CHECK(kiki_cpu_execute(cpu, &run_thumb) == KIKI_CPU_READ_UNMAPPED);
    CHECK(pc_reg(cpu) == 0x10104u);
    CHECK(gpr(cpu, 0) == 0x33u);
    CHECK((cpsr_reg(cpu) & UINT32_C(0x40000000)) == 0u);

    /* 4. Exclusive load (LDREX) fault with overwritten destination:
     *   0x10140: mov   r0, #0xaa         (0xe3a000aa)
     *   0x10144: ldrex r0, [r3]          (0xe1930f9f) -> faults
     *   0x10148: mov   r0, #0xbb         (0xe3a000bb) */
    uint32_t ldrex_prog[] = {
        UINT32_C(0xe3a000aa),
        UINT32_C(0xe1930f9f),
        UINT32_C(0xe3a000bb),
    };
    OK(kiki_cpu_write_memory(cpu, 0x10140, ldrex_prog, sizeof(ldrex_prog)));
    uint32_t arm_cpsr = UINT32_C(0x00000010);
    OK(kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0},
        &arm_cpsr, sizeof(arm_cpsr)));
    OK(set_gpr(cpu, 3, 0x40000u));
    const kiki_cpu_run_t run_ldrex = {0x10140, 0x1014c, 0, 0};
    CHECK(kiki_cpu_execute(cpu, &run_ldrex) == KIKI_CPU_READ_UNMAPPED);
    CHECK(pc_reg(cpu) == 0x10144u);
    CHECK(gpr(cpu, 0) == 0xaau);

    /* 5. VFP overlapping S0/D0 write before faulting load + overwrite after load:
     *   0x10180: vmov s0, r0             (0xee000a10) -> d0.lo = 0x12345678
     *   0x10184: ldr  r2, [r3]           (0xe5932000) -> faults
     *   0x10188: vmov s0, r1             (0xee001a10) -> post-fault overwrite */
    uint32_t vfp_prog[] = {
        UINT32_C(0xee000a10),
        UINT32_C(0xe5932000),
        UINT32_C(0xee001a10),
    };
    OK(kiki_cpu_write_memory(cpu, 0x10180, vfp_prog, sizeof(vfp_prog)));
    OK(kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0},
        &arm_cpsr, sizeof(arm_cpsr)));
    OK(set_gpr(cpu, 0, UINT32_C(0x12345678)));
    OK(set_gpr(cpu, 1, UINT32_C(0x9abcdef0)));
    OK(set_gpr(cpu, 3, 0x40000u));
    uint64_t d0_init = 0;
    OK(kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_VECTOR64, 0},
        &d0_init, sizeof(d0_init)));
    const kiki_cpu_run_t run_vfp = {0x10180, 0x1018c, 0, 0};
    CHECK(kiki_cpu_execute(cpu, &run_vfp) == KIKI_CPU_READ_UNMAPPED);
    uint64_t d0_after = 0;
    OK(kiki_cpu_read_register(cpu, (kiki_cpu_register_t){KIKI_CPU_VECTOR64, 0},
        &d0_after, sizeof(d0_after)));
    CHECK((uint32_t)d0_after == UINT32_C(0x12345678));

    /* 6. Watched write callback observes pre-write r0=0x55 despite post-write
     *    overwrite mov r0, #0x66. */
    watch_inspect_t wi = {0, 0, 0};
    OK(kiki_cpu_hook_add(cpu, KIKI_CPU_EVENT_MEMORY_WRITE, 0x20000, 0x21000,
        inspect_watch_cb, &wi, &write_hook));
    uint32_t watch_prog[] = {
        UINT32_C(0xe3a00055), /* mov r0, #0x55 */
        UINT32_C(0xe5840000), /* str r0, [r4] */
        UINT32_C(0xe3a00066), /* mov r0, #0x66 */
        UINT32_C(0xe1a00000), /* nop */
    };
    OK(kiki_cpu_write_memory(cpu, 0x10200, watch_prog, sizeof(watch_prog)));
    OK(kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0},
        &arm_cpsr, sizeof(arm_cpsr)));
    OK(set_gpr(cpu, 4, 0x20000u));
    const kiki_cpu_run_t run_watch = {0x10200, 0x10210, 0, 0};
    OK(kiki_cpu_execute(cpu, &run_watch));
    CHECK(wi.hits == 1);
    CHECK(wi.observed_r0 == 0x55u);
    CHECK(wi.observed_value == 0x55u);
    CHECK(gpr(cpu, 0) == 0x66u);
    OK(kiki_cpu_read_memory(cpu, 0x20000, &mem_after, sizeof(mem_after)));
    CHECK(mem_after == 0x55u);

cleanup:
    if (write_hook) kiki_cpu_hook_remove(write_hook);
    if (svc_hook) kiki_cpu_hook_remove(svc_hook);
    kiki_cpu_destroy(cpu);
    if (domain) (void)kiki_cpu_domain_destroy(domain);
    return result;
}

/* Verify direct read-only page-table contract:
 * 1. Read-only pages allow 8/16/32/64-bit loads inline while writes still raise
 *    precise KIKI_CPU_WRITE_PROTECTED without mutating backing bytes.
 * 2. kiki_cpu_protect() toggling RO <-> RW updates bit 0 cleanly.
 * 3. Watched RW pages allow inline loads while writes still fire hooks.
 * 4. Odd-aligned host pointers fall back cleanly without crashing or corrupting. */
static int direct_ro_page_table_contract(void)
{
    int result = 0;
    kiki_cpu_domain_t *domain = NULL;
    kiki_cpu_t *cpu = NULL;
    kiki_cpu_hook_t *write_hook = NULL;
    static uint8_t odd_buf[PAGE_BYTES + 16];
    uint8_t *odd_host = odd_buf + (((uintptr_t)odd_buf & 1u) ? 0u : 1u);

    OK(kiki_cpu_domain_create_ex(kiki_cpu_dynarmic_backend(), KIKI_CPU_ARMV7, 0u, &domain));
    OK(kiki_cpu_create(domain, &cpu));
    OK(kiki_cpu_map_anonymous(cpu, 0x10000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_EXEC));
    OK(kiki_cpu_map_anonymous(cpu, 0x20000, PAGE_BYTES, KIKI_CPU_READ));
    OK(kiki_cpu_map_anonymous(cpu, 0x30000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_WRITE));
    memset(odd_host, 0, PAGE_BYTES);
    OK(kiki_cpu_map(cpu, 0x40000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_WRITE, odd_host));

    const uint64_t ro_seed = UINT64_C(0x1122334455667788);
    OK(kiki_cpu_write_memory(cpu, 0x20000, &ro_seed, sizeof(ro_seed)));
    const uint32_t odd_seed = UINT32_C(0xaabbccdd);
    OK(kiki_cpu_write_memory(cpu, 0x40000, &odd_seed, sizeof(odd_seed)));

    /* Dynamic-address 8/16/32/64-bit loads from [r4] so constant folding cannot
     * hide page-table lookup behavior:
     *   0x10000: ldrb r0, [r4]      (0xe5d40000)
     *   0x10004: ldrh r1, [r4, #2]  (0xe1d410b2)
     *   0x10008: ldr  r2, [r4, #4]  (0xe5942004)
     *   0x1000c: ldrd r6, r7, [r4]  (0xe1c460d0) */
    uint32_t read_prog[] = {
        UINT32_C(0xe5d40000),
        UINT32_C(0xe1d410b2),
        UINT32_C(0xe5942004),
        UINT32_C(0xe1c460d0),
    };
    OK(kiki_cpu_write_memory(cpu, 0x10000, read_prog, sizeof(read_prog)));
    OK(set_gpr(cpu, 4, 0x20000u));
    const kiki_cpu_run_t run_read = {0x10000, 0x10010, 0, 0};
    OK(kiki_cpu_execute(cpu, &run_read));
    CHECK(gpr(cpu, 0) == 0x88u);
    CHECK(gpr(cpu, 1) == 0x5566u);
    CHECK(gpr(cpu, 2) == UINT32_C(0x11223344));
    CHECK(gpr(cpu, 6) == UINT32_C(0x55667788));
    CHECK(gpr(cpu, 7) == UINT32_C(0x11223344));

    /* Store to RO page must fault with KIKI_CPU_WRITE_PROTECTED and preserve bytes:
     *   0x10020: str r0, [r4]       (0xe5840000) */
    uint32_t write_prog[] = {UINT32_C(0xe5840000)};
    OK(kiki_cpu_write_memory(cpu, 0x10020, write_prog, sizeof(write_prog)));
    OK(set_gpr(cpu, 0, UINT32_C(0xdeadbeef)));
    OK(set_gpr(cpu, 4, 0x20000u));
    const kiki_cpu_run_t run_write = {0x10020, 0x10024, 0, 0};
    CHECK(kiki_cpu_execute(cpu, &run_write) == KIKI_CPU_WRITE_PROTECTED);
    uint64_t ro_after = 0;
    OK(kiki_cpu_read_memory(cpu, 0x20000, &ro_after, sizeof(ro_after)));
    CHECK(ro_after == ro_seed);

    /* Toggle RO -> RW: same block must now write cleanly; toggle RW -> RO: faults again. */
    OK(kiki_cpu_protect(cpu, 0x20000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_WRITE));
    OK(set_gpr(cpu, 0, UINT32_C(0x13579bdf)));
    OK(set_gpr(cpu, 4, 0x20000u));
    OK(kiki_cpu_execute(cpu, &run_write));
    uint32_t rw_word = 0;
    OK(kiki_cpu_read_memory(cpu, 0x20000, &rw_word, sizeof(rw_word)));
    CHECK(rw_word == UINT32_C(0x13579bdf));

    OK(kiki_cpu_protect(cpu, 0x20000, PAGE_BYTES, KIKI_CPU_READ));
    OK(set_gpr(cpu, 0, UINT32_C(0x2468ace0)));
    OK(set_gpr(cpu, 4, 0x20000u));
    CHECK(kiki_cpu_execute(cpu, &run_write) == KIKI_CPU_WRITE_PROTECTED);
    OK(kiki_cpu_read_memory(cpu, 0x20000, &rw_word, sizeof(rw_word)));
    CHECK(rw_word == UINT32_C(0x13579bdf));

    /* Watched RW page: read returns current value, write triggers observer. */
    const uint32_t watch_seed = UINT32_C(0x76543210);
    OK(kiki_cpu_write_memory(cpu, 0x30000, &watch_seed, sizeof(watch_seed)));
    watch_inspect_t wi = {0, 0, 0};
    OK(kiki_cpu_hook_add(cpu, KIKI_CPU_EVENT_MEMORY_WRITE, 0x30000, 0x31000,
        inspect_watch_cb, &wi, &write_hook));
    OK(set_gpr(cpu, 4, 0x30000u));
    OK(kiki_cpu_execute(cpu, &run_read));
    CHECK(gpr(cpu, 6) == watch_seed);
    OK(set_gpr(cpu, 0, UINT32_C(0x01020304)));
    OK(set_gpr(cpu, 4, 0x30000u));
    OK(kiki_cpu_execute(cpu, &run_write));
    CHECK(wi.hits == 1);
    CHECK(wi.observed_value == UINT32_C(0x01020304));

    /* Odd-aligned host pointer: falls back cleanly for both loads and stores. */
    OK(set_gpr(cpu, 4, 0x40000u));
    OK(kiki_cpu_execute(cpu, &run_read));
    CHECK(gpr(cpu, 6) == odd_seed);
    OK(set_gpr(cpu, 0, UINT32_C(0x55aa55aa)));
    OK(set_gpr(cpu, 4, 0x40000u));
    OK(kiki_cpu_execute(cpu, &run_write));
    uint32_t odd_after = 0;
    OK(kiki_cpu_read_memory(cpu, 0x40000, &odd_after, sizeof(odd_after)));
    CHECK(odd_after == UINT32_C(0x55aa55aa));

cleanup:
    if (write_hook) kiki_cpu_hook_remove(write_hook);
    kiki_cpu_destroy(cpu);
    if (domain) (void)kiki_cpu_domain_destroy(domain);
    return result;
}

/* Verify active_mask ExclusiveMonitor (O(ceil(processor_count / 64) + active_slots))
 * across >64 processor slots and verify STREX respects announced_code_writes_ on RWX pages. */
static int exclusive_monitor_and_announced_strex(bool announced)
{
    int result = 0;
    kiki_cpu_domain_t *domain = NULL;
    kiki_cpu_t *cpus[66] = {NULL};
    const uint32_t flags = KIKI_CPU_DOMAIN_SHARED_ADDRESS_SPACE
        | (announced ? KIKI_CPU_DOMAIN_ANNOUNCED_CODE_WRITES : 0u);
    static uint8_t shared_code[PAGE_BYTES];
    static uint8_t shared_data[PAGE_BYTES];
    memset(shared_code, 0, sizeof(shared_code));
    memset(shared_data, 0, sizeof(shared_data));

    OK(kiki_cpu_domain_create_ex(kiki_cpu_dynarmic_backend(), KIKI_CPU_ARMV7, flags, &domain));
    for (int i = 0; i < 66; ++i)
        OK(kiki_cpu_create(domain, &cpus[i]));

    /* Use slot 0 (active_mask word 0, bit 0) and slot 65 (active_mask word 1, bit 1). */
    kiki_cpu_t *c0 = cpus[0];
    kiki_cpu_t *c65 = cpus[65];
    OK(kiki_cpu_map_host_ram(c0, 0x10000, PAGE_BYTES,
        KIKI_CPU_READ | KIKI_CPU_WRITE | KIKI_CPU_EXEC, shared_code));
    OK(kiki_cpu_map_host_ram(c0, 0x20000, PAGE_BYTES,
        KIKI_CPU_READ | KIKI_CPU_WRITE, shared_data));

    /* 0x10000: ldrex r0, [r4]           (0xe1940f9f)
     * 0x10004: strex r2, r1, [r4]       (0xe1842f91) */
    uint32_t ldrex_strex[] = {
        UINT32_C(0xe1940f9f),
        UINT32_C(0xe1842f91),
    };
    OK(kiki_cpu_write_memory(c0, 0x10000, ldrex_strex, sizeof(ldrex_strex)));
    uint32_t init_val = 10u;
    OK(kiki_cpu_write_memory(c0, 0x20000, &init_val, sizeof(init_val)));

    /* Uncontested LDREX+STREX on slot 65 succeeds (r2 == 0). */
    OK(set_gpr(c65, 4, 0x20000u));
    OK(set_gpr(c65, 1, 20u));
    const kiki_cpu_run_t run_both = {0x10000, 0x10008, 0, 0};
    OK(kiki_cpu_execute(c65, &run_both));
    CHECK(gpr(c65, 0) == 10u);
    CHECK(gpr(c65, 2) == 0u);
    uint32_t after = 0;
    OK(kiki_cpu_read_memory(c0, 0x20000, &after, sizeof(after)));
    CHECK(after == 20u);

    /* c65 marks reservation (LDREX only), then c0 does LDREX+STREX on same address ->
     * c65's subsequent STREX must fail (r2 == 1) and preserve c0's value (30). */
    const kiki_cpu_run_t run_ldrex = {0x10000, 0x10004, 0, 0};
    const kiki_cpu_run_t run_strex = {0x10004, 0x10008, 0, 0};
    OK(set_gpr(c65, 4, 0x20000u));
    OK(kiki_cpu_execute(c65, &run_ldrex));
    OK(set_gpr(c0, 4, 0x20000u));
    OK(set_gpr(c0, 1, 30u));
    OK(kiki_cpu_execute(c0, &run_both));
    CHECK(gpr(c0, 2) == 0u);
    OK(set_gpr(c65, 4, 0x20000u));
    OK(set_gpr(c65, 1, 40u));
    OK(kiki_cpu_execute(c65, &run_strex));
    CHECK(gpr(c65, 2) == 1u);
    OK(kiki_cpu_read_memory(c0, 0x20000, &after, sizeof(after)));
    CHECK(after == 30u);

    /* Host write clears reservation across word 1 (slot 65). */
    OK(set_gpr(c65, 4, 0x20000u));
    OK(kiki_cpu_execute(c65, &run_ldrex));
    uint32_t host_val = 30u; /* Same value to prove monitor.Clear(), not value mismatch! */
    OK(kiki_cpu_write_memory(c0, 0x20000, &host_val, sizeof(host_val)));
    OK(set_gpr(c65, 4, 0x20000u));
    OK(set_gpr(c65, 1, 50u));
    OK(kiki_cpu_execute(c65, &run_strex));
    CHECK(gpr(c65, 2) == 1u);

    /* STREX over translated code on RWX page:
     *   0x10100: mov r0, #1             (0xe3a00001) -> patched via STREX to mov r0, #2 (0xe3a00002) */
    uint32_t target_old = UINT32_C(0xe3a00001);
    uint32_t target_new = UINT32_C(0xe3a00002);
    OK(kiki_cpu_write_memory(c0, 0x10100, &target_old, sizeof(target_old)));
    const kiki_cpu_run_t run_target = {0x10100, 0x10104, 0, 0};
    OK(kiki_cpu_execute(c0, &run_target));
    CHECK(gpr(c0, 0) == 1u);

    OK(set_gpr(c0, 4, 0x10100u));
    OK(set_gpr(c0, 1, target_new));
    OK(kiki_cpu_execute(c0, &run_both));
    CHECK(gpr(c0, 2) == 0u);

    OK(kiki_cpu_execute(c0, &run_target));
    CHECK(gpr(c0, 0) == (announced ? 1u : 2u));
    if (announced) {
        OK(kiki_cpu_invalidate(c0, 0x10100, 4));
        OK(kiki_cpu_execute(c0, &run_target));
        CHECK(gpr(c0, 0) == 2u);
    }

cleanup:
    for (int i = 0; i < 66; ++i)
        if (cpus[i]) kiki_cpu_destroy(cpus[i]);
    if (domain) (void)kiki_cpu_domain_destroy(domain);
    return result;
}

/* Verify 4 KiB guest-page granularity within a 16 KiB aligned group (required
 * on 16 KiB host-page platforms such as Apple Silicon and 16K Linux ARM64):
 * mixed RO / RW / PROT_NONE / unmapped 4 KiB pages inside one 16 KiB block,
 * sub-16-KiB protect(), cross-4-KiB-page unaligned loads/stores, and partial
 * 4 KiB unmap + remap. */
static int sub_16k_page_granularity_contract(void)
{
    int result = 0;
    kiki_cpu_domain_t *domain = NULL;
    kiki_cpu_t *cpu = NULL;
    const uint32_t base16k = 0x80000u; /* 16 KiB aligned: 4 x 4 KiB pages */

    OK(kiki_cpu_domain_create_ex(kiki_cpu_dynarmic_backend(), KIKI_CPU_ARMV7,
        KIKI_CPU_DOMAIN_SHARED_ADDRESS_SPACE | KIKI_CPU_DOMAIN_ANNOUNCED_CODE_WRITES, &domain));
    OK(kiki_cpu_create(domain, &cpu));
    OK(kiki_cpu_map_anonymous(cpu, 0x10000, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_EXEC));
    /* Map 16 KiB as RW, then carve 4 distinct 4 KiB permissions inside it:
     *   +0x0000: RW
     *   +0x1000: RO
     *   +0x2000: PROT_NONE (0)
     *   +0x3000: unmapped */
    OK(kiki_cpu_map_anonymous(cpu, base16k, 4u * PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_WRITE));
    OK(kiki_cpu_protect(cpu, base16k + PAGE_BYTES, PAGE_BYTES, KIKI_CPU_READ));
    OK(kiki_cpu_protect(cpu, base16k + 2u * PAGE_BYTES, PAGE_BYTES, 0u));
    OK(kiki_cpu_unmap(cpu, base16k + 3u * PAGE_BYTES, PAGE_BYTES));

    const uint32_t seed0 = UINT32_C(0x11223344);
    const uint32_t seed1 = UINT32_C(0x55667788);
    OK(kiki_cpu_write_memory(cpu, base16k + PAGE_BYTES - 2u, &seed0, 2u));
    OK(kiki_cpu_write_memory(cpu, base16k + PAGE_BYTES, &seed1, sizeof(seed1)));

    /* 0x10000: ldr r0, [r4]
     * 0x10004: str r1, [r4] */
    uint32_t ldr_prog[] = {UINT32_C(0xe5940000)};
    uint32_t str_prog[] = {UINT32_C(0xe5841000)};
    OK(kiki_cpu_write_memory(cpu, 0x10000, ldr_prog, sizeof(ldr_prog)));
    OK(kiki_cpu_write_memory(cpu, 0x10010, str_prog, sizeof(str_prog)));
    const kiki_cpu_run_t run_ldr = {0x10000, 0x10004, 0, 0};
    const kiki_cpu_run_t run_str = {0x10010, 0x10014, 0, 0};

    /* Cross-4-KiB-page unaligned load spanning RW (+0x0ffe) -> RO (+0x1001) succeeds. */
    OK(set_gpr(cpu, 4, base16k + PAGE_BYTES - 2u));
    OK(kiki_cpu_execute(cpu, &run_ldr));
    CHECK(gpr(cpu, 0) == UINT32_C(0x77883344));

    /* Cross-4-KiB-page unaligned store spanning RW (+0x0ffe) -> RO (+0x1001) faults cleanly. */
    OK(set_gpr(cpu, 4, base16k + PAGE_BYTES - 2u));
    OK(set_gpr(cpu, 1, UINT32_C(0xdeadbeef)));
    CHECK(kiki_cpu_execute(cpu, &run_str) == KIKI_CPU_WRITE_PROTECTED);

    /* PROT_NONE 4 KiB page (+0x2000) faults with READ_PROTECTED; unmapped (+0x3000) faults READ_UNMAPPED. */
    OK(set_gpr(cpu, 4, base16k + 2u * PAGE_BYTES));
    CHECK(kiki_cpu_execute(cpu, &run_ldr) == KIKI_CPU_READ_PROTECTED);
    OK(set_gpr(cpu, 4, base16k + 3u * PAGE_BYTES));
    CHECK(kiki_cpu_execute(cpu, &run_ldr) == KIKI_CPU_READ_UNMAPPED);

    /* Remap the unmapped 4 KiB slice (+0x3000) as RW and verify store + load works without disturbing +0x2000. */
    OK(kiki_cpu_map_anonymous(cpu, base16k + 3u * PAGE_BYTES, PAGE_BYTES, KIKI_CPU_READ | KIKI_CPU_WRITE));
    OK(set_gpr(cpu, 4, base16k + 3u * PAGE_BYTES));
    OK(set_gpr(cpu, 1, UINT32_C(0xcafebabe)));
    OK(kiki_cpu_execute(cpu, &run_str));
    OK(set_gpr(cpu, 4, base16k + 3u * PAGE_BYTES));
    OK(kiki_cpu_execute(cpu, &run_ldr));
    CHECK(gpr(cpu, 0) == UINT32_C(0xcafebabe));
    OK(set_gpr(cpu, 4, base16k + 2u * PAGE_BYTES));
    CHECK(kiki_cpu_execute(cpu, &run_ldr) == KIKI_CPU_READ_PROTECTED);

cleanup:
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
    failures |= fast_dispatch_halt_and_cycles();
    failures |= precise_abort_get_set_elimination();
    failures |= direct_ro_page_table_contract();
    failures |= exclusive_monitor_and_announced_strex(false);
    failures |= exclusive_monitor_and_announced_strex(true);
    failures |= sub_16k_page_granularity_contract();
    if (failures) {
        fprintf(stderr, "ANNOUNCED CODE WRITES FAIL\n");
        return 1;
    }
    printf("ANNOUNCED CODE WRITES PASS\n");
    return 0;
}
