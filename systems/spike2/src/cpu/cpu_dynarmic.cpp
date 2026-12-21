/* Default Spike 2 Dynarmic backend for the neutral CPU contract (A32 only).
 *
 * Each kiki_cpu_t owns its recompiler state: a page table, a translation
 * cache and two lazily created engines, because dynarmic decides at engine
 * construction whether translated code counts instructions. Counted engines
 * serve instruction limits and host timeouts; uncounted engines serve
 * unbounded slices, where a cross-thread stop is observed at every block link.
 *
 * Every event is delivered outside translated code, from execute(), except
 * MEMORY_WRITE, which observes the store from the memory callback. Exact-PC
 * observers (INSTRUCTION and BLOCK hooks, and the run's end address) become
 * trap blocks at translation time: the block before them ends early, and the
 * trap block raises a private exception that returns to execute(). After the
 * callbacks, a single step executes the real instruction once.
 *
 * Every mapped readable page with an even host pointer enters the page table
 * so loads run inline without callbacks. Bit 0 marks inline write permission
 * (writable, non-watched, and either non-executable or covered by announced
 * code writes); read-only, watched, and unannounced executable pages leave bit
 * 0 clear so stores take the callback path, which enforces permissions,
 * delivers write observers, invalidates translations and reports precise faults. */
#include "cpu/cpu_dynarmic.h"
#include "host/diagnostic_env.h"

extern "C" {
#include "cpu/cpu_internal.h"
}

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <shared_mutex>
#include <utility>
#include <vector>

#include <dynarmic/frontend/A32/a32_ir_emitter.h>
#include <dynarmic/frontend/A32/a32_location_descriptor.h>
#include <dynarmic/interface/A32/a32.h>
#include <dynarmic/interface/A32/config.h>
#include <dynarmic/interface/A32/coprocessor.h>
#include <dynarmic/interface/exclusive_monitor.h>
#include <dynarmic/ir/basic_block.h>
#include <dynarmic/ir/terminal.h>

namespace {

namespace A32 = Dynarmic::A32;
namespace IR = Dynarmic::IR;
using Dynarmic::HaltReason;
using Dynarmic::OptimizationFlag;
using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

template <typename T>
bool compare_exchange_guest(T *slot, T expected, T desired)
{
#if defined(_MSC_VER)
    static_assert(std::atomic_ref<T>::required_alignment <= alignof(T));
    return std::atomic_ref<T>(*slot).compare_exchange_strong(
        expected, desired, std::memory_order_seq_cst);
#else
    return __atomic_compare_exchange_n(slot, &expected, desired, false,
        __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
#endif
}

constexpr u32 kPageBits = 12;
constexpr u32 kPageSize = 1u << kPageBits;
constexpr u32 kPageMask = kPageSize - 1;
constexpr size_t kPageCount = size_t{1} << (32 - kPageBits);
constexpr u64 kAddressSpace = u64{1} << 32;

/* Per-page flags beside the guest permission bits (READ/WRITE/EXEC = 1/2/4). */
constexpr u8 kPermissionMask = KIKI_CPU_READ | KIKI_CPU_WRITE | KIKI_CPU_EXEC;
constexpr u8 kMapped = 0x08;
constexpr u8 kWatched = 0x10;
constexpr u8 kHostRam = 0x40;

class SparsePageBitset {
public:
    static constexpr size_t kL1Count = 1024;
    static constexpr size_t kL2Pages = 1024; /* 1024 * 1024 == kPageCount */
    static constexpr size_t kL2Words = kL2Pages / 64;

    bool test(u32 page) const
    {
        const auto &chunk = l1_[page >> 10];
        if (!chunk) return false;
        const u32 idx = page & 1023u;
        return ((*chunk)[idx >> 6] & (u64{1} << (idx & 63u))) != 0;
    }

    bool set(u32 page)
    {
        auto &chunk = l1_[page >> 10];
        if (!chunk) {
            chunk = std::unique_ptr<std::array<u64, kL2Words>>(
                new (std::nothrow) std::array<u64, kL2Words>{});
            if (!chunk) return false;
        }
        const u32 idx = page & 1023u;
        (*chunk)[idx >> 6] |= (u64{1} << (idx & 63u));
        return true;
    }

    bool any_in_range(u32 first, u32 count) const
    {
        if (!count) return false;
        const u32 end = first + count;
        u32 p = first;
        while (p < end) {
            const u32 l1 = p >> 10;
            const u32 chunk_end = std::min(end, (l1 + 1u) << 10);
            const auto &chunk = l1_[l1];
            if (chunk) {
                u32 idx = p & 1023u;
                const u32 idx_end = chunk_end - (l1 << 10);
                while (idx < idx_end) {
                    const u32 word = idx >> 6;
                    const u32 bit = idx & 63u;
                    const u32 bits_in_word = std::min<u32>(64u - bit, idx_end - idx);
                    const u64 mask = (bits_in_word == 64u)
                        ? ~u64{0} : (((u64{1} << bits_in_word) - 1u) << bit);
                    if ((*chunk)[word] & mask) return true;
                    idx += bits_in_word;
                }
            }
            p = chunk_end;
        }
        return false;
    }

    void clear_all()
    {
        for (auto &chunk : l1_) chunk.reset();
    }

private:
    std::array<std::unique_ptr<std::array<u64, kL2Words>>, kL1Count> l1_{};
};

constexpr u32 kCpsrThumb = 0x20;
constexpr size_t kMaxProcessors = 256;
constexpr u64 kCountedChunk = 1u << 20;

/* Private exception numbers the A32 emitter forwards untouched: an observed
 * PC, and a coprocessor instruction Linux user mode cannot execute. */
constexpr auto kHookTrap = static_cast<A32::Exception>(0x4b494b49);
constexpr auto kScreenTrap = static_cast<A32::Exception>(0x4b494b4a);
constexpr HaltReason kStopHalt = HaltReason::UserDefined1;
constexpr HaltReason kEventHalt = HaltReason::UserDefined2;
constexpr HaltReason kEpochHalt = HaltReason::UserDefined3;

struct ArchState {
    std::array<u32, 16> regs{};
    std::array<u32, 64> ext{};
    u32 cpsr = 0x10; /* User mode, ARM state. */
    u32 fpscr = 0;
    u32 tpidrurw = 0;
    u32 tpidruro = 0;
    u32 fpexc = 0;
};

struct HostSpan {
    uintptr_t end = 0;
    u32 total_refs = 0;
    u32 writable_refs = 0;
    bool folded_ro = false;
    bool fetched_exec = false;
};

struct Mapping {
    u32 begin;
    u64 size;
    u8 *host;
    std::shared_ptr<u8> owned;
};

struct AddressSpace {
    u8 **fast = nullptr;    /* dynarmic page table: host page or null */
    u8 **backing = nullptr; /* host page of every mapped guest page */
    u8 *flags = nullptr;    /* permissions, kMapped, kWatched, kHostRam */
    std::map<u32, Mapping> mappings;
    std::unique_ptr<u16[]> watch_counts; /* lazy per-page refcount for shared domains */

    bool init()
    {
        fast = static_cast<u8 **>(std::calloc(kPageCount, sizeof(u8 *)));
        backing = static_cast<u8 **>(std::calloc(kPageCount, sizeof(u8 *)));
        flags = static_cast<u8 *>(std::calloc(kPageCount, 1));
        if (!fast || !backing || !flags) {
            std::free(fast); fast = nullptr;
            std::free(backing); backing = nullptr;
            std::free(flags); flags = nullptr;
            return false;
        }
        return true;
    }

    void free_tables()
    {
        mappings.clear();
        watch_counts.reset();
        std::free(fast); fast = nullptr;
        std::free(backing); backing = nullptr;
        std::free(flags); flags = nullptr;
    }
};

struct Domain {
    Dynarmic::ExclusiveMonitor monitor{kMaxProcessors};
    bool shared_address_space = false;
    AddressSpace shared_as;
    std::mutex lock;
    std::array<bool, kMaxProcessors> slots{};
    std::array<std::atomic<A32::Jit *> *, kMaxProcessors> active_jits{};
    /* A CPU that starts executing after a different CPU ran drops its own
     * reservation. Together with explicit clears this makes a peer's plain
     * store of the original value fail the reservation, which the shared
     * value-comparing monitor alone would accept. */
    std::atomic<kiki_cpu_t *> last_executor{nullptr};
    /* Domain-wide disjoint host-backing interval map (O(log M) updates).
     * Tracks total, writable, executable and constant-folded references across
     * all CPUs in this domain so IsReadOnlyMemory() never folds host bytes
     * mapped writable anywhere (same CPU or peer), and host writes / backing
     * mutations / permission widenings bump folded_ro_epoch for every peer. */
    std::mutex spans_mutex;
    std::map<uintptr_t, HostSpan> spans;
    std::atomic<u64> folded_ro_epoch{1};

    bool boot_profile_enabled = false;
    std::atomic<u64> profile_cpu_created{0};
    std::atomic<u64> profile_cpu_live{0};
    std::atomic<u64> profile_cpu_peak{0};
    std::atomic<u64> profile_jit_uncounted{0};
    std::atomic<u64> profile_jit_counted{0};
    std::atomic<u64> profile_jit_live{0};
    std::atomic<u64> profile_jit_peak{0};
    std::atomic<u64> profile_folded_ro_marks{0};
    std::atomic<u64> profile_epoch_bumps{0};
    std::atomic<u64> profile_exec_invals{0};
    std::atomic<u64> profile_local_clears{0};
    std::atomic<u64> profile_peer_clears{0};

    static bool boot_profile_env_enabled()
    {
        const char *val = kiki_diagnostic_getenv("KIKI_BOOT_PROFILE");
        return val && val[0] && std::strcmp(val, "0") != 0;
    }

    Domain() : boot_profile_enabled(boot_profile_env_enabled()) {}

    ~Domain()
    {
        if (shared_address_space)
            shared_as.free_tables();
        if (boot_profile_enabled) {
            std::fprintf(stderr,
                "[boot-profile-cpu] cpu_created=%llu cpu_peak=%llu "
                "jit_uncounted=%llu jit_counted=%llu jit_peak=%llu "
                "folded_ro_marks=%llu epoch_bumps=%llu exec_inval=%llu "
                "local_clears=%llu peer_clears=%llu\n",
                static_cast<unsigned long long>(profile_cpu_created.load(std::memory_order_relaxed)),
                static_cast<unsigned long long>(profile_cpu_peak.load(std::memory_order_relaxed)),
                static_cast<unsigned long long>(profile_jit_uncounted.load(std::memory_order_relaxed)),
                static_cast<unsigned long long>(profile_jit_counted.load(std::memory_order_relaxed)),
                static_cast<unsigned long long>(profile_jit_peak.load(std::memory_order_relaxed)),
                static_cast<unsigned long long>(profile_folded_ro_marks.load(std::memory_order_relaxed)),
                static_cast<unsigned long long>(profile_epoch_bumps.load(std::memory_order_relaxed)),
                static_cast<unsigned long long>(profile_exec_invals.load(std::memory_order_relaxed)),
                static_cast<unsigned long long>(profile_local_clears.load(std::memory_order_relaxed)),
                static_cast<unsigned long long>(profile_peer_clears.load(std::memory_order_relaxed)));
            std::fflush(stderr);
        }
    }

    static void note_peak(std::atomic<u64> &peak, u64 value)
    {
        u64 current = peak.load(std::memory_order_relaxed);
        while (value > current && !peak.compare_exchange_weak(current, value, std::memory_order_relaxed)) {}
    }

    void bump_folded_ro_epoch()
    {
        if (boot_profile_enabled)
            profile_epoch_bumps.fetch_add(1, std::memory_order_relaxed);
        folded_ro_epoch.fetch_add(1, std::memory_order_release);
        std::lock_guard<std::mutex> guard(lock);
        for (size_t i = 0; i < kMaxProcessors; ++i) {
            if (auto *slot = active_jits[i]) {
                if (A32::Jit *jit = slot->load(std::memory_order_acquire))
                    jit->HaltExecution(kEpochHalt);
            }
        }
    }
    /* Serializes privileged host copies across CPUs in the same domain so
     * concurrent BQL-free ARM32 syscalls and BQL syscalls cannot data-race
     * on overlapping guest memory (including unaligned or MAP_SHARED aliases).
     * Uses OS-assisted locks (SRWLOCK on Windows, futex-backed std::mutex on
     * POSIX) rather than raw busy-spinning so preempted copy holders on 4-core
     * machines cannot trigger priority-inversion spin storms. */
#if defined(_WIN32)
    alignas(64) SRWLOCK host_memory_lock = SRWLOCK_INIT;
#else
    alignas(64) std::shared_mutex host_memory_lock;
#endif

    void split_span_locked(uintptr_t point)
    {
        auto it = spans.upper_bound(point);
        if (it == spans.begin()) return;
        --it;
        if (it->first < point && point < it->second.end) {
            HostSpan right = it->second;
            spans.emplace(point, right);
            it->second.end = point;
        }
    }

    void coalesce_around_locked(uintptr_t point)
    {
        auto it = spans.lower_bound(point);
        if (it != spans.end() && it != spans.begin()) {
            auto prev = std::prev(it);
            if (prev->second.end == it->first &&
                prev->second.total_refs == it->second.total_refs &&
                prev->second.writable_refs == it->second.writable_refs &&
                prev->second.folded_ro == it->second.folded_ro &&
                prev->second.fetched_exec == it->second.fetched_exec) {
                prev->second.end = it->second.end;
                spans.erase(it);
            }
        }
    }

    bool adjust_span(uintptr_t begin, size_t size, int total_delta, int writable_delta)
    {
        if (!size) return false;
        const uintptr_t end = begin + size;
        bool bumped = false;
        {
            std::lock_guard<std::mutex> guard(spans_mutex);
            split_span_locked(begin);
            split_span_locked(end);
            uintptr_t cur = begin;
            while (cur < end) {
                auto it = spans.lower_bound(cur);
                if (it == spans.end() || it->first > cur) {
                    const uintptr_t next_end = (it == spans.end()) ? end : std::min(end, it->first);
                    if (total_delta > 0) {
                        spans.emplace(cur, HostSpan{
                            next_end,
                            static_cast<u32>(total_delta),
                            static_cast<u32>(std::max(0, writable_delta)),
                            false,
                            false});
                    }
                    cur = next_end;
                } else {
                    const uintptr_t seg_end = it->second.end;
                    if (it->second.folded_ro &&
                        (writable_delta > 0 || (total_delta < 0 && it->second.total_refs <= 1))) {
                        it->second.folded_ro = false;
                        bumped = true;
                    }
                    it->second.total_refs = static_cast<u32>(static_cast<int>(it->second.total_refs) + total_delta);
                    it->second.writable_refs = static_cast<u32>(static_cast<int>(it->second.writable_refs) + writable_delta);
                    if (it->second.total_refs == 0) spans.erase(it);
                    cur = seg_end;
                }
            }
            coalesce_around_locked(begin);
            coalesce_around_locked(end);
        }
        if (bumped) bump_folded_ro_epoch();
        return bumped;
    }

    void mark_fetched_exec(uintptr_t begin, size_t size)
    {
        if (!size) return;
        const uintptr_t end = begin + size;
        std::lock_guard<std::mutex> guard(spans_mutex);
        try {
            split_span_locked(begin);
            split_span_locked(end);
            for (auto it = spans.lower_bound(begin); it != spans.end() && it->first < end; ++it)
                it->second.fetched_exec = true;
            coalesce_around_locked(begin);
            coalesce_around_locked(end);
        } catch (const std::bad_alloc &) {
            /* Fail closed without allocating: mark all overlapping spans fetched. */
            auto it = spans.upper_bound(begin);
            if (it != spans.begin()) {
                auto prev = std::prev(it);
                if (prev->second.end > begin) it = prev;
            }
            for (; it != spans.end() && it->first < end; ++it)
                it->second.fetched_exec = true;
        }
    }

    bool try_fold_ro(uintptr_t begin, size_t size)
    {
        if (!size) return false;
        const uintptr_t end = begin + size;
        std::lock_guard<std::mutex> guard(spans_mutex);
        auto it = spans.upper_bound(begin);
        if (it == spans.begin()) return false;
        --it;
        uintptr_t cur = begin;
        while (cur < end) {
            if (it == spans.end() || it->first > cur || it->second.end <= cur ||
                it->second.writable_refs != 0)
                return false;
            cur = it->second.end;
            ++it;
        }
        split_span_locked(begin);
        split_span_locked(end);
        for (auto mark = spans.lower_bound(begin); mark != spans.end() && mark->first < end; ++mark)
            mark->second.folded_ro = true;
        coalesce_around_locked(begin);
        coalesce_around_locked(end);
        return true;
    }

    bool invalidate_host_range(uintptr_t begin, size_t size, bool check_exec)
    {
        if (!size) return false;
        const uintptr_t end = begin + size;
        bool bumped = false;
        {
            std::lock_guard<std::mutex> guard(spans_mutex);
            auto it = spans.upper_bound(begin);
            if (it != spans.begin()) {
                auto prev = std::prev(it);
                if (prev->second.end > begin) it = prev;
            }
            for (; it != spans.end() && it->first < end; ++it) {
                if (it->second.folded_ro) {
                    it->second.folded_ro = false;
                    bumped = true;
                }
                if (check_exec && it->second.fetched_exec) {
                    it->second.fetched_exec = false;
                    bumped = true;
                }
            }
        }
        if (bumped) bump_folded_ro_epoch();
        return bumped;
    }
};

class HostMemoryGuard {
public:
    explicit HostMemoryGuard(Domain &domain, bool exclusive = true)
        : domain_(domain), exclusive_(exclusive)
    {
#if defined(_WIN32)
        if (exclusive_)
            AcquireSRWLockExclusive(&domain_.host_memory_lock);
        else
            AcquireSRWLockShared(&domain_.host_memory_lock);
#else
        if (exclusive_)
            domain_.host_memory_lock.lock();
        else
            domain_.host_memory_lock.lock_shared();
#endif
    }

    ~HostMemoryGuard() { unlock(); }

    void unlock()
    {
        if (!locked_) return;
        locked_ = false;
#if defined(_WIN32)
        if (exclusive_)
            ReleaseSRWLockExclusive(&domain_.host_memory_lock);
        else
            ReleaseSRWLockShared(&domain_.host_memory_lock);
#else
        if (exclusive_)
            domain_.host_memory_lock.unlock();
        else
            domain_.host_memory_lock.unlock_shared();
#endif
    }

    HostMemoryGuard(const HostMemoryGuard &) = delete;
    HostMemoryGuard &operator=(const HostMemoryGuard &) = delete;

private:
    Domain &domain_;
    bool exclusive_;
    bool locked_ = true;
};

/* Coprocessors as Linux user mode sees them: CP15's thread ID registers and
 * legacy barriers. The decoder screen in PreCodeReadHook turns every other
 * coprocessor access into a trap before translation, so the fallbacks run
 * only for VFP-space encodings the VFP decoder rejects. Every slot is filled
 * because dynarmic aborts on an access to an absent coprocessor. */
class Coprocessor final : public A32::Coprocessor {
public:
    Coprocessor(u32 *read_write, u32 *read_only) : read_write_(read_write), read_only_(read_only) {}

    std::optional<Callback> CompileInternalOperation(bool, unsigned, A32::CoprocReg,
        A32::CoprocReg, A32::CoprocReg, unsigned) override { return ignored(); }
    CallbackOrAccessOneWord CompileSendOneWord(bool two, unsigned opc1,
        A32::CoprocReg crn, A32::CoprocReg crm, unsigned opc2) override
    {
        if (read_write_ && !two && opc1 == 0 && crn == A32::CoprocReg::C13 &&
            crm == A32::CoprocReg::C0 && opc2 == 2)
            return read_write_;
        return ignored(); /* DMB, DSB and ISB need no host action here. */
    }
    CallbackOrAccessTwoWords CompileSendTwoWords(bool, unsigned, A32::CoprocReg) override
    {
        return ignored();
    }
    CallbackOrAccessOneWord CompileGetOneWord(bool two, unsigned opc1,
        A32::CoprocReg crn, A32::CoprocReg crm, unsigned opc2) override
    {
        if (read_write_ && !two && opc1 == 0 && crn == A32::CoprocReg::C13 &&
            crm == A32::CoprocReg::C0) {
            if (opc2 == 2) return read_write_;
            if (opc2 == 3) return read_only_;
        }
        return ignored();
    }
    CallbackOrAccessTwoWords CompileGetTwoWords(bool, unsigned, A32::CoprocReg) override
    {
        return ignored();
    }
    std::optional<Callback> CompileLoadWords(bool, bool, A32::CoprocReg,
        std::optional<std::uint8_t>) override { return ignored(); }
    std::optional<Callback> CompileStoreWords(bool, bool, A32::CoprocReg,
        std::optional<std::uint8_t>) override { return ignored(); }

private:
    static std::uint64_t nothing(void *, std::uint32_t, std::uint32_t) { return 0; }
    static Callback ignored() { return Callback{&nothing, std::nullopt}; }

    u32 *read_write_;
    u32 *read_only_;
};

/* True for a coprocessor instruction that Linux user mode cannot execute:
 * anything but VFP/Advanced SIMD (cp10/cp11), the CP15 thread ID registers
 * and the CP15 barriers. The kernel's invalid-instruction handler emulates
 * some of these (cycle and generic-timer counters) from the trapping PC. */
bool unsupported_coprocessor(u32 word)
{
    const u32 condition = word >> 28;
    const u32 group = (word >> 24) & 0xf;
    if (group < 0xc || group == 0xf) return false; /* Not coprocessor space; SVC. */
    const u32 coprocessor = (word >> 8) & 0xf;
    if (coprocessor == 10 || coprocessor == 11) return false;
    if (group == 0xe && (word & 0x10) && condition != 0xf && coprocessor == 15) {
        const u32 opc1 = (word >> 21) & 7, load = (word >> 20) & 1;
        const u32 crn = (word >> 16) & 0xf, crm = word & 0xf, opc2 = (word >> 5) & 7;
        if (opc1 == 0 && crn == 13 && crm == 0 && (opc2 == 2 || (opc2 == 3 && load)))
            return false;
        if (opc1 == 0 && !load && crn == 7 &&
            ((crm == 10 && (opc2 == 4 || opc2 == 5)) || (crm == 5 && opc2 == 4)))
            return false;
    }
    return true;
}

/* A32 condition check against CPSR's NZCV flags; 1110 and 1111 always pass. */
bool condition_passed(u32 condition, u32 cpsr)
{
    const bool n = cpsr >> 31 & 1, z = cpsr >> 30 & 1, c = cpsr >> 29 & 1, v = cpsr >> 28 & 1;
    bool result;
    switch (condition >> 1) {
    case 0: result = z; break;
    case 1: result = c; break;
    case 2: result = n; break;
    case 3: result = v; break;
    case 4: result = c && !z; break;
    case 5: result = n == v; break;
    case 6: result = n == v && !z; break;
    default: return true;
    }
    return (condition & 1) ? !result : result;
}

/* Thumb ITSTATE lives in CPSR bits 26:25 (IT[1:0]) and 15:10 (IT[7:2]). */
u32 it_state(u32 cpsr) { return ((cpsr >> 8) & 0xfc) | ((cpsr >> 25) & 3); }

u32 with_it_state(u32 cpsr, u32 it)
{
    return (cpsr & ~0x0600fc00u) | ((it & 3) << 25) | ((it & 0xfc) << 8);
}

class Cpu final : public A32::UserCallbacks {
public:
    explicit Cpu(kiki_cpu_t *owner) : owner_(owner), domain_(static_cast<Domain *>(owner->domain->implementation)) {}

    ~Cpu() override
    {
        if (slot_) {
            if (domain_->boot_profile_enabled)
                domain_->profile_cpu_live.fetch_sub(1, std::memory_order_relaxed);
            std::lock_guard<std::mutex> guard(domain_->lock);
            domain_->active_jits[processor_] = nullptr;
            domain_->slots[processor_] = false;
        }
        if (!shared_address_space_ && as_ && as_->flags && as_->backing) {
            for (const auto &entry : as_->mappings) {
                const Mapping &m = entry.second;
                adjust_guest_spans(page_of(m.begin), pages_in(m.size), -1, -1);
            }
        }
        if (domain_->boot_profile_enabled) {
            u64 destroyed = (jits_[0] ? 1u : 0u) + (jits_[1] ? 1u : 0u);
            if (destroyed) domain_->profile_jit_live.fetch_sub(destroyed, std::memory_order_relaxed);
        }
        jits_[0].reset();
        jits_[1].reset();
        if (!shared_address_space_)
            owned_as_.free_tables();
    }

    kiki_cpu_status_t open()
    {
        {
            std::lock_guard<std::mutex> guard(domain_->lock);
            for (size_t i = 0; i < kMaxProcessors && !slot_; ++i) {
                if (domain_->slots[i]) continue;
                domain_->slots[i] = true;
                domain_->active_jits[i] = &active_;
                processor_ = i;
                slot_ = true;
            }
        }
        if (!slot_) return KIKI_CPU_NO_MEMORY;
        if (domain_->boot_profile_enabled) {
            domain_->profile_cpu_created.fetch_add(1, std::memory_order_relaxed);
            const u64 live = domain_->profile_cpu_live.fetch_add(1, std::memory_order_relaxed) + 1;
            Domain::note_peak(domain_->profile_cpu_peak, live);
        }
        shared_address_space_ = domain_->shared_address_space;
        if (shared_address_space_) {
            as_ = &domain_->shared_as;
        } else {
            if (!owned_as_.init()) return KIKI_CPU_NO_MEMORY;
            as_ = &owned_as_;
        }
        if (owner_->model == KIKI_CPU_ARMV7) arch_.fpexc = 0x40000000u;
        /* KIKI_DYNARMIC_DETECT_CODE_WRITES=1 keeps detecting guest stores to
         * code even when the kernel announces them, for diagnosing a guest
         * that writes code without a cacheflush. */
        const char *detect = kiki_diagnostic_getenv("KIKI_DYNARMIC_DETECT_CODE_WRITES");
        announced_code_writes_ = (owner_->domain->flags & KIKI_CPU_DOMAIN_ANNOUNCED_CODE_WRITES)
            && !(detect && std::strcmp(detect, "1") == 0);
        const char *cache = kiki_diagnostic_getenv("KIKI_DYNARMIC_CODE_CACHE_MB");
        if (cache && *cache) {
            const unsigned long megabytes = std::strtoul(cache, nullptr, 10);
            if (megabytes) code_cache_bytes_ = size_t{megabytes} << 20;
        }
        const char *fast_dispatch = kiki_diagnostic_getenv("KIKI_DYNARMIC_FAST_DISPATCH");
#if defined(__x86_64__) || defined(_M_X64)
        fast_dispatch_ = !(fast_dispatch && std::strcmp(fast_dispatch, "0") == 0);
#else
        fast_dispatch_ = fast_dispatch && std::strcmp(fast_dispatch, "1") == 0;
#endif
        try {
            cp15_ = std::make_shared<Coprocessor>(&arch_.tpidrurw, &arch_.tpidruro);
            absent_ = std::make_shared<Coprocessor>(nullptr, nullptr);
        } catch (const std::bad_alloc &) {
            return KIKI_CPU_NO_MEMORY;
        }
        seen_folded_ro_epoch_ = domain_->folded_ro_epoch.load(std::memory_order_acquire);
        return KIKI_CPU_OK;
    }

    /* ---- Registers --------------------------------------------------- */

    kiki_cpu_status_t reg(kiki_cpu_register_t reg, void *value, bool write)
    {
        u32 word = 0;
        if (write && reg.bank != KIKI_CPU_VECTOR && reg.bank != KIKI_CPU_VECTOR64)
            std::memcpy(&word, value, sizeof(word));
        switch (reg.bank) {
        case KIKI_CPU_GPR:
            if (reg.index == 15) return program_counter(value, write, word);
            return scalar(regs()[reg.index], value, write, word);
        case KIKI_CPU_SP: return scalar(regs()[13], value, write, word);
        case KIKI_CPU_PC: return program_counter(value, write, word);
        case KIKI_CPU_STATUS:
            if (write) set_cpsr(word);
            else store(value, cpsr());
            return KIKI_CPU_OK;
        case KIKI_CPU_TLS:
            return scalar(reg.index ? arch_.tpidruro : arch_.tpidrurw, value, write, word);
        case KIKI_CPU_VECTOR:
            if (reg.index >= 16) return KIKI_CPU_INVALID_ARGUMENT;
            return vector(4 * reg.index, 4, value, write);
        case KIKI_CPU_VECTOR64:
            return vector(2 * reg.index, 2, value, write);
        case KIKI_CPU_FP_STATUS:
            if (write) set_fpscr(word);
            else store(value, fpscr());
            return KIKI_CPU_OK;
        case KIKI_CPU_FP_ENABLE: return scalar(arch_.fpexc, value, write, word);
        default: return KIKI_CPU_NOT_SUPPORTED;
        }
    }

    void capture(ArchState &out)
    {
        out = arch_;
        if (driving_) {
            out.regs = driving_->Regs();
            out.ext = driving_->ExtRegs();
            out.cpsr = driving_->Cpsr();
            out.fpscr = driving_->Fpscr();
        }
    }

    void restore(const ArchState &in)
    {
        arch_ = in;
        if (driving_) load(*driving_);
    }

    /* ---- Memory topology --------------------------------------------- */

    kiki_cpu_status_t map(u64 address, size_t size, u32 permissions, void *host,
        std::shared_ptr<u8> owned, bool host_ram = false)
    {
        const u32 first = page_of(address), count = pages_in(size);
        for (u32 page = first; page < first + count; ++page)
            if (as_->flags[page] & kMapped) return KIKI_CPU_MAP_ERROR;
        bool bumped = false;
        try {
            u8 *host_bytes = static_cast<u8 *>(host);
            auto next = as_->mappings.lower_bound(static_cast<u32>(address));
            bool merged_prev = false;
            auto merged_it = as_->mappings.end();
            u64 prev_old_size = 0;
            if (next != as_->mappings.begin()) {
                auto prev = std::prev(next);
                if (u64{prev->second.begin} + prev->second.size == address &&
                    prev->second.host + prev->second.size == host_bytes &&
                    prev->second.owned.get() == owned.get()) {
                    prev_old_size = prev->second.size;
                    prev->second.size += static_cast<u64>(size);
                    merged_prev = true;
                    merged_it = prev;
                }
            }
            if (!merged_prev) {
                merged_it = as_->mappings.emplace(static_cast<u32>(address), Mapping{static_cast<u32>(address),
                    static_cast<u64>(size), host_bytes, std::move(owned)}).first;
            }
            try {
                bumped = domain_->adjust_span(reinterpret_cast<uintptr_t>(host), size,
                    +1, (permissions & KIKI_CPU_WRITE) ? +1 : 0);
            } catch (const std::bad_alloc &) {
                if (merged_prev) merged_it->second.size = prev_old_size;
                else as_->mappings.erase(merged_it);
                return KIKI_CPU_NO_MEMORY;
            }
            if (next != as_->mappings.end() &&
                u64{merged_it->second.begin} + merged_it->second.size == next->second.begin &&
                merged_it->second.host + merged_it->second.size == next->second.host &&
                merged_it->second.owned.get() == next->second.owned.get()) {
                merged_it->second.size += next->second.size;
                as_->mappings.erase(next);
            }
        } catch (const std::bad_alloc &) {
            return KIKI_CPU_NO_MEMORY;
        }
        const u8 ram_flag = host_ram ? kHostRam : 0;
        for (u32 i = 0; i < count; ++i) {
            const u32 page = first + i;
            as_->backing[page] = static_cast<u8 *>(host) + size_t{i} * kPageSize;
            as_->flags[page] = static_cast<u8>(kMapped | permissions | ram_flag | (as_->flags[page] & kWatched));
            refresh(page);
        }
        if (bumped) flush_folded_ro();
        else invalidate_topology(address, size);
        return KIKI_CPU_OK;
    }

    kiki_cpu_status_t map_anonymous(u64 address, size_t size, u32 permissions)
    {
        u8 *storage = static_cast<u8 *>(std::calloc(size, 1));
        if (!storage) return KIKI_CPU_NO_MEMORY;
        std::shared_ptr<u8> owned;
        try {
            owned = std::shared_ptr<u8>(storage, [](u8 *bytes) { std::free(bytes); });
        } catch (const std::bad_alloc &) {
            return KIKI_CPU_NO_MEMORY; /* The failed constructor freed storage. */
        }
        return map(address, size, permissions, storage, std::move(owned), true);
    }

    kiki_cpu_status_t unmap(u64 address, size_t size)
    {
        if (!all_mapped(address, size)) return KIKI_CPU_NO_MEMORY;
        const u64 end = address + size;
        std::vector<Mapping> remainders;
        try {
            for (auto it = as_->mappings.begin(); it != as_->mappings.end();) {
                const Mapping &mapping = it->second;
                const u64 begin = mapping.begin, finish = u64{mapping.begin} + mapping.size;
                if (finish <= address || begin >= end) { ++it; continue; }
                if (begin < address)
                    remainders.push_back(Mapping{mapping.begin,
                        address - begin, mapping.host, mapping.owned});
                if (finish > end)
                    remainders.push_back(Mapping{static_cast<u32>(end),
                        finish - end, mapping.host + (end - begin), mapping.owned});
                it = as_->mappings.erase(it);
            }
            for (Mapping &remainder : remainders)
                as_->mappings.emplace(remainder.begin, std::move(remainder));
        } catch (const std::bad_alloc &) {
            return KIKI_CPU_NO_MEMORY;
        }
        const u32 first = page_of(address), count = pages_in(size);
        bool bumped = adjust_guest_spans(first, count, -1, -1);
        bool folded_hit = bumped || any_folded_ro_in_range(first, count);
        for (u32 page = first; page < first + count; ++page) {
            as_->flags[page] &= kWatched;
            as_->backing[page] = nullptr;
            as_->fast[page] = nullptr;
        }
        if (folded_hit) {
            if (shared_address_space_ && !bumped) domain_->bump_folded_ro_epoch();
            flush_folded_ro();
        } else {
            invalidate_topology(address, size);
        }
        return KIKI_CPU_OK;
    }

    kiki_cpu_status_t protect(u64 address, size_t size, u32 permissions)
    {
        if (!all_mapped(address, size)) return KIKI_CPU_NO_MEMORY;
        const u32 first = page_of(address), count = pages_in(size);
        bool bumped = adjust_guest_spans(first, count, 0,
            (permissions & KIKI_CPU_WRITE) ? 1 : 0);
        bool folded_hit = bumped;
        if (!folded_hit && any_folded_ro_in_range(first, count)) {
            for (u32 page = first; page < first + count; ++page) {
                const u8 next = static_cast<u8>((as_->flags[page] & ~kPermissionMask) | permissions);
                if (!page_ro_foldable(next)) {
                    folded_hit = true;
                    break;
                }
            }
        }
        for (u32 page = first; page < first + count; ++page) {
            const u8 next = static_cast<u8>((as_->flags[page] & ~kPermissionMask) | permissions);
            as_->flags[page] = next;
            refresh(page);
        }
        if (folded_hit) {
            if (shared_address_space_ && !bumped) domain_->bump_folded_ro_epoch();
            flush_folded_ro();
        } else {
            invalidate_topology(address, size);
        }
        return KIKI_CPU_OK;
    }

    kiki_cpu_status_t regions(kiki_cpu_region_t **out, u32 *count) const
    {
        std::vector<kiki_cpu_region_t> runs;
        try {
            for (const auto &entry : as_->mappings) {
                const Mapping &mapping = entry.second;
                const u32 first = page_of(mapping.begin), pages = pages_in(mapping.size);
                for (u32 i = 0; i < pages;) {
                    const u8 permissions = as_->flags[first + i] & kPermissionMask;
                    u32 j = i + 1;
                    while (j < pages && (as_->flags[first + j] & kPermissionMask) == permissions) ++j;
                    kiki_cpu_region_t region{};
                    region.begin = u64{mapping.begin} + u64{i} * kPageSize;
                    region.end = u64{mapping.begin} + u64{j} * kPageSize - 1;
                    region.permissions = permissions;
                    runs.push_back(region);
                    i = j;
                }
            }
        } catch (const std::bad_alloc &) {
            return KIKI_CPU_NO_MEMORY;
        }
        if (runs.empty()) return KIKI_CPU_OK;
        auto *copy = static_cast<kiki_cpu_region_t *>(std::calloc(runs.size(), sizeof(kiki_cpu_region_t)));
        if (!copy) return KIKI_CPU_NO_MEMORY;
        std::copy(runs.begin(), runs.end(), copy);
        *out = copy;
        *count = static_cast<u32>(runs.size());
        return KIKI_CPU_OK;
    }

    u32 mapping_count() const { return static_cast<u32>(as_->mappings.size()); }

    /* Privileged host copies ignore guest permissions but need mappings. */
    kiki_cpu_status_t host_memory(u64 address, void *bytes, size_t size, bool write)
    {
        if (!all_mapped(address, size))
            return write ? KIKI_CPU_WRITE_UNMAPPED : KIKI_CPU_READ_UNMAPPED;
        if (size) {
            HostMemoryGuard guard(*domain_, write);
            if (write)
                copy_in(static_cast<u32>(address), bytes, size);
            else
                copy_out(static_cast<u32>(address), bytes, size);
        }
        if (write)
            after_host_write(address, size);
        return KIKI_CPU_OK;
    }

    kiki_cpu_status_t check_memory(u64 address, size_t size, u32 access) const
    {
        const u64 end = address + size;
        for (u64 at = address; at < end; at = (at | kPageMask) + 1) {
            const u8 flags = as_->flags[page_of(at)];
            if (!(flags & kMapped))
                return access == KIKI_CPU_READ ? KIKI_CPU_READ_UNMAPPED
                    : access == KIKI_CPU_WRITE ? KIKI_CPU_WRITE_UNMAPPED : KIKI_CPU_FETCH_UNMAPPED;
            if (!(flags & access))
                return access == KIKI_CPU_READ ? KIKI_CPU_READ_PROTECTED
                    : access == KIKI_CPU_WRITE ? KIKI_CPU_WRITE_PROTECTED : KIKI_CPU_FETCH_PROTECTED;
        }
        return KIKI_CPU_OK;
    }

    kiki_cpu_status_t cmpxchg32(u64 address, u32 expected, u32 desired, bool *stored)
    {
        if (!(as_->flags[page_of(address)] & kMapped)) return KIKI_CPU_WRITE_UNMAPPED;
        {
            HostMemoryGuard guard(*domain_);
            u32 *word = reinterpret_cast<u32 *>(host_pointer(static_cast<u32>(address)));
            *stored = compare_exchange_guest(word, expected, desired);
        }
        if (*stored) after_host_write(address, sizeof(u32));
        return KIKI_CPU_OK;
    }

    kiki_cpu_status_t mutate_backing(void *backing, size_t size,
        kiki_cpu_backing_mutation_fn mutation, void *user)
    {
        {
            HostMemoryGuard guard(*domain_, true);
            mutation(backing, size, user);
        }
        domain_->monitor.Clear();
        if (domain_->invalidate_host_range(reinterpret_cast<uintptr_t>(backing), size, true))
            flush_folded_ro();
        return KIKI_CPU_OK;
    }

    /* Drop translations overlapping [address, address + size). */
    void invalidate(u64 address, u64 size)
    {
        if (address >= kAddressSpace || !size) return;
        if (size > kAddressSpace - address) size = kAddressSpace - address;
        if (touches_folded_ro(address, static_cast<size_t>(size))) {
            flush_folded_ro();
            return;
        }
        for (auto &jit : jits_)
            if (jit) {
                if (domain_->boot_profile_enabled)
                    domain_->profile_exec_invals.fetch_add(1, std::memory_order_relaxed);
                jit->InvalidateCacheRange(static_cast<u32>(address), static_cast<size_t>(size));
            }
    }

    void flush()
    {
        for (auto &jit : jits_)
            if (jit) {
                if (domain_->boot_profile_enabled)
                    domain_->profile_local_clears.fetch_add(1, std::memory_order_relaxed);
                jit->ClearCache();
            }
    }

    /* ---- Exclusive monitor ------------------------------------------- */

    void clear_exclusive()
    {
        domain_->monitor.ClearProcessor(processor_);
        for (auto &jit : jits_)
            if (jit) jit->ClearExclusiveState();
    }

    /* ---- Hooks ------------------------------------------------------- */

    /* add() runs before the generic layer links the new hook; remove() after
     * it unlinks the old one. Either way the configuration is rebuilt from
     * the linked list plus the hook named here, if it is being added. */
    kiki_cpu_status_t hooks_changed(const kiki_cpu_hook_t *hook, bool adding)
    {
        try {
            rebuild_traps(adding ? hook : nullptr);
            if (hook->events & KIKI_CPU_EVENT_MEMORY_WRITE)
                rebuild_watches(adding ? hook : nullptr);
        } catch (const std::bad_alloc &) {
            return KIKI_CPU_NO_MEMORY;
        }
        if (hook->events & (KIKI_CPU_EVENT_INSTRUCTION | KIKI_CPU_EVENT_BLOCK)) {
            if (!hook->end) flush();
            else invalidate(hook->begin, hook->end - hook->begin);
        }
        return KIKI_CPU_OK;
    }

    /* ---- Execution ---------------------------------------------------- */

    kiki_cpu_status_t execute(const kiki_cpu_run_t &run)
    {
        const bool counted = run.instruction_limit || run.timeout_us;
        A32::Jit *jit = engine(counted);
        if (!jit) return KIKI_CPU_NO_MEMORY;
        load(*jit);
        driving_ = jit;
        set_pc(static_cast<u32>(run.begin));
        set_run_end(run.end);
        if (domain_->last_executor.exchange(owner_, std::memory_order_acq_rel) != owner_)
            clear_exclusive();
        stop_now_ = false;
        active_.store(jit, std::memory_order_release);

        using Clock = std::chrono::steady_clock;
        const bool timed = run.timeout_us != 0;
        const Clock::time_point deadline = timed
            ? Clock::now() + std::chrono::microseconds(run.timeout_us) : Clock::time_point{};
        u64 remaining = run.instruction_limit;
        std::optional<u32> step_over;
        kiki_cpu_status_t status = KIKI_CPU_OK;

        for (;;) {
            const u64 ro_epoch = domain_->folded_ro_epoch.load(std::memory_order_acquire);
            if (seen_folded_ro_epoch_ != ro_epoch) {
                if (domain_->boot_profile_enabled)
                    domain_->profile_peer_clears.fetch_add(1, std::memory_order_relaxed);
                flush_folded_ro();
            }
            const u32 pc = jit->Regs()[15];
            const bool step = step_over && *step_over == pc;
            step_over.reset();
            if (stop_now_) break;
            /* A trap's callbacks already ran for this PC. Retire its
             * instruction before honouring an asynchronous stop, the limit
             * or the deadline; otherwise the next run delivers them again,
             * and a kuser cmpxchg hook would repeat its compare-and-swap. */
            if (!step) {
                if (stop_requested_.exchange(false, std::memory_order_acq_rel)) break;
                if (run_end_ && pc == *run_end_) break;
                if (run.instruction_limit && !remaining) break;
                if (timed && Clock::now() >= deadline) break;
            }

            pending_ = Pending::None;
            ticks_used_ = 0;
            running_ = jit;
            if (step) {
                /* Step() returns without executing while any halt is
                 * pending; only HaltReason::Step in its result proves the
                 * instruction ran. A stop that arrives meanwhile stays
                 * recorded in stop_requested_ and ends the run after it. */
                stepping_ = pc;
                tick_budget_ = 1;
                do {
                    jit->ClearHalt(kStopHalt | kEpochHalt);
                    if (seen_folded_ro_epoch_ != domain_->folded_ro_epoch.load(std::memory_order_acquire))
                        flush_folded_ro();
                } while (!Has(jit->Step(), HaltReason::Step));
                stepping_.reset();
                ticks_used_ = std::max<u64>(ticks_used_, 1);
            } else {
                tick_budget_ = remaining ? std::min(remaining, kCountedChunk) : kCountedChunk;
                (void)jit->Run();
            }
            running_ = nullptr;
            if (run.instruction_limit) remaining -= std::min(remaining, ticks_used_);

            switch (pending_) {
            case Pending::None:
                continue; /* Budget, stop request or cache maintenance. */
            case Pending::Svc: {
                const u32 size = (jit->Cpsr() & kCpsrThumb) ? 2 : 4;
                const u32 next = jit->Regs()[15];
                const kiki_cpu_event_t event{KIKI_CPU_EVENT_SVC, next, next - size, size,
                    0, KIKI_CPU_OK, 0};
                if (!dispatch_trap(event)) status = KIKI_CPU_EXCEPTION;
                if (status != KIKI_CPU_OK) goto done;
                continue;
            }
            case Pending::Breakpoint: {
                jit->Regs()[15] = pending_pc_;
                const u32 size = (jit->Cpsr() & kCpsrThumb) ? 2 : 4;
                const kiki_cpu_event_t event{KIKI_CPU_EVENT_BREAKPOINT, pending_pc_,
                    pending_pc_, size, 0, KIKI_CPU_OK, 0};
                if (!dispatch_trap(event)) status = KIKI_CPU_EXCEPTION;
                goto done; /* A breakpoint always yields. */
            }
            case Pending::Screened:
                jit->Regs()[15] = pending_pc_;
                /* The screen trap runs whatever the condition; a failed
                 * condition makes the instruction a no-op, as in hardware. */
                if (!screened_condition_passed(*jit, pending_pc_)) {
                    skip_instruction(*jit, pending_pc_);
                    continue;
                }
                [[fallthrough]];
            case Pending::Undefined: {
                jit->Regs()[15] = pending_pc_;
                const kiki_cpu_event_t event{KIKI_CPU_EVENT_INVALID_INSTRUCTION, pending_pc_,
                    pending_pc_, 0, 0, KIKI_CPU_INVALID_INSTRUCTION, 0};
                if (!deliver_retry(event)) {
                    status = KIKI_CPU_INVALID_INSTRUCTION;
                    goto done;
                }
                continue;
            }
            case Pending::Fault: {
                if (fault_.access == KIKI_CPU_EXEC) jit->Regs()[15] = pending_pc_;
                const u32 at = jit->Regs()[15];
                const kiki_cpu_event_t event{KIKI_CPU_EVENT_MEMORY_FAULT, at, fault_.address,
                    fault_.size, fault_.access, fault_.status, static_cast<int64_t>(fault_.value)};
                if (!deliver_retry(event)) {
                    status = fault_.status;
                    goto done;
                }
                continue;
            }
            case Pending::Trap: {
                jit->Regs()[15] = pending_pc_;
                if (run_end_ && pending_pc_ == *run_end_) continue;
                const u32 thumb = jit->Cpsr() & kCpsrThumb;
                deliver_code_events(pending_pc_, thumb != 0);
                if (stop_now_) goto done;
                if (jit->Regs()[15] == pending_pc_ && (jit->Cpsr() & kCpsrThumb) == thumb)
                    step_over = pending_pc_;
                continue;
            }
            }
        }
    done:
        active_.store(nullptr, std::memory_order_release);
        save(*jit);
        driving_ = nullptr;
        return status;
    }

    kiki_cpu_status_t stop(bool asynchronous)
    {
        if (asynchronous) {
            stop_requested_.store(true, std::memory_order_release);
            if (A32::Jit *jit = active_.load(std::memory_order_acquire))
                jit->HaltExecution(kStopHalt);
            return KIKI_CPU_OK;
        }
        stop_now_ = true;
        if (running_) running_->HaltExecution(kStopHalt);
        return KIKI_CPU_OK;
    }

    /* ---- dynarmic callbacks ------------------------------------------- */

    std::optional<std::uint32_t> MemoryReadCode(A32::VAddr address) override
    {
        mark_code_fetched(address, sizeof(u32));
        u32 word = 0;
        if (!code_bytes(address, &word, sizeof(word))) return std::nullopt;
        return word;
    }

    bool PreCodeReadHook(bool thumb, A32::VAddr pc, A32::IREmitter &ir) override
    {
        mark_code_fetched(pc, thumb ? 2 : 4);
        u32 size = thumb ? 2 : 4;
        bool undefined = false;
        if (thumb) {
            u16 first = 0, second = 0;
            if (code_bytes(pc, &first, sizeof(first)) && (first & 0xf800) >= 0xe800) {
                size = 4;
                mark_code_fetched(pc + 2, 2);
                /* T32 coprocessor space mirrors the A32 encoding with the
                 * first halfword's top nibble as its condition field.
                 * Advanced SIMD data processing (111x 1111) is excluded. */
                if (code_bytes(pc + 2, &second, sizeof(second)) &&
                    (first & 0xec00) == 0xec00 && (first & 0xef00) != 0xef00)
                    undefined = unsupported_coprocessor(u32{first} << 16 | second);
            }
        } else {
            u32 word = 0;
            if (code_bytes(pc, &word, sizeof(word))) undefined = unsupported_coprocessor(word);
        }
        const bool hooked = !(stepping_ && *stepping_ == pc) && is_trap(pc);
        if (!hooked && !undefined) return true;
        const bool first_in_block =
            ir.current_location.PC() == A32::LocationDescriptor{ir.block.Location()}.PC();
        if (!first_in_block) {
            /* Begin a new block at the trap so it is always a block entry. */
            ir.SetTerm(IR::Term::LinkBlock{ir.current_location});
            return false;
        }
        ir.UpdateUpperLocationDescriptor();
        ir.BranchWritePC(ir.Imm32(pc));
        ir.ExceptionRaised(hooked ? kHookTrap : kScreenTrap);
        ir.SetTerm(IR::Term::CheckHalt{IR::Term::ReturnToDispatch{}});
        /* A nonempty range lets range invalidation find this trap block. */
        ir.current_location = ir.current_location.AdvancePC(static_cast<int>(size));
        return false;
    }

    std::uint8_t MemoryRead8(A32::VAddr address) override { return guest_read<u8>(address); }
    std::uint16_t MemoryRead16(A32::VAddr address) override { return guest_read<u16>(address); }
    std::uint32_t MemoryRead32(A32::VAddr address) override { return guest_read<u32>(address); }
    std::uint64_t MemoryRead64(A32::VAddr address) override { return guest_read<u64>(address); }
    void MemoryWrite8(A32::VAddr address, std::uint8_t value) override { guest_write(address, value); }
    void MemoryWrite16(A32::VAddr address, std::uint16_t value) override { guest_write(address, value); }
    void MemoryWrite32(A32::VAddr address, std::uint32_t value) override { guest_write(address, value); }
    void MemoryWrite64(A32::VAddr address, std::uint64_t value) override { guest_write(address, value); }

    bool MemoryWriteExclusive8(A32::VAddr address, std::uint8_t value, std::uint8_t expected) override
    {
        return guest_exclusive(address, value, expected);
    }
    bool MemoryWriteExclusive16(A32::VAddr address, std::uint16_t value, std::uint16_t expected) override
    {
        return guest_exclusive(address, value, expected);
    }
    bool MemoryWriteExclusive32(A32::VAddr address, std::uint32_t value, std::uint32_t expected) override
    {
        return guest_exclusive(address, value, expected);
    }
    bool MemoryWriteExclusive64(A32::VAddr address, std::uint64_t value, std::uint64_t expected) override
    {
        return guest_exclusive(address, value, expected);
    }

    /* Allow Dynarmic's A32ConstantMemoryReads pass to fold compile-time
     * constant reads (ARM32 PC-relative .text literal pools and .rodata
     * constants) on private HOST_RAM read-only pages that are not mapped
     * writable anywhere in the domain and have no active MEMORY_WRITE hooks. */
    bool IsReadOnlyMemory(A32::VAddr address) override
    {
        if (!watch_ranges_.empty()) return false;
        const u32 page = page_of(address);
        if ((as_->flags[page] & kWatched) || !page_ro_foldable(as_->flags[page])) return false;
        const u32 offset = address & kPageMask;
        const bool spans_next = offset > kPageSize - 8;
        if (spans_next) {
            if (page + 1 >= kPageCount || (as_->flags[page + 1] & kWatched) ||
                !page_ro_foldable(as_->flags[page + 1])) return false;
        }
        try {
            if (!domain_->try_fold_ro(reinterpret_cast<uintptr_t>(as_->backing[page]), kPageSize))
                return false;
            if (spans_next &&
                !domain_->try_fold_ro(reinterpret_cast<uintptr_t>(as_->backing[page + 1]), kPageSize))
                return false;
        } catch (const std::bad_alloc &) {
            return false;
        }
        if (!folded_ro_bits_.set(page)) return false;
        if (spans_next && !folded_ro_bits_.set(page + 1)) return false;
        has_folded_ro_ = true;
        if (domain_->boot_profile_enabled)
            domain_->profile_folded_ro_marks.fetch_add(spans_next ? 2u : 1u, std::memory_order_relaxed);
        return true;
    }

    void InterpreterFallback(A32::VAddr pc, size_t) override { raise(Pending::Undefined, pc); }

    void CallSVC(std::uint32_t) override
    {
        pending_ = Pending::Svc;
        if (running_) running_->HaltExecution(kEventHalt);
    }

    void ExceptionRaised(A32::VAddr pc, A32::Exception exception) override
    {
        if (exception == kHookTrap) {
            raise(Pending::Trap, pc);
            return;
        }
        if (exception == kScreenTrap) {
            raise(Pending::Screened, pc);
            return;
        }
        switch (exception) {
        case A32::Exception::Breakpoint:
            raise(Pending::Breakpoint, pc);
            return;
        case A32::Exception::UndefinedInstruction:
        case A32::Exception::UnpredictableInstruction:
        case A32::Exception::DecodeError:
            raise(Pending::Undefined, pc);
            return;
        case A32::Exception::NoExecuteFault: {
            /* A Thumb-32 instruction whose first halfword ends a fetchable
             * page fails on the next page; report that page instead. */
            u64 at = pc;
            if (fetchable(pc)) at = (u64{pc} | kPageMask) + 1;
            const bool mapped = at < kAddressSpace && (as_->flags[page_of(at)] & kMapped);
            const u32 size = (running_ && (running_->Cpsr() & kCpsrThumb)) ? 2 : 4;
            fault_ = Fault{static_cast<u32>(at), size, KIKI_CPU_EXEC,
                mapped ? KIKI_CPU_FETCH_PROTECTED : KIKI_CPU_FETCH_UNMAPPED, 0};
            raise(Pending::Fault, pc);
            return;
        }
        default:
            return; /* Hints are not hooked; nothing else is raised. */
        }
    }

    void AddTicks(std::uint64_t ticks) override { ticks_used_ += ticks; }

    std::uint64_t GetTicksRemaining() override
    {
        return tick_budget_ > ticks_used_ ? tick_budget_ - ticks_used_ : 0;
    }

private:
    enum class Pending { None, Svc, Breakpoint, Undefined, Screened, Fault, Trap };

    struct Fault {
        u32 address;
        u32 size;
        u32 access;
        kiki_cpu_status_t status;
        u64 value;
    };

    static u32 page_of(u64 address) { return static_cast<u32>(address >> kPageBits); }
    static u32 pages_in(u64 size) { return static_cast<u32>(size >> kPageBits); }

    bool fetchable(u32 address) const
    {
        const u8 flags = as_->flags[page_of(address)];
        return (flags & kMapped) && (flags & KIKI_CPU_EXEC);
    }

    /* Topology edits also drop the halfword before the range: a Thumb-32
     * fetch that failed on the edited page cached its fault block there. */
    void invalidate_topology(u64 address, u64 size)
    {
        const u64 lead = std::min<u64>(address, 2);
        const u64 begin = address - lead;
        const u64 span = size + lead;
        if (shared_address_space_) {
            for (kiki_cpu_t *member = owner_->domain->cpus; member; member = member->domain_next)
                static_cast<Cpu *>(member->implementation)->invalidate(begin, span);
            return;
        }
        invalidate(begin, span);
    }

    bool any_folded_ro_in_range(u32 first, u32 count) const
    {
        if (shared_address_space_) {
            for (kiki_cpu_t *member = owner_->domain->cpus; member; member = member->domain_next) {
                const Cpu *peer = static_cast<const Cpu *>(member->implementation);
                if (peer->has_folded_ro_ && peer->folded_ro_bits_.any_in_range(first, count))
                    return true;
            }
            return false;
        }
        return has_folded_ro_ && folded_ro_bits_.any_in_range(first, count);
    }

    template<typename T> static void store(void *out, T value) { std::memcpy(out, &value, sizeof(value)); }

    /* Size of the instruction at pc in the current instruction set. */
    u32 instruction_size(u32 pc, bool thumb) const
    {
        if (!thumb) return 4;
        u16 first = 0;
        return code_bytes(pc, &first, sizeof(first)) && (first & 0xf800) >= 0xe800 ? 4 : 2;
    }

    bool screened_condition_passed(const A32::Jit &jit, u32 pc) const
    {
        const u32 cpsr = jit.Cpsr();
        if (cpsr & kCpsrThumb) {
            const u32 it = it_state(cpsr);
            return (it & 0xf) == 0 || condition_passed(it >> 4, cpsr);
        }
        u32 word = 0;
        return !code_bytes(pc, &word, sizeof(word)) || condition_passed(word >> 28, cpsr);
    }

    /* Retire a condition-failed instruction: advance PC and, in Thumb, ITSTATE. */
    void skip_instruction(A32::Jit &jit, u32 pc)
    {
        const u32 cpsr = jit.Cpsr();
        const bool thumb = cpsr & kCpsrThumb;
        jit.Regs()[15] = pc + instruction_size(pc, thumb);
        if (!thumb) return;
        u32 it = it_state(cpsr);
        it = (it & 7) == 0 ? 0 : (it & 0xe0) | ((it << 1) & 0x1f);
        jit.SetCpsr(with_it_state(cpsr, it));
    }

    std::array<u32, 16> &regs() { return driving_ ? driving_->Regs() : arch_.regs; }
    std::array<u32, 64> &ext() { return driving_ ? driving_->ExtRegs() : arch_.ext; }
    u32 cpsr() const { return driving_ ? driving_->Cpsr() : arch_.cpsr; }
    void set_cpsr(u32 value) { if (driving_) driving_->SetCpsr(value); else arch_.cpsr = value; }
    u32 fpscr() const { return driving_ ? driving_->Fpscr() : arch_.fpscr; }
    void set_fpscr(u32 value) { if (driving_) driving_->SetFpscr(value); else arch_.fpscr = value; }

    kiki_cpu_status_t scalar(u32 &slot, void *value, bool write, u32 word)
    {
        if (write) slot = word;
        else store(value, slot);
        return KIKI_CPU_OK;
    }

    /* Like the pinned backend, a PC write interworks: bit 0 selects Thumb. */
    kiki_cpu_status_t program_counter(void *value, bool write, u32 word)
    {
        if (write) set_pc(word);
        else store(value, regs()[15]);
        return KIKI_CPU_OK;
    }

    void set_pc(u32 value)
    {
        regs()[15] = value & ~1u;
        set_cpsr((cpsr() & ~kCpsrThumb) | ((value & 1u) ? kCpsrThumb : 0));
    }

    kiki_cpu_status_t vector(u32 first, u32 words, void *value, bool write)
    {
        u32 *slots = ext().data() + first;
        if (write) std::memcpy(slots, value, words * sizeof(u32));
        else std::memcpy(value, slots, words * sizeof(u32));
        return KIKI_CPU_OK;
    }

    void load(A32::Jit &jit)
    {
        jit.Regs() = arch_.regs;
        jit.ExtRegs() = arch_.ext;
        jit.SetCpsr(arch_.cpsr);
        jit.SetFpscr(arch_.fpscr);
    }

    void save(const A32::Jit &jit)
    {
        arch_.regs = jit.Regs();
        arch_.ext = jit.ExtRegs();
        arch_.cpsr = jit.Cpsr();
        arch_.fpscr = jit.Fpscr();
    }

    A32::Jit *engine(bool counted)
    {
        std::unique_ptr<A32::Jit> &slot = jits_[counted ? 1 : 0];
        if (slot) return slot.get();
        A32::UserConfig config;
        config.callbacks = this;
        config.processor_id = processor_;
        config.global_monitor = &domain_->monitor;
        config.arch_version = owner_->model == KIKI_CPU_ARMV5TE
            ? A32::ArchVersion::v5TE : A32::ArchVersion::v7;
        config.page_table = reinterpret_cast<
            std::array<std::uint8_t *, A32::UserConfig::NUM_PAGE_TABLE_ENTRIES> *>(as_->fast);
        config.page_table_writable_bit = true;
        /* Accesses that straddle two pages take the callback path: adjacent
         * guest pages need not be adjacent host memory. */
        config.detect_misaligned_access_via_page_table = 16 | 32 | 64 | 128;
        config.only_detect_misalignment_via_page_table_on_page_boundary = true;
        config.coprocessors.fill(absent_);
        config.coprocessors[15] = cp15_;
        config.define_unpredictable_behaviour = true;
        config.check_halt_on_memory_access = true;
        config.enable_cycle_counting = counted;
        config.code_cache_size = code_cache_bytes_;
        /* On x64, terminal handlers check halt_reason and cycles_remaining on
         * RSB and fast-dispatch paths, so fast dispatch is safe by default. On
         * other hosts, leave it opt-in until their terminal handlers match. */
        if (!fast_dispatch_) config.optimizations &= ~OptimizationFlag::FastDispatch;
        try {
            slot = std::make_unique<A32::Jit>(config);
        } catch (...) {
            return nullptr; /* std::bad_alloc, or Xbyak::Error for the code cache. */
        }
        if (domain_->boot_profile_enabled) {
            if (counted) domain_->profile_jit_counted.fetch_add(1, std::memory_order_relaxed);
            else domain_->profile_jit_uncounted.fetch_add(1, std::memory_order_relaxed);
            const u64 live = domain_->profile_jit_live.fetch_add(1, std::memory_order_relaxed) + 1;
            Domain::note_peak(domain_->profile_jit_peak, live);
        }
        return slot.get();
    }

    void set_run_end(u64 end)
    {
        std::optional<u32> next;
        if (end && end < kAddressSpace) next = static_cast<u32>(end);
        if (next == run_end_) return;
        if (run_end_) invalidate(*run_end_, 1);
        if (next) invalidate(*next, 1);
        run_end_ = next;
    }

    bool is_trap(u32 pc) const
    {
        if (run_end_ && *run_end_ == pc) return true;
        if (trap_everywhere_) return true;
        for (const auto &range : trap_ranges_)
            if (pc >= range.first && pc < range.second) return true;
        return false;
    }

    void rebuild_traps(const kiki_cpu_hook_t *extra)
    {
        std::vector<std::pair<u64, u64>> ranges;
        bool everywhere = false;
        auto add = [&](const kiki_cpu_hook_t *hook) {
            if (!(hook->events & (KIKI_CPU_EVENT_INSTRUCTION | KIKI_CPU_EVENT_BLOCK))) return;
            if (!hook->end) everywhere = true;
            else ranges.emplace_back(hook->begin, hook->end);
        };
        for (const kiki_cpu_hook_t *hook = owner_->hooks; hook; hook = hook->next) add(hook);
        if (extra) add(extra);
        trap_ranges_ = std::move(ranges);
        trap_everywhere_ = everywhere;
    }

    void rebuild_watches(const kiki_cpu_hook_t *extra)
    {
        std::vector<std::pair<u64, u64>> ranges;
        auto add = [&](const kiki_cpu_hook_t *hook) {
            if (!(hook->events & KIKI_CPU_EVENT_MEMORY_WRITE)) return;
            const u64 begin = hook->end ? hook->begin : 0;
            const u64 end = hook->end ? std::min(hook->end, kAddressSpace) : kAddressSpace;
            if (begin < end) ranges.emplace_back(begin, end);
        };
        for (const kiki_cpu_hook_t *hook = owner_->hooks; hook; hook = hook->next) add(hook);
        if (extra) add(extra);
        if (shared_address_space_ && !ranges.empty() && !as_->watch_counts)
            as_->watch_counts = std::make_unique<u16[]>(kPageCount);
        for (const auto &range : watch_ranges_) mark_watched(range, false);
        watch_ranges_ = std::move(ranges);
        for (const auto &range : watch_ranges_) mark_watched(range, true);
        /* A MEMORY_WRITE hook can modify folded data via kiki_cpu_write_memory
         * mid-block; drop previously folded blocks while any write hook lives. */
        if (!watch_ranges_.empty()) {
            if (shared_address_space_) {
                bool any_folded = has_folded_ro_;
                for (kiki_cpu_t *member = owner_->domain->cpus; member && !any_folded; member = member->domain_next)
                    any_folded = static_cast<const Cpu *>(member->implementation)->has_folded_ro_;
                if (any_folded) {
                    domain_->bump_folded_ro_epoch();
                    flush_folded_ro();
                }
            } else if (has_folded_ro_) {
                flush_folded_ro();
            }
        }
    }

    void mark_watched(const std::pair<u64, u64> &range, bool watched)
    {
        const u32 first = page_of(range.first);
        const u32 last = page_of(range.second - 1);
        if (shared_address_space_) {
            if (!as_->watch_counts) return;
            for (u32 page = first;; ++page) {
                if (watched) {
                    if (as_->watch_counts[page] < UINT16_MAX) as_->watch_counts[page]++;
                } else if (as_->watch_counts[page] > 0) {
                    as_->watch_counts[page]--;
                }
                as_->flags[page] = as_->watch_counts[page]
                    ? (as_->flags[page] | kWatched) : (as_->flags[page] & ~kWatched);
                refresh(page);
                if (page == last) break;
            }
            return;
        }
        for (u32 page = first;; ++page) {
            as_->flags[page] = watched ? (as_->flags[page] | kWatched) : (as_->flags[page] & ~kWatched);
            refresh(page);
            if (page == last) break;
        }
    }

    /* Every mapped readable page with an even host pointer enters the page table
     * so loads run inline without callbacks. Bit 0 marks inline write permission
     * (writable, non-watched, and either non-executable or covered by announced
     * code writes); read-only, watched, and unannounced executable pages leave
     * bit 0 clear so stores still take the callback path. */
    void refresh(u32 page)
    {
        const u8 flags = as_->flags[page];
        u8 *host = as_->backing[page];
        const bool readable = (flags & kMapped) && (flags & KIKI_CPU_READ)
            && host && (reinterpret_cast<uintptr_t>(host) & uintptr_t{1}) == 0;
        if (!readable) {
            as_->fast[page] = nullptr;
            return;
        }
        const bool writable = (flags & KIKI_CPU_WRITE) && !(flags & kWatched)
            && (announced_code_writes_ || !(flags & KIKI_CPU_EXEC));
        as_->fast[page] = writable
            ? reinterpret_cast<u8 *>(reinterpret_cast<uintptr_t>(host) | uintptr_t{1})
            : host;
    }

    bool all_mapped(u64 address, size_t size) const
    {
        const u64 end = address + size;
        if (end > kAddressSpace) return false;
        for (u64 at = address & ~u64{kPageMask}; at < end; at += kPageSize)
            if (!(as_->flags[page_of(at)] & kMapped)) return false;
        return true;
    }

    u8 *host_pointer(u32 address) const { return as_->backing[page_of(address)] + (address & kPageMask); }

    void copy_out(u32 address, void *bytes, size_t size) const
    {
        u8 *out = static_cast<u8 *>(bytes);
        while (size) {
            const size_t chunk = std::min<size_t>(size, kPageSize - (address & kPageMask));
            std::memcpy(out, host_pointer(address), chunk);
            out += chunk;
            address += static_cast<u32>(chunk);
            size -= chunk;
        }
    }

    void copy_in(u32 address, const void *bytes, size_t size) const
    {
        const u8 *in = static_cast<const u8 *>(bytes);
        while (size) {
            const size_t chunk = std::min<size_t>(size, kPageSize - (address & kPageMask));
            std::memcpy(host_pointer(address), in, chunk);
            in += chunk;
            address += static_cast<u32>(chunk);
            size -= chunk;
        }
    }

    /* Update Domain::spans across contiguous host-backing runs of [first, first + count).
     * When total_delta == -1 (unmap/dtor), new_writable is ignored and the
     * page's existing write flag is subtracted. When total_delta == 0 (protect),
     * new_writable is 0 or 1 and the delta against existing flags is applied. */
    bool adjust_guest_spans(u32 first, u32 count, int total_delta, int new_writable)
    {
        bool bumped = false;
        for (u32 i = 0; i < count;) {
            const u32 page = first + i;
            const u8 f = as_->flags[page];
            if (!(f & kMapped) || !as_->backing[page]) { ++i; continue; }
            const int old_w = (f & KIKI_CPU_WRITE) ? 1 : 0;
            const int w_delta = total_delta < 0 ? -old_w : (new_writable - old_w);
            u8 *run_host = as_->backing[page];
            u32 j = i + 1;
            while (j < count) {
                const u32 p2 = first + j;
                const u8 f2 = as_->flags[p2];
                if (!(f2 & kMapped) || as_->backing[p2] != run_host + size_t{j - i} * kPageSize) break;
                const int w2 = (f2 & KIKI_CPU_WRITE) ? 1 : 0;
                if (w2 != old_w) break;
                ++j;
            }
            if (total_delta != 0 || w_delta != 0) {
                try {
                    if (domain_->adjust_span(reinterpret_cast<uintptr_t>(run_host),
                            size_t{j - i} * kPageSize, total_delta, w_delta))
                        bumped = true;
                } catch (const std::bad_alloc &) {
                    /* Fail safe on OOM during teardown/protect: force global epoch bump. */
                    domain_->bump_folded_ro_epoch();
                    bumped = true;
                }
            }
            i = j;
        }
        return bumped;
    }

    void mark_code_fetched(u32 address, u32 size)
    {
        const u64 end = u64{address} + size;
        for (u64 at = address; at < end; at = (at | kPageMask) + 1) {
            if (at >= kAddressSpace) break;
            const u32 page = page_of(at);
            if ((as_->flags[page] & (kMapped | KIKI_CPU_EXEC)) == (kMapped | KIKI_CPU_EXEC)
                && !fetched_exec_bits_.test(page) && as_->backing[page]) {
                domain_->mark_fetched_exec(reinterpret_cast<uintptr_t>(as_->backing[page]), kPageSize);
                if (fetched_exec_bits_.set(page))
                    has_fetched_exec_ = true;
            }
        }
    }

    static bool page_ro_foldable(u8 flags)
    {
        /* Require mapped, readable, non-writable private HOST_RAM (excluding
         * MAP_SHARED file views and borrowed host-mutated buffers). */
        return (flags & (kMapped | KIKI_CPU_READ | KIKI_CPU_WRITE | kHostRam))
            == (kMapped | KIKI_CPU_READ | kHostRam);
    }

    void flush_folded_ro()
    {
        const u64 epoch = domain_->folded_ro_epoch.load(std::memory_order_acquire);
        if (has_folded_ro_) {
            folded_ro_bits_.clear_all();
            has_folded_ro_ = false;
        }
        if (has_fetched_exec_) {
            fetched_exec_bits_.clear_all();
            has_fetched_exec_ = false;
        }
        flush();
        seen_folded_ro_epoch_ = epoch;
    }

    bool touches_folded_ro(u64 address, size_t size) const
    {
        if (!has_folded_ro_ || !size || address >= kAddressSpace) return false;
        const u64 end = std::min<u64>(address + size, kAddressSpace);
        const u32 first = page_of(address);
        const u32 last = page_of(end - 1);
        return folded_ro_bits_.any_in_range(first, last - first + 1);
    }

    /* Host writes may change code or folded read-only data (on this CPU or any
     * peer in the domain) and invalidate reservations. */
    void after_host_write(u64 address, size_t size)
    {
        bool domain_bumped = false;
        if (size && address < kAddressSpace) {
            const u64 end = std::min<u64>(address + size, kAddressSpace);
            u64 at = address;
            while (at < end) {
                const u32 page = page_of(at);
                const size_t offset = static_cast<size_t>(at & kPageMask);
                const size_t chunk = std::min<size_t>(static_cast<size_t>(end - at), kPageSize - offset);
                if ((as_->flags[page] & kMapped) && as_->backing[page]) {
                    if (domain_->invalidate_host_range(
                            reinterpret_cast<uintptr_t>(as_->backing[page] + offset), chunk,
                            shared_address_space_))
                        domain_bumped = true;
                }
                at += chunk;
            }
        }
        if (domain_bumped || touches_folded_ro(address, size)) flush_folded_ro();
        else if (!shared_address_space_ && touches_code(address, size)) invalidate(address, size);
        domain_->monitor.Clear();
    }

    bool touches_code(u64 address, size_t size) const
    {
        const u64 end = address + size;
        for (u64 at = address & ~u64{kPageMask}; at < end; at += kPageSize)
            if (as_->flags[page_of(at)] & KIKI_CPU_EXEC) return true;
        return false;
    }

    /* First failing page decides the fault status, as the pinned backend. */
    bool guest_access_allowed(u32 address, u32 size, u32 access, kiki_cpu_status_t *status) const
    {
        const u64 end = u64{address} + size;
        for (u64 at = address; at < end; at = (at | kPageMask) + 1) {
            if (at >= kAddressSpace) {
                *status = access == KIKI_CPU_READ ? KIKI_CPU_READ_UNMAPPED : KIKI_CPU_WRITE_UNMAPPED;
                return false;
            }
            const u8 flags = as_->flags[page_of(at)];
            if (!(flags & kMapped)) {
                *status = access == KIKI_CPU_READ ? KIKI_CPU_READ_UNMAPPED : KIKI_CPU_WRITE_UNMAPPED;
                return false;
            }
            if (!(flags & access)) {
                *status = access == KIKI_CPU_READ ? KIKI_CPU_READ_PROTECTED : KIKI_CPU_WRITE_PROTECTED;
                return false;
            }
        }
        return true;
    }

    bool code_bytes(u32 address, void *out, u32 size) const
    {
        const u32 offset = address & kPageMask;
        if (offset <= kPageSize - size) {
            const u32 page = page_of(address);
            if ((as_->flags[page] & (kMapped | KIKI_CPU_EXEC)) != (kMapped | KIKI_CPU_EXEC))
                return false;
            std::memcpy(out, as_->backing[page] + offset, size);
            return true;
        }
        const u64 end = u64{address} + size;
        for (u64 at = address; at < end; at = (at | kPageMask) + 1) {
            if (at >= kAddressSpace) return false;
            const u8 flags = as_->flags[page_of(at)];
            if (!(flags & kMapped) || !(flags & KIKI_CPU_EXEC)) return false;
        }
        copy_out(address, out, size);
        return true;
    }

    void raise(Pending kind, u32 pc)
    {
        if (pending_ != Pending::None && pending_ != Pending::Svc) return;
        pending_ = kind;
        pending_pc_ = pc;
        if (running_)
            running_->HaltExecution(kind == Pending::Fault ? HaltReason::MemoryAbort : kEventHalt);
    }

    void memory_fault(u32 address, u32 size, u32 access, kiki_cpu_status_t status, u64 value)
    {
        if (pending_ == Pending::Fault) return;
        fault_ = Fault{address, size, access, status, value};
        pending_ = Pending::Fault;
        if (running_) running_->HaltExecution(HaltReason::MemoryAbort);
    }

    template<typename T> T guest_read_slow(u32 address)
    {
        kiki_cpu_status_t status = KIKI_CPU_OK;
        if (!guest_access_allowed(address, sizeof(T), KIKI_CPU_READ, &status)) {
            memory_fault(address, sizeof(T), KIKI_CPU_READ, status, 0);
            return 0;
        }
        T value;
        copy_out(address, &value, sizeof(T));
        return value;
    }

    template<typename T> T guest_read(u32 address)
    {
        const u32 offset = address & kPageMask;
        bool single_page = true;
        if constexpr (sizeof(T) > 1) single_page = offset <= kPageSize - sizeof(T);
        if (single_page) {
            const u32 page = page_of(address);
            if ((as_->flags[page] & (kMapped | KIKI_CPU_READ)) == (kMapped | KIKI_CPU_READ)) {
                T value;
                std::memcpy(&value, as_->backing[page] + offset, sizeof(T));
                return value;
            }
        }
        return guest_read_slow<T>(address);
    }

    template<typename T> void guest_write_slow(u32 address, T value)
    {
        kiki_cpu_status_t status = KIKI_CPU_OK;
        if (!guest_access_allowed(address, sizeof(T), KIKI_CPU_WRITE, &status)) {
            memory_fault(address, sizeof(T), KIKI_CPU_WRITE, status, value);
            return;
        }
        observe_write(address, sizeof(T), value);
        copy_in(address, &value, sizeof(T));
        if (!announced_code_writes_ && touches_code(address, sizeof(T))) invalidate(address, sizeof(T));
    }

    template<typename T> void guest_write(u32 address, T value)
    {
        const u32 offset = address & kPageMask;
        bool single_page = true;
        if constexpr (sizeof(T) > 1) single_page = offset <= kPageSize - sizeof(T);
        if (single_page) {
            const u32 page = page_of(address);
            const u8 check_mask = static_cast<u8>(
                kMapped | KIKI_CPU_WRITE | kWatched | (announced_code_writes_ ? 0 : KIKI_CPU_EXEC));
            if ((as_->flags[page] & check_mask) == (kMapped | KIKI_CPU_WRITE)) {
                std::memcpy(as_->backing[page] + offset, &value, sizeof(T));
                return;
            }
        }
        guest_write_slow(address, value);
    }

    template<typename T> bool guest_exclusive_slow(u32 address, T value, T expected)
    {
        kiki_cpu_status_t status = KIKI_CPU_OK;
        if (!guest_access_allowed(address, sizeof(T), KIKI_CPU_WRITE, &status)) {
            memory_fault(address, sizeof(T), KIKI_CPU_WRITE, status, value);
            return false;
        }
        observe_write(address, sizeof(T), value);
        bool stored;
        if (address & (sizeof(T) - 1)) {
            T current;
            copy_out(address, &current, sizeof(T));
            stored = current == expected;
            if (stored) copy_in(address, &value, sizeof(T));
        } else {
            T *slot = reinterpret_cast<T *>(host_pointer(address));
            stored = compare_exchange_guest(slot, expected, value);
        }
        if (stored && !announced_code_writes_ && touches_code(address, sizeof(T))) invalidate(address, sizeof(T));
        return stored;
    }

    template<typename T> bool guest_exclusive(u32 address, T value, T expected)
    {
        /* Aligned single-page non-watched exclusives skip loop checks,
         * shrinking the critical section held under ExclusiveMonitor::SpinLock. */
        if ((address & (sizeof(T) - 1)) == 0) {
            const u32 page = page_of(address);
            const u8 check_mask = static_cast<u8>(
                kMapped | KIKI_CPU_WRITE | kWatched | (announced_code_writes_ ? 0 : KIKI_CPU_EXEC));
            if ((as_->flags[page] & check_mask) == (kMapped | KIKI_CPU_WRITE)) {
                T *slot = reinterpret_cast<T *>(as_->backing[page] + (address & kPageMask));
                return compare_exchange_guest(slot, expected, value);
            }
        }
        return guest_exclusive_slow(address, value, expected);
    }

    /* MEMORY_WRITE observers run inside translated code, before the store,
     * with event.pc 0; their register view may lag the current instruction. */
    void observe_write(u32 address, u32 size, u64 value)
    {
        if (watch_ranges_.empty()) return;
        const u64 end = u64{address} + size;
        bool watched = false;
        for (u64 at = address; at < end && !watched; at = (at | kPageMask) + 1)
            watched = (as_->flags[page_of(at)] & kWatched) != 0;
        if (!watched) return;
        const kiki_cpu_event_t event{KIKI_CPU_EVENT_MEMORY_WRITE, 0, address, size,
            KIKI_CPU_WRITE, KIKI_CPU_OK, static_cast<int64_t>(value)};
        for (kiki_cpu_hook_t *hook = owner_->hooks; hook; hook = hook->next)
            (void)kiki_cpu_deliver(hook, &event);
    }

    /* Matching SVC/breakpoint subscribers claim the trap, as the pinned
     * backend's single interrupt dispatcher does. */
    bool dispatch_trap(const kiki_cpu_event_t &event)
    {
        bool handled = false;
        for (kiki_cpu_hook_t *hook = owner_->hooks; hook; hook = hook->next) {
            if (!kiki_cpu_hook_matches(hook, &event)) continue;
            handled = true;
            (void)kiki_cpu_deliver(hook, &event);
        }
        return handled;
    }

    bool deliver_retry(const kiki_cpu_event_t &event)
    {
        bool retry = false;
        for (kiki_cpu_hook_t *hook = owner_->hooks; hook; hook = hook->next)
            if (kiki_cpu_deliver(hook, &event)) retry = true;
        return retry;
    }

    void deliver_code_events(u32 pc, bool thumb)
    {
        const u32 size = instruction_size(pc, thumb);
        const kiki_cpu_event_t block{KIKI_CPU_EVENT_BLOCK, pc, pc, size, 0, KIKI_CPU_OK, 0};
        for (kiki_cpu_hook_t *hook = owner_->hooks; hook; hook = hook->next)
            (void)kiki_cpu_deliver(hook, &block);
        if (stop_now_) return;
        const kiki_cpu_event_t instruction{KIKI_CPU_EVENT_INSTRUCTION, pc, pc, size, 0, KIKI_CPU_OK, 0};
        for (kiki_cpu_hook_t *hook = owner_->hooks; hook; hook = hook->next)
            (void)kiki_cpu_deliver(hook, &instruction);
    }

    kiki_cpu_t *owner_;
    Domain *domain_;
    size_t processor_ = 0;
    bool slot_ = false;
    bool shared_address_space_ = false;
    bool announced_code_writes_ = false;
    bool fast_dispatch_ = false;
    bool has_folded_ro_ = false;
    bool has_fetched_exec_ = false;
    u64 seen_folded_ro_epoch_ = 0;
    size_t code_cache_bytes_ = size_t{64} << 20;

    AddressSpace owned_as_;
    AddressSpace *as_ = nullptr;
    SparsePageBitset folded_ro_bits_;
    SparsePageBitset fetched_exec_bits_;

    ArchState arch_;
    std::shared_ptr<Coprocessor> cp15_;
    std::shared_ptr<Coprocessor> absent_;
    std::unique_ptr<A32::Jit> jits_[2]; /* [0] uncounted, [1] counted */
    A32::Jit *driving_ = nullptr;       /* engine holding live state in execute() */
    A32::Jit *running_ = nullptr;       /* engine inside Run() or Step() */
    std::atomic<A32::Jit *> active_{nullptr};
    std::atomic<bool> stop_requested_{false};
    bool stop_now_ = false;

    std::vector<std::pair<u64, u64>> trap_ranges_;
    bool trap_everywhere_ = false;
    std::vector<std::pair<u64, u64>> watch_ranges_;
    std::optional<u32> run_end_;
    std::optional<u32> stepping_;

    u64 tick_budget_ = 0;
    u64 ticks_used_ = 0;
    Pending pending_ = Pending::None;
    u32 pending_pc_ = 0;
    Fault fault_{};
};

Cpu *state(kiki_cpu_t *cpu) { return static_cast<Cpu *>(cpu->implementation); }
Domain *state(kiki_cpu_domain_t *domain) { return static_cast<Domain *>(domain->implementation); }

kiki_cpu_status_t domain_open(kiki_cpu_domain_t *domain)
{
    auto *impl = new (std::nothrow) Domain;
    if (!impl) return KIKI_CPU_NO_MEMORY;
    impl->shared_address_space = (domain->flags & KIKI_CPU_DOMAIN_SHARED_ADDRESS_SPACE) != 0;
    if (impl->shared_address_space && !impl->shared_as.init()) {
        delete impl;
        return KIKI_CPU_NO_MEMORY;
    }
    domain->implementation = impl;
    return KIKI_CPU_OK;
}

void domain_close(kiki_cpu_domain_t *domain) { delete state(domain); }

/* One monitor serves every member either way. Unshared kernels clear local
 * reservations on scheduling; the shared monitor already does that and more. */
kiki_cpu_status_t domain_shared(kiki_cpu_domain_t *, bool) { return KIKI_CPU_OK; }

kiki_cpu_status_t domain_clear(kiki_cpu_domain_t *domain)
{
    state(domain)->monitor.Clear();
    for (kiki_cpu_t *cpu = domain->cpus; cpu; cpu = cpu->domain_next)
        state(cpu)->clear_exclusive();
    return KIKI_CPU_OK;
}

kiki_cpu_status_t cpu_open(kiki_cpu_t *cpu)
{
    Cpu *implementation = new (std::nothrow) Cpu(cpu);
    if (!implementation) return KIKI_CPU_NO_MEMORY;
    kiki_cpu_status_t status = implementation->open();
    if (status != KIKI_CPU_OK) {
        delete implementation;
        return status;
    }
    cpu->implementation = implementation;
    return KIKI_CPU_OK;
}

void cpu_close(kiki_cpu_t *cpu) { delete state(cpu); }

kiki_cpu_status_t cpu_reg(kiki_cpu_t *cpu, kiki_cpu_register_t reg, void *value, bool write)
{
    return state(cpu)->reg(reg, value, write);
}

kiki_cpu_status_t cpu_map(kiki_cpu_t *cpu, uint64_t address, size_t size,
    uint32_t permissions, void *host)
{
    return state(cpu)->map(address, size, permissions, host, nullptr, false);
}

kiki_cpu_status_t cpu_map_host_ram(kiki_cpu_t *cpu, uint64_t address, size_t size,
    uint32_t permissions, void *host)
{
    return state(cpu)->map(address, size, permissions, host, nullptr, true);
}

kiki_cpu_status_t cpu_unmap(kiki_cpu_t *cpu, uint64_t address, size_t size)
{
    return state(cpu)->unmap(address, size);
}

kiki_cpu_status_t cpu_protect(kiki_cpu_t *cpu, uint64_t address, size_t size,
    uint32_t permissions)
{
    return state(cpu)->protect(address, size, permissions);
}

kiki_cpu_status_t cpu_memory(kiki_cpu_t *cpu, uint64_t address, void *bytes,
    size_t size, bool write)
{
    return state(cpu)->host_memory(address, bytes, size, write);
}

kiki_cpu_status_t cpu_invalidate(kiki_cpu_t *cpu, uint64_t address, size_t size)
{
    state(cpu)->invalidate(address, size);
    return KIKI_CPU_OK;
}

kiki_cpu_status_t cpu_execute(kiki_cpu_t *cpu, const kiki_cpu_run_t *run)
{
    return state(cpu)->execute(*run);
}

kiki_cpu_status_t cpu_stop(kiki_cpu_t *cpu, bool asynchronous)
{
    return state(cpu)->stop(asynchronous);
}

kiki_cpu_status_t cpu_clear_exclusive(kiki_cpu_t *cpu)
{
    state(cpu)->clear_exclusive();
    return KIKI_CPU_OK;
}

kiki_cpu_status_t cpu_hook_add(kiki_cpu_hook_t *hook)
{
    return state(hook->cpu)->hooks_changed(hook, true);
}

void cpu_hook_remove(kiki_cpu_hook_t *hook) { (void)state(hook->cpu)->hooks_changed(hook, false); }

kiki_cpu_status_t cpu_context_save(kiki_cpu_context_t *context)
{
    auto *snapshot = new (std::nothrow) ArchState;
    if (!snapshot) return KIKI_CPU_NO_MEMORY;
    state(context->cpu)->capture(*snapshot);
    context->implementation = snapshot;
    return KIKI_CPU_OK;
}

kiki_cpu_status_t cpu_context_restore(kiki_cpu_context_t *context)
{
    state(context->cpu)->restore(*static_cast<ArchState *>(context->implementation));
    return KIKI_CPU_OK;
}

void cpu_context_close(kiki_cpu_context_t *context)
{
    delete static_cast<ArchState *>(context->implementation);
}

kiki_cpu_status_t cpu_map_batch(kiki_cpu_t *cpu, const kiki_cpu_mapping_t *mappings, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        const bool host_ram = (mappings[i].flags & KIKI_CPU_MAPPING_HOST_RAM) != 0;
        kiki_cpu_status_t status = state(cpu)->map(mappings[i].address, mappings[i].size,
            mappings[i].permissions, mappings[i].host, nullptr, host_ram);
        if (status != KIKI_CPU_OK) return status;
    }
    return KIKI_CPU_OK;
}

kiki_cpu_status_t cpu_map_anonymous(kiki_cpu_t *cpu, uint64_t address, size_t size,
    uint32_t permissions)
{
    return state(cpu)->map_anonymous(address, size, permissions);
}

kiki_cpu_status_t cpu_regions(kiki_cpu_t *cpu, kiki_cpu_region_t **regions, uint32_t *count)
{
    return state(cpu)->regions(regions, count);
}

kiki_cpu_status_t cpu_mapping_count(kiki_cpu_t *cpu, uint32_t *count)
{
    *count = state(cpu)->mapping_count();
    return KIKI_CPU_OK;
}

kiki_cpu_status_t cpu_page_size(kiki_cpu_t *, size_t *size)
{
    *size = KIKI_CPU_PAGE_SIZE;
    return KIKI_CPU_OK;
}

kiki_cpu_status_t cpu_flush(kiki_cpu_t *cpu)
{
    state(cpu)->flush();
    return KIKI_CPU_OK;
}

kiki_cpu_status_t cpu_cmpxchg32(kiki_cpu_t *cpu, uint64_t address, uint32_t expected,
    uint32_t desired, bool *stored)
{
    return state(cpu)->cmpxchg32(address, expected, desired, stored);
}

kiki_cpu_status_t cpu_state_create(kiki_cpu_t *, kiki_cpu_state_t *snapshot)
{
    auto *storage = new (std::nothrow) ArchState;
    if (!storage) return KIKI_CPU_NO_MEMORY;
    snapshot->implementation = storage;
    snapshot->size = sizeof(ArchState);
    return KIKI_CPU_OK;
}

kiki_cpu_status_t cpu_state_capture(kiki_cpu_t *cpu, kiki_cpu_state_t *snapshot)
{
    state(cpu)->capture(*static_cast<ArchState *>(snapshot->implementation));
    return KIKI_CPU_OK;
}

kiki_cpu_status_t cpu_state_restore(kiki_cpu_t *cpu, const kiki_cpu_state_t *snapshot)
{
    state(cpu)->restore(*static_cast<const ArchState *>(snapshot->implementation));
    return KIKI_CPU_OK;
}

void cpu_state_close(kiki_cpu_state_t *snapshot)
{
    delete static_cast<ArchState *>(snapshot->implementation);
}

/* Unlike the pinned backend, no ThumbEE: dynarmic does not implement it. */
uint64_t cpu_features(kiki_cpu_model_t model)
{
    const uint64_t arm_base = KIKI_CPU_FEATURE_ARM_SWP | KIKI_CPU_FEATURE_ARM_HALF |
        KIKI_CPU_FEATURE_ARM_THUMB | KIKI_CPU_FEATURE_ARM_FAST_MULT | KIKI_CPU_FEATURE_ARM_EDSP;
    switch (model) {
    case KIKI_CPU_ARMV5TE: return arm_base;
    case KIKI_CPU_ARMV7:
        return arm_base | KIKI_CPU_FEATURE_ARM_VFP | KIKI_CPU_FEATURE_ARM_NEON |
            KIKI_CPU_FEATURE_ARM_VFPV3 | KIKI_CPU_FEATURE_ARM_TLS | KIKI_CPU_FEATURE_ARM_VFPD32;
    default: return 0;
    }
}

kiki_cpu_status_t cpu_check_memory(kiki_cpu_t *cpu, uint64_t address, size_t size, uint32_t access)
{
    return state(cpu)->check_memory(address, size, access);
}

kiki_cpu_status_t cpu_mutate_backing(kiki_cpu_t *cpu, void *backing, size_t size,
    kiki_cpu_backing_mutation_fn mutation, void *user)
{
    return state(cpu)->mutate_backing(backing, size, mutation, user);
}

} // namespace

extern "C" const kiki_cpu_backend_t *kiki_cpu_dynarmic_backend(void)
{
    static const kiki_cpu_backend_t backend = {
        "dynarmic",
        {KIKI_CPU_MODEL_BIT(KIKI_CPU_ARMV5TE) | KIKI_CPU_MODEL_BIT(KIKI_CPU_ARMV7),
         4, 16, 16, false, UINT64_C(1) << 32},
        domain_open, domain_close, cpu_open, cpu_close, cpu_reg, nullptr,
        cpu_map, cpu_unmap, cpu_protect, cpu_memory, cpu_invalidate, cpu_execute,
        cpu_stop, cpu_clear_exclusive, cpu_hook_add, cpu_hook_remove,
        cpu_context_save, cpu_context_restore, cpu_context_close,
        domain_shared, domain_clear, cpu_map_batch, cpu_map_anonymous, cpu_regions,
        cpu_mapping_count, cpu_page_size, cpu_flush, cpu_cmpxchg32,
        cpu_state_create, cpu_state_capture, cpu_state_restore, cpu_state_close,
        cpu_features, cpu_check_memory, cpu_mutate_backing, nullptr, cpu_map_host_ram};
    return &backend;
}
