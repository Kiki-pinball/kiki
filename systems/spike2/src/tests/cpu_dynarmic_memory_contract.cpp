/* Direct Dynarmic memory-contract regressions:
 * 1. page_table_writable_bit inline read path (zero read callbacks on RO/watched
 *    entries), write callback enforcement on RO entries, and x64 ordered-load
 *    (LDA) safety on genuinely read-only OS pages (PAGE_READONLY / PROT_READ)
 *    plus 2-byte-aligned host backing.
 * 2. ExclusiveMonitor active_mask bitset invalidation across bitmap word
 *    boundaries (slots 0 and 65) with same-value stores, ClearProcessor, and
 *    Clear, without CPU-switch masking. */
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#else
#  include <sys/mman.h>
#endif

#include <dynarmic/common/map_jit_arena.h>
#include <dynarmic/common/spin_lock.h>
#include <dynarmic/interface/A32/a32.h>
#include <dynarmic/interface/A32/config.h>
#include <dynarmic/interface/exclusive_monitor.h>

namespace {

namespace A32 = Dynarmic::A32;
using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            return 1;                                                        \
        }                                                                    \
    } while (0)

constexpr size_t kPageSize = 4096;

struct HostPage {
    u8 *ptr = nullptr;

    bool alloc_rw()
    {
#if defined(_WIN32)
        ptr = static_cast<u8 *>(VirtualAlloc(nullptr, kPageSize,
            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        return ptr != nullptr;
#else
        void *p = mmap(nullptr, kPageSize, PROT_READ | PROT_WRITE,
            MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p == MAP_FAILED) return false;
        ptr = static_cast<u8 *>(p);
        return true;
#endif
    }

    bool protect_ro()
    {
#if defined(_WIN32)
        DWORD old = 0;
        return VirtualProtect(ptr, kPageSize, PAGE_READONLY, &old) != 0;
#else
        return mprotect(ptr, kPageSize, PROT_READ) == 0;
#endif
    }

    ~HostPage()
    {
        if (!ptr) return;
#if defined(_WIN32)
        VirtualFree(ptr, 0, MEM_RELEASE);
#else
        munmap(ptr, kPageSize);
#endif
    }
};

struct CountingCallbacks final : public A32::UserCallbacks {
    std::array<u8 *, A32::UserConfig::NUM_PAGE_TABLE_ENTRIES> backing{};
    std::array<u8 *, A32::UserConfig::NUM_PAGE_TABLE_ENTRIES> page_table{};
    u64 read_cb_count = 0;
    u64 write_cb_count = 0;
    bool allow_writes = false;

    void map_page(u32 vaddr, u8 *host, bool inline_read, bool inline_write)
    {
        const u32 page = vaddr >> 12;
        backing[page] = host;
        if (!inline_read) {
            page_table[page] = nullptr;
        } else if (inline_write) {
            page_table[page] = reinterpret_cast<u8 *>(
                reinterpret_cast<uintptr_t>(host) | uintptr_t{1});
        } else {
            page_table[page] = host;
        }
    }

    std::optional<u32> MemoryReadCode(A32::VAddr vaddr) override
    {
        u8 *base = backing[vaddr >> 12];
        if (!base) return std::nullopt;
        u32 word = 0;
        std::memcpy(&word, base + (vaddr & 0xfffu), sizeof(word));
        return word;
    }

    template<typename T> T read_cb(A32::VAddr vaddr)
    {
        ++read_cb_count;
        u8 *base = backing[vaddr >> 12];
        if (!base) return 0;
        T value = 0;
        std::memcpy(&value, base + (vaddr & 0xfffu), sizeof(value));
        return value;
    }

    template<typename T> void write_cb(A32::VAddr vaddr, T value)
    {
        ++write_cb_count;
        if (!allow_writes) return;
        u8 *base = backing[vaddr >> 12];
        if (base) std::memcpy(base + (vaddr & 0xfffu), &value, sizeof(value));
    }

    u8 MemoryRead8(A32::VAddr vaddr) override { return read_cb<u8>(vaddr); }
    u16 MemoryRead16(A32::VAddr vaddr) override { return read_cb<u16>(vaddr); }
    u32 MemoryRead32(A32::VAddr vaddr) override { return read_cb<u32>(vaddr); }
    u64 MemoryRead64(A32::VAddr vaddr) override { return read_cb<u64>(vaddr); }

    void MemoryWrite8(A32::VAddr vaddr, u8 v) override { write_cb(vaddr, v); }
    void MemoryWrite16(A32::VAddr vaddr, u16 v) override { write_cb(vaddr, v); }
    void MemoryWrite32(A32::VAddr vaddr, u32 v) override { write_cb(vaddr, v); }
    void MemoryWrite64(A32::VAddr vaddr, u64 v) override { write_cb(vaddr, v); }

    void InterpreterFallback(A32::VAddr, size_t) override {}
    void CallSVC(u32) override {}
    void ExceptionRaised(A32::VAddr, A32::Exception) override {}
    void AddTicks(u64) override {}
    u64 GetTicksRemaining() override { return 10000; }
};

int test_tagged_page_table_and_ordered_ro(void)
{
    HostPage code_page;
    HostPage ro_os_page;
    HostPage rw_page;
    CHECK(code_page.alloc_rw());
    CHECK(ro_os_page.alloc_rw());
    CHECK(rw_page.alloc_rw());

    /* Seed OS-level read-only page before locking host protection to PAGE_READONLY / PROT_READ. */
    const u64 ro_seed = UINT64_C(0x1122334455667788);
    std::memcpy(ro_os_page.ptr, &ro_seed, sizeof(ro_seed));
    CHECK(ro_os_page.protect_ro());

    /* 2-byte-aligned backing inside rw_page (offset +2) to exercise 2-byte alignment contract. */
    alignas(16) static u8 unaligned_storage[kPageSize + 16];
    std::memset(unaligned_storage, 0, sizeof(unaligned_storage));
    u8 *align2_backing = unaligned_storage + 2;
    const u32 align2_seed = UINT32_C(0x33445566);
    std::memcpy(align2_backing, &align2_seed, sizeof(align2_seed));

    /* Code block at 0x10000:
     *   0x10000: ldrb r0, [r4]         (0xe5d40000)
     *   0x10004: ldrh r1, [r4, #2]     (0xe1d410b2)
     *   0x10008: ldr  r2, [r4, #4]     (0xe5942004)
     *   0x1000c: ldrd r6, r7, [r4]     (0xe1c460d0)
     *   0x10010: svc  #0               (0xef000000) -> halts via callback? No, use step/cycles or bx lr?
     * Use bkpt #0 (0xe1200070) with ExceptionRaised calling HaltExecution. */
    struct StopCallbacks final : public A32::UserCallbacks {
        CountingCallbacks *inner = nullptr;
        A32::Jit *jit = nullptr;
        std::optional<u32> MemoryReadCode(A32::VAddr v) override { return inner->MemoryReadCode(v); }
        u8 MemoryRead8(A32::VAddr v) override { return inner->MemoryRead8(v); }
        u16 MemoryRead16(A32::VAddr v) override { return inner->MemoryRead16(v); }
        u32 MemoryRead32(A32::VAddr v) override { return inner->MemoryRead32(v); }
        u64 MemoryRead64(A32::VAddr v) override { return inner->MemoryRead64(v); }
        void MemoryWrite8(A32::VAddr v, u8 val) override { inner->MemoryWrite8(v, val); }
        void MemoryWrite16(A32::VAddr v, u16 val) override { inner->MemoryWrite16(v, val); }
        void MemoryWrite32(A32::VAddr v, u32 val) override { inner->MemoryWrite32(v, val); }
        void MemoryWrite64(A32::VAddr v, u64 val) override { inner->MemoryWrite64(v, val); }
        void InterpreterFallback(A32::VAddr, size_t) override { jit->HaltExecution(); }
        void CallSVC(u32) override { jit->HaltExecution(); }
        void ExceptionRaised(A32::VAddr, A32::Exception) override { jit->HaltExecution(); }
        void AddTicks(u64) override {}
        u64 GetTicksRemaining() override { return 10000; }
    };

    auto counts = std::make_unique<CountingCallbacks>();
    StopCallbacks cb;
    cb.inner = counts.get();

    counts->map_page(0x10000, code_page.ptr, true, false);
    counts->map_page(0x20000, ro_os_page.ptr, true, false);  /* bit 0 clear, OS PAGE_READONLY */
    counts->map_page(0x30000, rw_page.ptr, true, true);      /* bit 0 set, OS PAGE_READWRITE */
    counts->map_page(0x40000, align2_backing, true, true);   /* bit 0 set, 2-byte aligned */

    const u32 read_prog[] = {
        UINT32_C(0xe5d40000), /* ldrb r0, [r4] */
        UINT32_C(0xe1d410b2), /* ldrh r1, [r4, #2] */
        UINT32_C(0xe5942004), /* ldr  r2, [r4, #4] */
        UINT32_C(0xe1c460d0), /* ldrd r6, r7, [r4] */
        UINT32_C(0xef000000), /* svc #0 */
    };
    const u32 write_prog[] = {
        UINT32_C(0xe5840000), /* str r0, [r4] */
        UINT32_C(0xef000000), /* svc #0 */
    };
    const u32 lda_prog[] = {
        UINT32_C(0xe1940c9f), /* lda r0, [r4] (ARMv8 ordered acquire load) */
        UINT32_C(0xef000000), /* svc #0 */
    };
    const u32 stl_prog[] = {
        UINT32_C(0xe184fc90), /* stl r0, [r4] (ARMv8 ordered release store) */
        UINT32_C(0xef000000), /* svc #0 */
    };
    std::memcpy(code_page.ptr + 0x00, read_prog, sizeof(read_prog));
    std::memcpy(code_page.ptr + 0x20, write_prog, sizeof(write_prog));
    std::memcpy(code_page.ptr + 0x40, lda_prog, sizeof(lda_prog));
    std::memcpy(code_page.ptr + 0x60, stl_prog, sizeof(stl_prog));

    Dynarmic::ExclusiveMonitor monitor{4};
    A32::UserConfig conf;
    conf.callbacks = &cb;
    conf.global_monitor = &monitor;
    conf.arch_version = A32::ArchVersion::v8;
    conf.page_table = &counts->page_table;
    conf.page_table_writable_bit = true;
    conf.detect_misaligned_access_via_page_table = 16 | 32 | 64 | 128;
    conf.only_detect_misalignment_via_page_table_on_page_boundary = true;
    conf.check_halt_on_memory_access = true;
    conf.enable_cycle_counting = false;

    A32::Jit jit{conf};
    cb.jit = &jit;

    /* 1. Ordinary 8/16/32/64-bit loads from RO OS page MUST take inline path (0 read callbacks). */
    jit.Reset();
    jit.SetCpsr(0x10);
    jit.Regs()[4] = 0x20000u;
    jit.Regs()[15] = 0x10000u;
    jit.Run();
    CHECK(jit.Regs()[0] == 0x88u);
    CHECK(jit.Regs()[1] == 0x5566u);
    CHECK(jit.Regs()[2] == UINT32_C(0x11223344));
    CHECK(jit.Regs()[6] == UINT32_C(0x55667788));
    CHECK(jit.Regs()[7] == UINT32_C(0x11223344));
    CHECK(counts->read_cb_count == 0);
    CHECK(counts->write_cb_count == 0);

    /* 2. Store to RO OS page MUST route to write callback (1 write callback, no crash). */
    jit.Reset();
    jit.SetCpsr(0x10);
    jit.Regs()[0] = UINT32_C(0xdeadbeef);
    jit.Regs()[4] = 0x20000u;
    jit.Regs()[15] = 0x10020u;
    jit.Run();
    CHECK(counts->write_cb_count == 1);

    /* 3. Ordered load (LDA) from OS PAGE_READONLY page MUST NOT crash; on x64 it
     *    must fall back to the ordered read callback instead of executing LOCK XADD. */
    jit.Reset();
    jit.SetCpsr(0x10);
    jit.Regs()[4] = 0x20000u;
    jit.Regs()[15] = 0x10040u;
    jit.Run();
    CHECK(jit.Regs()[0] == UINT32_C(0x55667788));
#if defined(__x86_64__) || defined(_M_X64)
    CHECK(counts->read_cb_count == 1);
#endif

    /* 4. Inline RW store + load MUST incur 0 read callbacks and 0 write callbacks. */
    const u64 prev_reads = counts->read_cb_count;
    const u64 prev_writes = counts->write_cb_count;
    jit.Reset();
    jit.SetCpsr(0x10);
    jit.Regs()[0] = UINT32_C(0x13579bdf);
    jit.Regs()[4] = 0x30000u;
    jit.Regs()[15] = 0x10020u;
    jit.Run();
    CHECK(counts->write_cb_count == prev_writes);
    jit.Reset();
    jit.SetCpsr(0x10);
    jit.Regs()[4] = 0x30000u;
    jit.Regs()[15] = 0x10000u;
    jit.Run();
    CHECK(jit.Regs()[6] == UINT32_C(0x13579bdf));
    CHECK(counts->read_cb_count == prev_reads);

    /* 5. Ordered load (LDA) and store (STL) on 2-byte-aligned backing MUST succeed
     *    cleanly on both x64 and ARM64 (falling back on ARM64 when unaligned). */
    const u64 pre_align_reads = counts->read_cb_count;
    const u64 pre_align_writes = counts->write_cb_count;
    counts->allow_writes = true;
    jit.Reset();
    jit.SetCpsr(0x10);
    jit.Regs()[4] = 0x40000u;
    jit.Regs()[15] = 0x10040u;
    jit.Run();
    CHECK(jit.Regs()[0] == align2_seed);
    jit.Reset();
    jit.SetCpsr(0x10);
    jit.Regs()[0] = UINT32_C(0x778899aa);
    jit.Regs()[4] = 0x40000u;
    jit.Regs()[15] = 0x10060u;
    jit.Run();
    u32 align2_after = 0;
    std::memcpy(&align2_after, align2_backing, sizeof(align2_after));
    CHECK(align2_after == UINT32_C(0x778899aa));
#if defined(__aarch64__) || defined(_M_ARM64)
    CHECK(counts->read_cb_count == pre_align_reads + 1);
    CHECK(counts->write_cb_count == pre_align_writes + 1);
#else
    (void)pre_align_reads;
    (void)pre_align_writes;
#endif

    return 0;
}

int test_exclusive_monitor_multi_word(void)
{
    Dynarmic::ExclusiveMonitor monitor{256};
    constexpr u64 kAddr = 0x20000u;
    u32 mem = 0x42424242u;

    /* Same-value peer invalidation: slot 65 (word 1) holds reservation; slot 0 (word 0)
     * commits the SAME value -> slot 65's reservation MUST be cleared by CheckAndClear(). */
    CHECK(monitor.ReadAndMark<u32>(65, kAddr, [&]() { return mem; }) == 0x42424242u);
    CHECK(monitor.ReadAndMark<u32>(0, kAddr, [&]() { return mem; }) == 0x42424242u);
    CHECK(monitor.DoExclusiveOperation<u32>(0, kAddr, [&](u32 expected) {
        return expected == mem; /* writes same value */
    }));
    CHECK(!monitor.DoExclusiveOperation<u32>(65, kAddr, [&](u32 expected) {
        return expected == mem;
    }));

    /* Symmetric direction: slot 0 holds reservation; slot 65 commits SAME value ->
     * slot 0's reservation MUST be cleared by CheckAndClear(). */
    CHECK(monitor.ReadAndMark<u32>(0, kAddr, [&]() { return mem; }) == 0x42424242u);
    CHECK(monitor.ReadAndMark<u32>(65, kAddr, [&]() { return mem; }) == 0x42424242u);
    CHECK(monitor.DoExclusiveOperation<u32>(65, kAddr, [&](u32 expected) {
        return expected == mem;
    }));
    CHECK(!monitor.DoExclusiveOperation<u32>(0, kAddr, [&](u32 expected) {
        return expected == mem;
    }));

    /* ClearProcessor(65) clears only slot 65 and preserves slot 0. */
    CHECK(monitor.ReadAndMark<u32>(0, kAddr, [&]() { return mem; }) == 0x42424242u);
    CHECK(monitor.ReadAndMark<u32>(65, kAddr, [&]() { return mem; }) == 0x42424242u);
    monitor.ClearProcessor(65);
    CHECK(!monitor.DoExclusiveOperation<u32>(65, kAddr, [&](u32 expected) {
        return expected == mem;
    }));
    CHECK(monitor.DoExclusiveOperation<u32>(0, kAddr, [&](u32 expected) {
        return expected == mem;
    }));

    /* Clear() clears reservations in upper bitmap words (slot 65 and slot 255). */
    CHECK(monitor.ReadAndMark<u32>(65, kAddr, [&]() { return mem; }) == 0x42424242u);
    CHECK(monitor.ReadAndMark<u32>(255, kAddr + 64, [&]() { return mem; }) == 0x42424242u);
    monitor.Clear();
    CHECK(!monitor.DoExclusiveOperation<u32>(65, kAddr, [&](u32 expected) {
        return expected == mem;
    }));
    CHECK(!monitor.DoExclusiveOperation<u32>(255, kAddr + 64, [&](u32 expected) {
        return expected == mem;
    }));

    return 0;
}

int test_map_jit_range_allocator(void)
{
    /* Verify macOS shared MAP_JIT range suballocator logic (16 KiB alignment,
     * splitting, coalescing across both neighbors, reuse, and exhaustion). */
    constexpr size_t kPage16k = 16384u;
    constexpr size_t kArena = 256u * kPage16k; /* 4 MiB test arena */
    Dynarmic::Common::MapJitRangeAllocator alloc{kArena};

    /* 4 KiB request (e.g. SpinLock) rounds up to 16 KiB host page. */
    auto a = alloc.Allocate(4096u, kPage16k);
    CHECK(a.has_value() && a->offset == 0u && a->size == kPage16k);

    auto b = alloc.Allocate(100u * kPage16k, kPage16k);
    auto c = alloc.Allocate(100u * kPage16k, kPage16k);
    CHECK(b.has_value() && b->offset == kPage16k && b->size == 100u * kPage16k);
    CHECK(c.has_value() && c->offset == 101u * kPage16k && c->size == 100u * kPage16k);
    CHECK(alloc.UsedBytes() == 201u * kPage16k);

    /* Request exceeding remaining 55 pages must fail cleanly without corrupting state. */
    CHECK(!alloc.Allocate(56u * kPage16k, kPage16k).has_value());

    /* Free a, then c, then b -> must coalesce all three + tail back into 1 full free range! */
    alloc.Free(a->offset, a->size);
    CHECK(alloc.FreeBlockCount() == 2u);
    alloc.Free(c->offset, c->size);
    CHECK(alloc.FreeBlockCount() == 2u); /* c coalesced with tail */
    alloc.Free(b->offset, b->size);
    CHECK(alloc.UsedBytes() == 0u);
    CHECK(alloc.FreeBlockCount() == 1u);

    /* Full arena allocation now succeeds again. */
    auto full = alloc.Allocate(kArena, kPage16k);
    CHECK(full.has_value() && full->offset == 0u && full->size == kArena);
    CHECK(alloc.FreeBlockCount() == 0u);
    alloc.Free(full->offset, full->size);
    CHECK(alloc.FreeBlockCount() == 1u);
    return 0;
}

int test_dual_simultaneous_jit_instances(void)
{
    /* Exercise two live A32::Jit instances alongside Dynarmic::SpinLock in the
     * same process (validating single-MAP_JIT shared arena behavior under
     * Apple Hardened Runtime on both macOS ARM64 and macOS Intel). */
    Dynarmic::SpinLock spin_lock;
    spin_lock.Lock();
    spin_lock.Unlock();

    HostPage code_a;
    HostPage code_b;
    CHECK(code_a.alloc_rw());
    CHECK(code_b.alloc_rw());
    const u32 prog_a[2] = { 0xe3a0002au, 0xef000000u }; /* mov r0, #42 ; svc #0 */
    const u32 prog_b[2] = { 0xe3a00063u, 0xef000000u }; /* mov r0, #99 ; svc #0 */
    std::memcpy(code_a.ptr, prog_a, sizeof(prog_a));
    std::memcpy(code_b.ptr, prog_b, sizeof(prog_b));

    struct SimpleCb final : public A32::UserCallbacks {
        u8 *code = nullptr;
        A32::Jit *jit = nullptr;
        std::optional<u32> MemoryReadCode(A32::VAddr v) override {
            if (v < 0x10000u || v + 4u > 0x11000u) return std::nullopt;
            u32 w = 0;
            std::memcpy(&w, code + (v - 0x10000u), sizeof(w));
            return w;
        }
        u8 MemoryRead8(A32::VAddr) override { return 0; }
        u16 MemoryRead16(A32::VAddr) override { return 0; }
        u32 MemoryRead32(A32::VAddr) override { return 0; }
        u64 MemoryRead64(A32::VAddr) override { return 0; }
        void MemoryWrite8(A32::VAddr, u8) override {}
        void MemoryWrite16(A32::VAddr, u16) override {}
        void MemoryWrite32(A32::VAddr, u32) override {}
        void MemoryWrite64(A32::VAddr, u64) override {}
        void InterpreterFallback(A32::VAddr, size_t) override { jit->HaltExecution(); }
        void CallSVC(u32) override { jit->HaltExecution(); }
        void ExceptionRaised(A32::VAddr, A32::Exception) override { jit->HaltExecution(); }
        void AddTicks(u64) override {}
        u64 GetTicksRemaining() override { return 1000; }
    };

    SimpleCb cb_a;
    SimpleCb cb_b;
    cb_a.code = code_a.ptr;
    cb_b.code = code_b.ptr;

    A32::UserConfig cfg_a{};
    cfg_a.callbacks = &cb_a;
    cfg_a.code_cache_size = 4u * 1024u * 1024u;
    A32::UserConfig cfg_b{};
    cfg_b.callbacks = &cb_b;
    cfg_b.code_cache_size = 4u * 1024u * 1024u;

    A32::Jit jit_a{cfg_a};
    A32::Jit jit_b{cfg_b};
    cb_a.jit = &jit_a;
    cb_b.jit = &jit_b;

    jit_a.SetCpsr(0x10);
    jit_a.Regs()[15] = 0x10000u;
    jit_b.SetCpsr(0x10);
    jit_b.Regs()[15] = 0x10000u;
    jit_a.Run();
    jit_b.Run();
    CHECK(jit_a.Regs()[0] == 42u);
    CHECK(jit_b.Regs()[0] == 99u);

    jit_a.ClearCache();
    jit_b.ClearCache();
    jit_a.Reset();
    jit_b.Reset();
    jit_a.SetCpsr(0x10);
    jit_a.Regs()[15] = 0x10000u;
    jit_b.SetCpsr(0x10);
    jit_b.Regs()[15] = 0x10000u;
    jit_a.Run();
    jit_b.Run();
    CHECK(jit_a.Regs()[0] == 42u);
    CHECK(jit_b.Regs()[0] == 99u);
    return 0;
}

} // namespace

int main(void)
{
    if (test_tagged_page_table_and_ordered_ro() != 0 ||
        test_exclusive_monitor_multi_word() != 0 ||
        test_map_jit_range_allocator() != 0 ||
        test_dual_simultaneous_jit_instances() != 0) {
        std::fprintf(stderr, "DYNARMIC MEMORY CONTRACT FAIL\n");
        return 1;
    }
    std::printf("DYNARMIC MEMORY CONTRACT PASS\n");
    return 0;
}
