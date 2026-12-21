#ifndef KIKI_EMU_HOST_THREAD_H
#define KIKI_EMU_HOST_THREAD_H

#include <stdint.h>

/*
 * Host threading primitives — the OS-portable layer the guest threading model
 * is built on (Stage 5). POSIX uses pthreads; Windows uses CRITICAL_SECTION +
 * CONDITION_VARIABLE + _beginthreadex. The guest path never calls either
 * directly, preserving Linux/Windows parity.
 */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct host_thread host_thread_t;   /* opaque handle */

typedef struct {
	int32_t error_code;
	uint32_t native_error_code;
} host_thread_error_t;

typedef struct {
#if defined(_WIN32)
    void *cs;   /* CRITICAL_SECTION* */
#else
    void *m;    /* pthread_mutex_t*  */
#endif
} host_mutex_t;

typedef struct {
#if defined(_WIN32)
    void *cv;   /* CONDITION_VARIABLE* */
#else
    void *c;    /* pthread_cond_t*    */
#endif
} host_cond_t;

/* Threads. The entry returns void; join waits for completion. */
host_thread_t *host_thread_create(void (*entry)(void *), void *arg);
host_thread_t *host_thread_create_with_error(
	void (*entry)(void *), void *arg, host_thread_error_t *error);
void           host_thread_join(host_thread_t *t);
/* CPU milliseconds (user+kernel) the thread has consumed so far, or 0 when
   the platform cannot report it. Diagnostic-only. */
uint64_t       host_thread_cpu_ms(host_thread_t *t);

/* Mutex. */
void host_mutex_init(host_mutex_t *mx);
void host_mutex_destroy(host_mutex_t *mx);
void host_mutex_lock(host_mutex_t *mx);
void host_mutex_unlock(host_mutex_t *mx);
/* Returns 1 only when acquired; never waits. */
int host_mutex_trylock(host_mutex_t *mx);

/* Condition variable. host_cond_wait waits until signaled; host_cond_timedwait
   waits up to `ms` milliseconds and returns 1 if it timed out, 0 if signaled.
   The mutex must be held. */
void host_cond_init(host_cond_t *cv);
void host_cond_destroy(host_cond_t *cv);
void host_cond_wait(host_cond_t *cv, host_mutex_t *mx);
int  host_cond_timedwait(host_cond_t *cv, host_mutex_t *mx, unsigned ms);
/* High-resolution timed wait in microseconds. On Windows uses a per-thread
 * high-resolution waitable timer paired with a wake event so waits are immune
 * to 15.625 ms SleepConditionVariableCS() quantization while remaining
 * immediately interruptible by host_cond_signal/broadcast. Returns 1 on
 * timeout, 0 if signaled. */
int  host_cond_timedwait_us(host_cond_t *cv, host_mutex_t *mx, uint64_t wait_us);
/* Same wait, optionally reporting the native result (zero on wake,
   GetLastError on Windows failure, pthread return code on POSIX). */
int host_cond_timedwait_observed(host_cond_t *cv, host_mutex_t *mx,
                                 unsigned ms, uint32_t *status);
void host_cond_signal(host_cond_t *cv);
void host_cond_broadcast(host_cond_t *cv);

/* Monotonic milliseconds (for run deadlines). */
uint64_t host_now_ms(void);
/* Monotonic nanoseconds for ordered transport/diagnostic timestamps. */
uint64_t host_now_ns(void);

/* Hint the OS scheduler to run another runnable thread now. Used by the
   cooperative scheduler when a guest thread sleeps, so it hands the BQL to a
   peer instead of busy-completing a timed wait inside one slice. */
void host_thread_yield(void);

/* Sleep for ~microseconds of real wall-clock time. Used to throttle the guest's
   busy-poll device threads (SPI scan / UART read) so they release the BQL long
   enough for compute-bound threads (the GL renderer) to run. */
void host_sleep_us(unsigned us);

void host_time_precision_begin(void);
void host_time_precision_end(void);

#ifdef __cplusplus
}
#endif

#endif /* KIKI_EMU_HOST_THREAD_H */
