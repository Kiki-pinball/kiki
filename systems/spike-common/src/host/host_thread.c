#include "host/host_thread.h"
#include "host/diagnostic_env.h"
#include "host/run_log.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32) && defined(_MSC_VER)
#  include <intrin.h>
#endif

/* Demote Kiki worker threads below NORMAL by default so an embedding host's
 * real-time simulation, render, and audio threads stay ahead on 4-6 core CPUs.
 * Set KIKI_THREAD_PRIORITY=normal to keep default OS priority. */
static int host_thread_demote_enabled(void)
{
#if defined(_MSC_VER)
	static volatile long cached;
	long state = _InterlockedCompareExchange(&cached, 0, 0);
	if (state != 0)
		return state > 0;
	const char *env = kiki_diagnostic_getenv("KIKI_THREAD_PRIORITY");
	long desired = (env && strcmp(env, "normal") == 0) ? -1L : 1L;
	_InterlockedExchange(&cached, desired);
	return desired > 0;
#else
	static int cached;
	int state = __atomic_load_n(&cached, __ATOMIC_ACQUIRE);
	if (state != 0)
		return state > 0;
	const char *env = kiki_diagnostic_getenv("KIKI_THREAD_PRIORITY");
	int desired = (env && strcmp(env, "normal") == 0) ? -1 : 1;
	__atomic_store_n(&cached, desired, __ATOMIC_RELEASE);
	return desired > 0;
#endif
}

#if defined(_WIN32)
/* ---------------- Windows ---------------- */
#include <windows.h>
#include <process.h>
#include "host/host_spin.h"

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

struct host_thread {
	HANDLE h;
	HANDLE sleep_timer;
	HANDLE cond_wake_event;
	void (*entry)(void *);
	void *arg;
};

/* MinGW ignores __declspec(thread); use C11 TLS outside the MSVC lane. */
#if defined(_MSC_VER)
static __declspec(thread) struct host_thread *current_host_thread;
#else
static _Thread_local struct host_thread *current_host_thread;
#endif

static HANDLE create_sleep_timer(void)
{
	HANDLE timer = CreateWaitableTimerExW(
		NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
		TIMER_MODIFY_STATE | SYNCHRONIZE);
	if (!timer)
		timer = CreateWaitableTimerW(NULL, FALSE, NULL);
	return timer;
}

static unsigned __stdcall win_trampoline(void *p)
{
    struct host_thread *t = (struct host_thread *)p;
	if (host_thread_demote_enabled()) {
		(void)SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
		(void)SetThreadPriorityBoost(GetCurrentThread(), TRUE);
	}
	current_host_thread = t;
    t->entry(t->arg);
	current_host_thread = NULL;
    return 0;
}

host_thread_t *host_thread_create_with_error(
	void (*entry)(void *), void *arg, host_thread_error_t *error)
{
    if (error) {
        error->error_code = 0;
        error->native_error_code = 0;
    }
    struct host_thread *t = (struct host_thread *)calloc(1, sizeof(*t));
    if (!t) {
        if (error) error->error_code = ENOMEM;
        return NULL;
    }
    t->entry = entry; t->arg = arg;
	t->sleep_timer = create_sleep_timer();
    errno = 0;
    SetLastError(ERROR_SUCCESS);
    t->h = (HANDLE)_beginthreadex(NULL, 0, win_trampoline, t, 0, NULL);
    if (!t->h) {
        if (error) {
            error->error_code = errno;
            error->native_error_code = (uint32_t)GetLastError();
        }
		if (t->sleep_timer) CloseHandle(t->sleep_timer);
        free(t);
        return NULL;
    }
    return t;
}

host_thread_t *host_thread_create(void (*entry)(void *), void *arg)
{
    return host_thread_create_with_error(entry, arg, NULL);
}

void host_thread_join(host_thread_t *t)
{
    if (!t) return;
    WaitForSingleObject(t->h, INFINITE);
    CloseHandle(t->h);
	if (t->sleep_timer) CloseHandle(t->sleep_timer);
	if (t->cond_wake_event) CloseHandle(t->cond_wake_event);
    free(t);
}

uint64_t host_thread_cpu_ms(host_thread_t *t)
{
	if (!t || !t->h)
		return 0;
	FILETIME creation, exit_time, kernel, user;
	if (!GetThreadTimes(t->h, &creation, &exit_time, &kernel, &user))
		return 0;
	ULARGE_INTEGER k, u;
	k.LowPart = kernel.dwLowDateTime;
	k.HighPart = kernel.dwHighDateTime;
	u.LowPart = user.dwLowDateTime;
	u.HighPart = user.dwHighDateTime;
	/* FILETIME counts 100 ns units. */
	return (k.QuadPart + u.QuadPart) / UINT64_C(10000);
}

void host_mutex_init(host_mutex_t *mx)
{
    CRITICAL_SECTION *cs = (CRITICAL_SECTION *)malloc(sizeof(*cs));
    InitializeCriticalSection(cs);
    mx->cs = cs;
}
void host_mutex_destroy(host_mutex_t *mx)
{
    if (mx->cs) { DeleteCriticalSection((CRITICAL_SECTION *)mx->cs); free(mx->cs); mx->cs = NULL; }
}
void host_mutex_lock(host_mutex_t *mx)   { EnterCriticalSection((CRITICAL_SECTION *)mx->cs); }
void host_mutex_unlock(host_mutex_t *mx) { LeaveCriticalSection((CRITICAL_SECTION *)mx->cs); }
int host_mutex_trylock(host_mutex_t *mx) { return TryEnterCriticalSection((CRITICAL_SECTION *)mx->cs) != 0; }

typedef struct win_hires_waiter {
	HANDLE wake_event;
	LONG volatile woken;
	struct win_hires_waiter *next;
} win_hires_waiter_t;

typedef struct {
	CONDITION_VARIABLE cv;
	SRWLOCK hires_lock;
	win_hires_waiter_t *hires_head;
	LONG volatile hires_waiters;
} win_host_cond_t;

static inline LONG win_cond_load_hires_waiters(win_host_cond_t *c)
{
#if defined(_MSC_VER)
	return ReadAcquire(&c->hires_waiters);
#else
	return __atomic_load_n(&c->hires_waiters, __ATOMIC_ACQUIRE);
#endif
}

static inline LONG win_cond_inc_hires_waiters(win_host_cond_t *c)
{
#if defined(_MSC_VER)
	return InterlockedIncrement(&c->hires_waiters);
#else
	return __atomic_add_fetch(&c->hires_waiters, 1, __ATOMIC_ACQ_REL);
#endif
}

static inline LONG win_cond_dec_hires_waiters(win_host_cond_t *c)
{
#if defined(_MSC_VER)
	return InterlockedDecrement(&c->hires_waiters);
#else
	return __atomic_sub_fetch(&c->hires_waiters, 1, __ATOMIC_ACQ_REL);
#endif
}

static inline LONG win_waiter_load_woken(win_hires_waiter_t *w)
{
#if defined(_MSC_VER)
	return ReadAcquire(&w->woken);
#else
	return __atomic_load_n(&w->woken, __ATOMIC_ACQUIRE);
#endif
}

static inline void win_waiter_set_woken(win_hires_waiter_t *w)
{
#if defined(_MSC_VER)
	(void)InterlockedExchange(&w->woken, 1);
#else
	__atomic_store_n(&w->woken, 1, __ATOMIC_RELEASE);
#endif
}

static void win_cond_wake_hires(win_host_cond_t *c, int wake_all)
{
	if (win_cond_load_hires_waiters(c) <= 0)
		return;
	AcquireSRWLockExclusive(&c->hires_lock);
	for (win_hires_waiter_t *w = c->hires_head; w; w = w->next) {
		if (!wake_all && win_waiter_load_woken(w) != 0)
			continue;
		win_waiter_set_woken(w);
		(void)SetEvent(w->wake_event);
		if (!wake_all)
			break;
	}
	ReleaseSRWLockExclusive(&c->hires_lock);
}

void host_cond_init(host_cond_t *cv)
{
	win_host_cond_t *c = (win_host_cond_t *)calloc(1, sizeof(*c));
	InitializeConditionVariable(&c->cv);
	InitializeSRWLock(&c->hires_lock);
	cv->cv = c;
}
void host_cond_destroy(host_cond_t *cv)
{
	if (cv->cv) {
		free(cv->cv);
		cv->cv = NULL;
	}
}
void host_cond_wait(host_cond_t *cv, host_mutex_t *mx)
{
	win_host_cond_t *c = (win_host_cond_t *)cv->cv;
	(void)SleepConditionVariableCS(&c->cv, (CRITICAL_SECTION *)mx->cs, INFINITE);
}

int host_cond_timedwait(host_cond_t *cv, host_mutex_t *mx, unsigned ms)
{
	return host_cond_timedwait_observed(cv, mx, ms, NULL);
}

int host_cond_timedwait_observed(host_cond_t *cv, host_mutex_t *mx,
                                 unsigned ms, uint32_t *status)
{
	win_host_cond_t *c = (win_host_cond_t *)cv->cv;
	DWORD wait_ms = (DWORD)ms;
	if (wait_ms == INFINITE)
		wait_ms = INFINITE - 1u;
	BOOL ok = SleepConditionVariableCS(&c->cv, (CRITICAL_SECTION *)mx->cs, wait_ms);
	if (status) *status = ok ? 0 : (uint32_t)GetLastError();
	return ok ? 0 : 1; /* Preserve timeout/error handling for existing callers. */
}

int host_cond_timedwait_us(host_cond_t *cv, host_mutex_t *mx, uint64_t wait_us)
{
	if (wait_us == 0u)
		return 1;
	if (wait_us > UINT64_C(60000000))
		wait_us = UINT64_C(60000000);
	win_host_cond_t *c = (win_host_cond_t *)cv->cv;
	int temporary_timer = current_host_thread == NULL;
	HANDLE timer = temporary_timer
		? create_sleep_timer() : current_host_thread->sleep_timer;
	int temporary_event = current_host_thread == NULL;
	HANDLE wake_event = NULL;
	if (temporary_event) {
		wake_event = CreateEventW(NULL, TRUE, FALSE, NULL);
	} else {
		if (!current_host_thread->cond_wake_event)
			current_host_thread->cond_wake_event =
				CreateEventW(NULL, TRUE, FALSE, NULL);
		wake_event = current_host_thread->cond_wake_event;
	}
	if (!wake_event || !timer) {
		if (temporary_event && wake_event)
			CloseHandle(wake_event);
		if (temporary_timer && timer)
			CloseHandle(timer);
		unsigned wait_ms = (unsigned)((wait_us + UINT64_C(999)) / UINT64_C(1000));
		return host_cond_timedwait(cv, mx, wait_ms ? wait_ms : 1u);
	}
	(void)ResetEvent(wake_event);
	win_hires_waiter_t waiter;
	waiter.wake_event = wake_event;
	waiter.woken = 0;
	AcquireSRWLockExclusive(&c->hires_lock);
	waiter.next = c->hires_head;
	c->hires_head = &waiter;
	(void)win_cond_inc_hires_waiters(c);
	ReleaseSRWLockExclusive(&c->hires_lock);
	LeaveCriticalSection((CRITICAL_SECTION *)mx->cs);

	uint64_t deadline_ns = host_now_ns() + wait_us * UINT64_C(1000);
	uint64_t remaining_ns = wait_us * UINT64_C(1000);
	/* Put wake_event first so a delivered signal beats a simultaneous timer expiry. */
	HANDLE handles[2] = { wake_event, timer };
	int timed_out = 0;
	int completed = 0;
	for (unsigned attempt = 0; attempt < 3u; ++attempt) {
		LARGE_INTEGER due_time;
		due_time.QuadPart = -(LONGLONG)((remaining_ns + 99u) / 100u);
		if (due_time.QuadPart >= 0)
			due_time.QuadPart = -1;
		DWORD bound_ms = (DWORD)((remaining_ns + UINT64_C(999999)) /
			UINT64_C(1000000)) + 4u;
		if (!SetWaitableTimer(timer, &due_time, 0, NULL, NULL, FALSE))
			break;
		DWORD waited = WaitForMultipleObjects(2, handles, FALSE, bound_ms);
		if (waited != WAIT_OBJECT_0 + 1)
			(void)CancelWaitableTimer(timer);
		if (waited == WAIT_OBJECT_0) {
			timed_out = 0;
			completed = 1;
			break;
		}
		uint64_t now_ns = host_now_ns();
		if (now_ns >= deadline_ns) {
			timed_out = 1;
			completed = 1;
			break;
		}
		if (waited != WAIT_OBJECT_0 + 1 && waited != WAIT_TIMEOUT)
			break;
		remaining_ns = deadline_ns - now_ns;
		if (remaining_ns < UINT64_C(200000)) {
			unsigned tail_iters = 0u;
			while (host_now_ns() < deadline_ns) {
				if (win_waiter_load_woken(&waiter) != 0) {
					timed_out = 0;
					completed = 1;
					goto done_wait;
				}
				for (unsigned i = 0; i < 8u; ++i)
					host_cpu_pause();
				if ((++tail_iters & 7u) == 0u)
					Sleep(0);
			}
			timed_out = 1;
			completed = 1;
			break;
		}
	}
	if (!completed) {
		/* Interruptible fallback on waitable-timer or wait failure:
		 * WaitForSingleObject on wake_event preserves any pending wakeup
		 * while sleeping for the remaining duration instead of spinning. */
		uint64_t now_ns = host_now_ns();
		if (now_ns >= deadline_ns) {
			timed_out = (WaitForSingleObject(wake_event, 0) == WAIT_OBJECT_0) ? 0 : 1;
		} else {
			uint64_t rem = deadline_ns - now_ns;
			DWORD fallback_ms = (DWORD)((rem + UINT64_C(999999)) / UINT64_C(1000000));
			if (!fallback_ms)
				fallback_ms = 1u;
			DWORD fallback_wait = WaitForSingleObject(wake_event, fallback_ms);
			timed_out = (fallback_wait == WAIT_OBJECT_0) ? 0 : 1;
		}
	}
done_wait:
	AcquireSRWLockExclusive(&c->hires_lock);
	if (win_waiter_load_woken(&waiter) != 0)
		timed_out = 0;
	for (win_hires_waiter_t **link = &c->hires_head; *link; link = &(*link)->next) {
		if (*link == &waiter) {
			*link = waiter.next;
			break;
		}
	}
	(void)win_cond_dec_hires_waiters(c);
	ReleaseSRWLockExclusive(&c->hires_lock);
	if (temporary_event)
		CloseHandle(wake_event);
	if (temporary_timer)
		CloseHandle(timer);
	EnterCriticalSection((CRITICAL_SECTION *)mx->cs);
	return timed_out;
}

void host_cond_signal(host_cond_t *cv)
{
	win_host_cond_t *c = (win_host_cond_t *)cv->cv;
	WakeConditionVariable(&c->cv);
	win_cond_wake_hires(c, 0);
}
void host_cond_broadcast(host_cond_t *cv)
{
	win_host_cond_t *c = (win_host_cond_t *)cv->cv;
	WakeAllConditionVariable(&c->cv);
	win_cond_wake_hires(c, 1);
}

/* Millisecond deadlines must use the same precise monotonic clock as sleeps.
 * GetTickCount64 advances in ~15.6 ms steps: a 1 ms poll timeout would wait
 * until the next tick, multiplying latency across a nodebus scan. */
uint64_t host_now_ms(void) { return host_now_ns() / UINT64_C(1000000); }
uint64_t host_now_ns(void)
{
	static LONG64 cached_frequency;
	LARGE_INTEGER counter;
	if (!QueryPerformanceCounter(&counter))
		return (uint64_t)GetTickCount64() * UINT64_C(1000000);
#if defined(__GNUC__) || defined(__clang__)
	LONG64 hz_signed = __atomic_load_n(&cached_frequency, __ATOMIC_RELAXED);
#else
	LONG64 hz_signed = ReadNoFence64(&cached_frequency);
#endif
	if (hz_signed <= 0) {
		LARGE_INTEGER frequency;
		if (!QueryPerformanceFrequency(&frequency) ||
		    frequency.QuadPart <= 0)
			return (uint64_t)GetTickCount64() * UINT64_C(1000000);
		hz_signed = frequency.QuadPart;
#if defined(__GNUC__) || defined(__clang__)
		__atomic_store_n(&cached_frequency, hz_signed, __ATOMIC_RELAXED);
#else
		WriteNoFence64(&cached_frequency, hz_signed);
#endif
	}
	uint64_t hz = (uint64_t)hz_signed;
	uint64_t ticks = (uint64_t)counter.QuadPart;
	return (ticks / hz) * UINT64_C(1000000000) +
	       ((ticks % hz) * UINT64_C(1000000000)) / hz;
}
/* All runtime-owned threads share the same host priority (BELOW_NORMAL by
 * default). Sleep(0) can therefore yield across processors among Kiki workers
 * and yields immediately to higher-priority host threads without adding a
 * wall-clock delay to every execution slice. */
void host_thread_yield(void) { Sleep(0); }

static SRWLOCK precision_lock = SRWLOCK_INIT;
static unsigned precision_users;
static volatile long precision_active;

static int time_precision_is_active(void)
{
#if defined(_MSC_VER)
	return _InterlockedCompareExchange(&precision_active, 0, 0) != 0;
#else
	return __atomic_load_n(&precision_active, __ATOMIC_ACQUIRE) != 0;
#endif
}

static void complete_sleep_until(uint64_t deadline_ns)
{
	int fine_timer = time_precision_is_active();
	unsigned tail_iters = 0u;
	for (;;) {
		uint64_t now_ns = host_now_ns();
		if (now_ns >= deadline_ns)
			return;
		uint64_t remaining_ns = deadline_ns - now_ns;
		if (fine_timer && remaining_ns >= UINT64_C(1000000)) {
			DWORD coarse_ms = (DWORD)(remaining_ns / UINT64_C(1000000));
			Sleep(coarse_ms);
			tail_iters = 0u;
		} else if (!fine_timer && remaining_ns >= UINT64_C(16000000)) {
			/* Without effective 1 ms timer resolution, Sleep() quantizes to ~15.6 ms. */
			DWORD coarse_ms = (DWORD)((remaining_ns - UINT64_C(15000000)) / UINT64_C(1000000));
			Sleep(coarse_ms ? coarse_ms : 1u);
			tail_iters = 0u;
		} else {
			/* Sub-millisecond remainder: finish with user-mode pauses and
			 * only occasionally yield via Sleep(0) so dozens of idle threads
			 * do not hammer the Windows kernel scheduler lock with tight
			 * SwitchToThread() syscalls. */
			for (unsigned i = 0; i < 16u; ++i)
				host_cpu_pause();
			if ((++tail_iters & 15u) == 0u)
				Sleep(0);
		}
	}
}

void host_sleep_us(unsigned us)
{
	if (us == 0) {
		host_thread_yield();
		return;
	}
	uint64_t deadline_ns = host_now_ns() +
		(uint64_t)us * UINT64_C(1000);
	int temporary_timer = current_host_thread == NULL;
	HANDLE timer = temporary_timer
		? create_sleep_timer() : current_host_thread->sleep_timer;
	if (timer) {
		uint64_t remaining_ns = (uint64_t)us * UINT64_C(1000);
		for (unsigned attempt = 0; attempt < 3u; ++attempt) {
			LARGE_INTEGER due_time;
			due_time.QuadPart = -(LONGLONG)((remaining_ns + 99u) / 100u);
			if (due_time.QuadPart >= 0)
				due_time.QuadPart = -1;
			/* Never wait unbounded: a high-resolution waitable timer that misses
			 * its fire would otherwise park this thread forever. Round up and add
			 * margin so Windows wait timeout quantization does not expire early. */
			DWORD bound_ms = (DWORD)((remaining_ns + UINT64_C(999999)) /
				UINT64_C(1000000)) + 4u;
			if (!SetWaitableTimer(
			        timer, &due_time, 0, NULL, NULL, FALSE))
				break;
			DWORD waited = WaitForSingleObject(timer, bound_ms);
			if (waited == WAIT_TIMEOUT) {
				CancelWaitableTimer(timer);
				uint64_t now_ns = host_now_ns();
				if (now_ns >= deadline_ns) {
					static LONG timeout_reports;
					if (InterlockedIncrement(&timeout_reports) <= 5)
						kiki_run_log_fprintf(stderr, "runtime.log",
						        "[host-sleep] waitable timer missed fire "
						        "(us=%u)\n", us);
					if (temporary_timer) CloseHandle(timer);
					return;
				}
				remaining_ns = deadline_ns - now_ns;
				if (remaining_ns < UINT64_C(200000))
					break;
				continue;
			}
			if (waited != WAIT_OBJECT_0)
				break;
			uint64_t now_ns = host_now_ns();
			if (now_ns >= deadline_ns) {
				if (temporary_timer) CloseHandle(timer);
				return;
			}
			remaining_ns = deadline_ns - now_ns;
			if (remaining_ns < UINT64_C(200000))
				break;
		}
		if (temporary_timer) CloseHandle(timer);
	}
	complete_sleep_until(deadline_ns);
}

static void trace_time_precision(const char *op, unsigned status)
{
	const char *enabled = kiki_diagnostic_getenv("KIKI_A64_BOOT_TRACE");
	if (enabled && enabled[0] == '1' && !enabled[1])
		fprintf(stderr, "[timer] %s ms=1 result=%u ns=%llu\n",
			op, status, (unsigned long long)host_now_ns());
}

/* Precision is process-wide on Windows. An embedding host may already
 * own the timer policy, and multiple runtime lifetimes can overlap.
 * Only claim an automatic policy when explicitly requested. */

#if defined(PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION) && _WIN32_WINNT >= 0x0602
static int precision_owns_policy;

static void precision_policy(int begin)
{
	const ULONG flag = PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
	PROCESS_POWER_THROTTLING_STATE policy = {0};
	policy.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
	if (begin) {
		const char *mode = getenv("KIKI_WINDOWS_TIMER_POLICY");
		if (!mode || strcmp(mode, "honor") != 0)
			return;
	} else if (!precision_owns_policy) {
		return;
	}

	HANDLE process = GetCurrentProcess();
	if (!GetProcessInformation(process, ProcessPowerThrottling,
	                           &policy, sizeof(policy))) {
		trace_time_precision("query-error", (unsigned)GetLastError());
		return;
	}
	if (begin) {
		if (policy.ControlMask & flag)
			return;
		policy.ControlMask |= flag;
	} else {
		/* Re-read on release to preserve unrelated changes to the
		 * host policy. A new explicit ignore policy belongs to the host. */
		if (!(policy.ControlMask & flag) || (policy.StateMask & flag)) {
			precision_owns_policy = 0;
			return;
		}
		policy.ControlMask &= ~flag;
	}
	policy.StateMask &= ~flag;
	if (!SetProcessInformation(process, ProcessPowerThrottling,
	                           &policy, sizeof(policy))) {
		trace_time_precision(begin ? "honor-error" : "restore-error",
		                     (unsigned)GetLastError());
		return;
	}
	precision_owns_policy = begin;
}
#else
static void precision_policy(int begin) { (void)begin; }
#endif

void host_time_precision_begin(void)
{
	AcquireSRWLockExclusive(&precision_lock);
	if (precision_users++ == 0) {
		MMRESULT result = timeBeginPeriod(1);
		trace_time_precision("begin", (unsigned)result);
		long active = result == TIMERR_NOERROR ? 1L : 0L;
#if defined(_MSC_VER)
		_InterlockedExchange(&precision_active, active);
#else
		__atomic_store_n(&precision_active, active, __ATOMIC_RELEASE);
#endif
		if (active)
			precision_policy(1);
	}
	ReleaseSRWLockExclusive(&precision_lock);
}

void host_time_precision_end(void)
{
	AcquireSRWLockExclusive(&precision_lock);
	if (precision_users && --precision_users == 0) {
#if defined(_MSC_VER)
		long was_active = _InterlockedExchange(&precision_active, 0L);
#else
		long was_active = __atomic_exchange_n(&precision_active, 0L, __ATOMIC_ACQ_REL);
#endif
		if (was_active)
			trace_time_precision("end", (unsigned)timeEndPeriod(1));
		precision_policy(0);
	}
	ReleaseSRWLockExclusive(&precision_lock);
}

#else
/* ---------------- POSIX ---------------- */
#include <pthread.h>
#include <sched.h>
#include <time.h>
#include <errno.h>
#if defined(__linux__)
#include <sys/resource.h>
#endif

struct host_thread { pthread_t th; void (*entry)(void *); void *arg; };

#if defined(__linux__)
/* Cache a single process-wide target nice derived from the initial creator
 * thread so nested guest clone() threads inherit +4 instead of compounding
 * to +8/+12/+19 on each spawn generation. */
static int linux_cached_target_nice(void)
{
	static int cached_target = -100;
	int target = __atomic_load_n(&cached_target, __ATOMIC_ACQUIRE);
	if (target != -100)
		return target;
	errno = 0;
	int base_nice = getpriority(PRIO_PROCESS, 0);
	if (base_nice == -1 && errno != 0)
		return 19;
	target = base_nice + 4;
	if (target > 19)
		target = 19;
	int expected = -100;
	if (__atomic_compare_exchange_n(
	        &cached_target, &expected, target, 0,
	        __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
		return target;
	return expected;
}
#endif

static void *posix_trampoline(void *p)
{
	struct host_thread *t = (struct host_thread *)p;
#if defined(__linux__)
	/* On Linux/NPTL, setpriority(PRIO_PROCESS, 0, ...) adjusts only the
	 * calling thread's kernel TID nice value (leaving the host's threads at 0). */
	if (host_thread_demote_enabled()) {
		int target_nice = linux_cached_target_nice();
		errno = 0;
		int cur_nice = getpriority(PRIO_PROCESS, 0);
		if ((cur_nice != -1 || errno == 0) && cur_nice < target_nice)
			(void)setpriority(PRIO_PROCESS, 0, target_nice);
	}
#endif
	t->entry(t->arg);
	return NULL;
}

host_thread_t *host_thread_create_with_error(
	void (*entry)(void *), void *arg, host_thread_error_t *error)
{
	if (error) {
		error->error_code = 0;
		error->native_error_code = 0;
	}
#if defined(__linux__)
	/* Prime the target nice on the creator thread before the first demoted
	 * worker spawns so child-spawned threads never see a demoted base. */
	if (host_thread_demote_enabled())
		(void)linux_cached_target_nice();
#endif
	struct host_thread *t = (struct host_thread *)calloc(1, sizeof(*t));
    if (!t) {
        if (error) error->error_code = ENOMEM;
        return NULL;
    }
    t->entry = entry; t->arg = arg;
    int result = pthread_create(&t->th, NULL, posix_trampoline, t);
    if (result != 0) {
        if (error) {
            error->error_code = result;
            error->native_error_code = (uint32_t)result;
        }
        free(t);
        return NULL;
    }
    return t;
}

host_thread_t *host_thread_create(void (*entry)(void *), void *arg)
{
    return host_thread_create_with_error(entry, arg, NULL);
}

void host_thread_join(host_thread_t *t)
{
    if (!t) return;
    pthread_join(t->th, NULL);
    free(t);
}

uint64_t host_thread_cpu_ms(host_thread_t *t)
{
    if (!t)
        return 0;
#if defined(__linux__)
    clockid_t clock_id;
    struct timespec ts;
    if (pthread_getcpuclockid(t->th, &clock_id) != 0 ||
        clock_gettime(clock_id, &ts) != 0)
        return 0;
    return (uint64_t)ts.tv_sec * UINT64_C(1000) +
           (uint64_t)ts.tv_nsec / UINT64_C(1000000);
#else
    /* No portable per-thread CPU clock (macOS lacks pthread_getcpuclockid);
     * report "unavailable" rather than a wrong number. */
    return 0;
#endif
}

void host_mutex_init(host_mutex_t *mx)
{
    pthread_mutex_t *m = (pthread_mutex_t *)malloc(sizeof(*m));
    pthread_mutex_init(m, NULL);
    mx->m = m;
}
void host_mutex_destroy(host_mutex_t *mx)
{
    if (mx->m) { pthread_mutex_destroy((pthread_mutex_t *)mx->m); free(mx->m); mx->m = NULL; }
}
void host_mutex_lock(host_mutex_t *mx)   { pthread_mutex_lock((pthread_mutex_t *)mx->m); }
void host_mutex_unlock(host_mutex_t *mx) { pthread_mutex_unlock((pthread_mutex_t *)mx->m); }
int host_mutex_trylock(host_mutex_t *mx) { return pthread_mutex_trylock((pthread_mutex_t *)mx->m) == 0; }

void host_cond_init(host_cond_t *cv)
{
    pthread_cond_t *c = (pthread_cond_t *)malloc(sizeof(*c));
#if !defined(__APPLE__)
    pthread_condattr_t attr;
    pthread_condattr_init(&attr);
    pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
    pthread_cond_init(c, &attr);
    pthread_condattr_destroy(&attr);
#else
    pthread_cond_init(c, NULL);
#endif
    cv->c = c;
}
void host_cond_destroy(host_cond_t *cv) { if (cv->c) { pthread_cond_destroy((pthread_cond_t *)cv->c); free(cv->c); cv->c = NULL; } }

void host_cond_wait(host_cond_t *cv, host_mutex_t *mx)
{
    (void)pthread_cond_wait((pthread_cond_t *)cv->c, (pthread_mutex_t *)mx->m);
}

int host_cond_timedwait(host_cond_t *cv, host_mutex_t *mx, unsigned ms)
{
    return host_cond_timedwait_observed(cv, mx, ms, NULL);
}

int host_cond_timedwait_observed(host_cond_t *cv, host_mutex_t *mx,
                                 unsigned ms, uint32_t *status)
{
#if defined(__APPLE__)
    struct timespec rel = { ms / 1000u, (long)(ms % 1000u) * 1000000L };
    int r = pthread_cond_timedwait_relative_np(
        (pthread_cond_t *)cv->c, (pthread_mutex_t *)mx->m, &rel);
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    ts.tv_sec  += ms / 1000;
    ts.tv_nsec += (long)(ms % 1000) * 1000000L;
    if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
    int r = pthread_cond_timedwait((pthread_cond_t *)cv->c, (pthread_mutex_t *)mx->m, &ts);
#endif
    if (status) *status = (uint32_t)r;
    return r == ETIMEDOUT ? 1 : 0;
}
int host_cond_timedwait_us(host_cond_t *cv, host_mutex_t *mx, uint64_t wait_us)
{
    if (wait_us == 0u)
        return 1;
    if (wait_us > UINT64_C(60000000))
        wait_us = UINT64_C(60000000);
#if defined(__APPLE__)
    struct timespec rel = {
        (time_t)(wait_us / UINT64_C(1000000)),
        (long)((wait_us % UINT64_C(1000000)) * UINT64_C(1000))
    };
    int r = pthread_cond_timedwait_relative_np(
        (pthread_cond_t *)cv->c, (pthread_mutex_t *)mx->m, &rel);
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    ts.tv_sec  += (time_t)(wait_us / UINT64_C(1000000));
    ts.tv_nsec += (long)((wait_us % UINT64_C(1000000)) * UINT64_C(1000));
    if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
    int r = pthread_cond_timedwait((pthread_cond_t *)cv->c, (pthread_mutex_t *)mx->m, &ts);
#endif
    return r == ETIMEDOUT ? 1 : 0;
}
void host_cond_signal(host_cond_t *cv)    { pthread_cond_signal((pthread_cond_t *)cv->c); }
void host_cond_broadcast(host_cond_t *cv) { pthread_cond_broadcast((pthread_cond_t *)cv->c); }

uint64_t host_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ull + (uint64_t)ts.tv_nsec / 1000000ull;
}
uint64_t host_now_ns(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * UINT64_C(1000000000) +
	       (uint64_t)ts.tv_nsec;
}
void host_thread_yield(void) { sched_yield(); }
void host_sleep_us(unsigned us)
{
    struct timespec ts = { us / 1000000u, (long)(us % 1000000u) * 1000L };
    nanosleep(&ts, NULL);
}

void host_time_precision_begin(void) {}
void host_time_precision_end(void) {}

#endif
