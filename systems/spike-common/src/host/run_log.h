#ifndef KIKI_RUN_LOG_H
#define KIKI_RUN_LOG_H

#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Append bytes to a named file in the run directory. log_name must be one
 * filename, never a path. Returns the number of bytes accepted, or zero when
 * no run directory is configured or the append fails. The run directory is
 * the programmatic directory when one is set, otherwise KIKI_RUN_DIR.
 */
size_t kiki_run_log_write(
	const char *log_name, const void *bytes, size_t length);

/*
 * Replace the KIKI_RUN_DIR environment lookup with an explicit process-wide
 * directory. NULL or empty restores the environment lookup. Returns 0 on
 * success, -1 when the directory does not fit the run-log path capacity.
 */
int kiki_run_log_set_directory(const char *directory_utf8);

/*
 * Mirror one formatted stdio write to a run log while preserving its original
 * stream destination. Runtime logs are additionally copied into a focused
 * subsystem file when their established prefix identifies one.
 */
int kiki_run_log_fprintf(
	FILE *stream, const char *log_name, const char *format, ...);

/*
 * Console half of kiki_run_log_fprintf(). On by default so the command-line
 * tools and daemons keep their stderr output; a host that embeds the runtime
 * turns it off to keep runtime diagnostics out of its own console. The run
 * log files are unaffected.
 */
void kiki_run_log_set_console(int enabled);
int kiki_run_log_console_enabled(void);

/* Append a complete formatted line to a named run log without console output. */
int kiki_run_log_printf(const char *log_name, const char *format, ...);

/* Same, but the timestamp prefix omits the "[shim] " token — the reference's
 * shim_log_write_timestamped_to_file shape (graphics_stats.log lines). */
int kiki_run_log_stats_printf(const char *log_name, const char *format, ...);

/*
 * Append one host-service line using the format emitted by the Linux Kiki
 * daemons:
 *     HH:MM:SS.mmm <label> <message>
 *
 * label is supplied verbatim (for example, "[renderer]" or "INFO").  Unlike
 * kiki_run_log_fprintf(), this does not add the guest-shim elapsed prefix and
 * does not mirror the line to a stdio stream.
 */
int kiki_run_log_host_printf(
	const char *log_name, const char *label, const char *format, ...);

/*
 * Always-on evidence rings. The tails of a few logs (the guest's stderr in
 * game.log, the host decoder's trace in decode_daemon.log, shim_game.log)
 * are kept in memory whether or not a run directory or console is active, so
 * a failure that happens outside a debug run — a watchdog exit in a VPX
 * session — can still be explained afterwards. Appends are a bounded memcpy.
 */
int kiki_run_log_evidence_printf(const char *log_name, const char *format, ...);
/* Raw bytes into a ring only (no file, no console, no prefix). */
void kiki_run_log_evidence_write(
	const char *log_name, const void *bytes, size_t length);
/* Writes every ring to <directory>/<log_name> plus <directory>/reason.txt.
 * Creates the directory (one level). Returns 0 when at least one file was
 * written. */
int kiki_run_log_evidence_dump(const char *directory_utf8, const char *reason);

/* Select a runtime-owned run directory without mutating the host process
 * environment. Only one runtime may own the process-wide log sink at a time;
 * existing environment-based callers remain the fallback when no owner is
 * active. */
int kiki_run_log_acquire_directory(const void *owner, const char *directory);
/* Called by the session worker, or after joining it during shutdown. */
void kiki_run_log_drain(const void *owner);
void kiki_run_log_release_directory(const void *owner);

#ifdef __cplusplus
}
#endif

#endif
