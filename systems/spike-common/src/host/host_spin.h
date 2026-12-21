#ifndef KIKI_EMU_HOST_SPIN_H
#define KIKI_EMU_HOST_SPIN_H

#if !defined(__STDC_NO_ATOMICS__)
#  include <stdatomic.h>
#endif

#if defined(_MSC_VER)
#  if defined(_M_IX86) || defined(_M_X64)
#    include <immintrin.h>
#  elif defined(_M_ARM64) || defined(_M_ARM)
#    include <intrin.h>
#  endif
#endif

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#else
#  include <sched.h>
#  include <time.h>
#endif

static inline void host_cpu_pause(void)
{
#if defined(_MSC_VER)
#  if defined(_M_IX86) || defined(_M_X64)
	_mm_pause();
#  elif defined(_M_ARM64) || defined(_M_ARM)
	__yield();
#  endif
#elif defined(__i386__) || defined(__x86_64__)
	__asm__ __volatile__("pause" ::: "memory");
#elif defined(__aarch64__) || defined(__arm__)
	__asm__ __volatile__("yield" ::: "memory");
#endif
}

/* Bounded pause followed by OS yield and brief sleep.
 * Prevents bus-lock starvation and priority-inversion livelock when
 * lower-priority emulator threads contend with higher-priority host
 * threads (such as a host's 1000 Hz physics loop) on 4-6 core CPUs. */
static inline void host_spin_backoff(unsigned *spins)
{
	unsigned count = *spins;
	if (count < 128u) {
		/* Short user-mode pause loop so brief critical sections (such as
		 * CPU memory_lock / backing_locks) finish without kernel syscalls
		 * while reducing cache-line ping-pong compared to raw spinning. */
		unsigned pauses = (count < 32u) ? 1u : (count < 64u ? 2u : 4u);
		for (unsigned i = 0; i < pauses; ++i)
			host_cpu_pause();
		*spins = count + 1u;
		return;
	}
#if defined(_WIN32)
	if (count < 512u) {
		*spins = count + 1u;
		/* Periodically call SwitchToThread() (which yields even to
		 * lower-priority ready threads on this core, unlike Sleep(0)),
		 * while keeping frequent pause-spaced probes so running lock
		 * holders finish before we pay a 1 ms Sleep(1). */
		if ((count & 15u) == 0u) {
			if (SwitchToThread())
				return;
		}
		for (unsigned i = 0; i < 4u; ++i)
			host_cpu_pause();
		return;
	}
	/* Reset the spin budget before sleeping so on wakeup the caller runs a
	 * fresh pause/yield burst rather than sleeping again after a single probe. */
	*spins = 0u;
	Sleep(1);
#else
	if (count < 128u) {
		*spins = count + 1u;
		sched_yield();
		return;
	}
	*spins = 0u;
#  if defined(__APPLE__) || defined(_GNU_SOURCE) || defined(_DEFAULT_SOURCE) || \
      defined(_BSD_SOURCE) || \
      (defined(_POSIX_C_SOURCE) && _POSIX_C_SOURCE >= 199309L) || \
      (defined(_XOPEN_SOURCE) && _XOPEN_SOURCE >= 500)
	struct timespec ts = { 0, 50000L }; /* 50 us */
	nanosleep(&ts, NULL);
#  else
	sched_yield();
#  endif
#endif
}

#if !defined(__STDC_NO_ATOMICS__)
static inline void host_spin_lock(atomic_flag *lock)
{
	if (!atomic_flag_test_and_set_explicit(lock, memory_order_acquire))
		return;
	unsigned spins = 0u;
	while (atomic_flag_test_and_set_explicit(lock, memory_order_acquire))
		host_spin_backoff(&spins);
}

static inline void host_spin_unlock(atomic_flag *lock)
{
	atomic_flag_clear_explicit(lock, memory_order_release);
}
#endif

/* Zero-destroy low-latency lock for synchronous host-facing paths (such as
 * 1 kHz switch injection). On Windows SRWLOCK requires no destruction, stays
 * user-mode when uncontended, wakes waiters immediately on release, and
 * leverages kernel priority boost instead of a blind 1 ms Sleep(1). */
#if defined(_WIN32)
typedef SRWLOCK host_fast_lock_t;
#  define HOST_FAST_LOCK_INIT SRWLOCK_INIT
static inline void host_fast_lock_init(host_fast_lock_t *lock)
{
	InitializeSRWLock(lock);
}
static inline void host_fast_lock(host_fast_lock_t *lock)
{
	AcquireSRWLockExclusive(lock);
}
static inline int host_fast_trylock(host_fast_lock_t *lock)
{
	return TryAcquireSRWLockExclusive(lock) != 0;
}
static inline void host_fast_unlock(host_fast_lock_t *lock)
{
	ReleaseSRWLockExclusive(lock);
}
#elif !defined(__STDC_NO_ATOMICS__)
typedef atomic_flag host_fast_lock_t;
#  define HOST_FAST_LOCK_INIT ATOMIC_FLAG_INIT
static inline void host_fast_lock_init(host_fast_lock_t *lock)
{
	atomic_flag_clear_explicit(lock, memory_order_relaxed);
}
static inline void host_fast_lock(host_fast_lock_t *lock)
{
	host_spin_lock(lock);
}
static inline int host_fast_trylock(host_fast_lock_t *lock)
{
	return !atomic_flag_test_and_set_explicit(lock, memory_order_acquire);
}
static inline void host_fast_unlock(host_fast_lock_t *lock)
{
	host_spin_unlock(lock);
}
#endif

#endif /* KIKI_EMU_HOST_SPIN_H */
