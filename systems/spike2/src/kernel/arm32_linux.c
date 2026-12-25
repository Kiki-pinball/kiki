#include "kernel/arm32_linux_cpu.h"
#include "host/diagnostic_env.h"
#include "kernel/arm32_linux_internal.h"
#include "kernel/arm32_agent_startup.h"

#include "cpu/cpu_legacy_extensions.h"
#include "cpu/cpu_legacy_diagnostics.h"

#include "guest/guest_mem_cpu.h"
#include "graphics/guest/gl_proto.h"
#include "emu/arm32_process_cpu.h"
#include "emu/arm32_address_space.h"
#include "host/host_archive.h"
#include "host/host_fs.h"
#include "host/run_log.h"
#include "host/host_thread.h"
#include "host/utf8_path.h"
#include "kernel/arm32_eabi_cpu.h"
#include "kernel/guest_errno.h"
#include "kernel/guest_file.h"
#include "host/readonly_file_view.h"
#include "kernel/guest_futex_cpu.h"
#include "kernel/guest_vfs.h"
#include "platforms/spike/kernel/spike2_i2c.h"
#include "platforms/spike2/kernel/spike2_spi.h"
#include "platforms/spike2/kernel/spike2_uart.h"
#include "video/kiki_video_protocol.h"
#include "platforms/spike2/guest/headless/spike2_media_protocol.h"

#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stddef.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define fprintf(stream, ...) \
	kiki_run_log_fprintf((stream), "runtime.log", __VA_ARGS__)

#if defined(_WIN32)
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <windows.h>
#else
#include <sys/mman.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#endif

#define ARM32_LINUX_PATH_MAX 4096
#define ARM32_LINUX_FD_MAX 1024
/* Keep the existing logical mapping and live-region limits separate.
 * Fixed regions and mprotect fragmentation are not mapping descriptors. */
#define ARM32_LINUX_MAP_MAX 2048
#define ARM32_LINUX_CPU_REGION_BUDGET 3000u
#define ARM32_LINUX_PROTECTION_COMPACT_INTERVAL 512u
#define ARM32_LINUX_FIXED_MAX 16
#define ARM32_LINUX_THREAD_MAX 64
/* Idle engines still participate in eager process-wide mapping updates. */
#define ARM32_ENGINE_POOL_MAX 1
#define ARM32_PAGE_SIZE ARM32_PROCESS_PAGE_SIZE
#define ARM32_DEFAULT_BLOCK_SLICE 1024u
#define ARM32_SPI_POLL_HANDOFF_US 1000u
#define ARM32_CHECKPOINT_PARK_TIMEOUT_MS 10000u
#define ARM32_DEFAULT_UMASK 0022u
#define ARM32_O_NONBLOCK 04000u
#define ARM32_O_DIRECTORY 040000u
#define ARM32_O_CLOEXEC 02000000u
#define ARM32_AT_FDCWD (-100)
#define ARM32_LARGE_FILE_MAP_THRESHOLD (64u * 1024u * 1024u)
#define ARM32_TASK_COMM_LEN 16u
#define ARM32_STATFS_SIZE 64u
#define ARM32_STATFS_EXT2_MAGIC 0x0000ef53u
#define ARM32_STATFS_TMPFS_MAGIC 0x01021994u
#define ARM32_STATFS_NAME_MAX 255u
#define ARM32_LINUX_BALL_DEVICE_SLOT_CAPACITY 16u
#define ARM32_LINUX_MAX_TRACKED_WRITE_WIDTH 16u

#define ARM32_CLOCK_REALTIME 0u
#define ARM32_CLOCK_MONOTONIC 1u

/* 32-bit struct timex layout (adjtimex): 20 int/long fields and one embedded
 * timeval, padded to 128 bytes. External kernel ABI constants, not game
 * addresses. */
#define ARM32_TIMEX_SIZE 128u
#define ARM32_TIMEX_WORD_MAXERROR 3u
#define ARM32_TIMEX_WORD_ESTERROR 4u
#define ARM32_TIMEX_WORD_STATUS 5u
#define ARM32_TIMEX_WORD_PRECISION 7u
#define ARM32_TIMEX_WORD_TIME_SEC 9u
#define ARM32_TIMEX_WORD_TIME_USEC 10u
#define ARM32_TIMEX_WORD_TICK 11u
#define ARM32_STA_UNSYNC 0x40u
#define ARM32_TIME_ERROR 5
#define ARM32_NTP_PHASE_LIMIT_US 16000000u
#define ARM32_SIGEV_THREAD 2u
#define ARM32_SIGEV_THREAD_ID 4u
#define ARM32_SIGTIMER 32u
#define ARM32_RT_SIGSET_SIZE 8u
#define ARM32_TIMER_ID 1u
#define ARM32_RETURN_TRAMPOLINE_POP_REGS UINT32_C(0xe8bd500e)
#define ARM32_RETURN_TRAMPOLINE_SKIP_PAD UINT32_C(0xe28dd008)
#define ARM32_RETURN_TRAMPOLINE_POP_PC UINT32_C(0xe8bd8000)
#define ARM32_CPSR_T UINT32_C(0x20)
#define ARM32_CPSR_IT UINT32_C(0x0600fc00)
#define ARM32_CPSR_APPLICATION UINT32_C(0xf80f0000)

/* The signal-return trampoline additionally restores r0, so that a handler
 * entered on the way out of a completed syscall does not destroy that
 * syscall's return value. Its frame is one word shorter in padding to keep
 * both frames eight words: {r0,r1,r2,r3,r12,lr}, CPSR, resume address.
 * A neutral hook at the final POP restores CPSR without consuming a guest
 * register. The timer frame uses its second padding word for the same CPSR. */
#define ARM32_SIGNAL_TRAMPOLINE_OFFSET UINT32_C(16)
#define ARM32_SIGNAL_TRAMPOLINE_POP_REGS UINT32_C(0xe8bd500f)
#define ARM32_SIGNAL_TRAMPOLINE_SKIP_PAD UINT32_C(0xe28dd004)

#define ARM32_PR_SET_NAME 15u
#define ARM32_PR_GET_NAME 16u

#define ARM32_EFD_SEMAPHORE 00000001u
#define ARM32_EFD_NONBLOCK ARM32_O_NONBLOCK
#define ARM32_EFD_CLOEXEC ARM32_O_CLOEXEC

#define ARM32_AF_UNIX 1u
#define ARM32_AF_INET 2u
#define ARM32_AF_INET6 10u
#define ARM32_AF_NETLINK 16u
#define ARM32_SOCK_STREAM 1u
#define ARM32_SOCK_DGRAM 2u
#define ARM32_SOCK_RAW 3u
#define ARM32_SOCK_TYPE_MASK 0x0fu
#define ARM32_SOCK_NONBLOCK ARM32_O_NONBLOCK
#define ARM32_SOCK_CLOEXEC ARM32_O_CLOEXEC
#define ARM32_SOCKET_BUFFER_CAPACITY 4096u
#define ARM32_SOCKET_BACKLOG_CAPACITY 8u
#define ARM32_SOCKET_OPTION_BUFFER_DEFAULT 212992u
#define ARM32_SOCKET_OPTION_BUFFER_MAX 425984u
#define ARM32_SOCKET_OPTION_SNDBUF_MIN 4608u
#define ARM32_SOCKET_OPTION_RCVBUF_MIN 2304u
#define ARM32_HTTP_REQUEST_CAPACITY (1024u * 1024u)
#define ARM32_HTTP_RESPONSE_CAPACITY (8u * 1024u * 1024u)

#define ARM32_SOL_SOCKET 1u
#define ARM32_SO_TYPE 3u
#define ARM32_SO_ERROR 4u
#define ARM32_SO_SNDBUF 7u
#define ARM32_SO_RCVBUF 8u

#define ARM32_NETLINK_ROUTE 0u
#define ARM32_SOL_NETLINK 270u
#define ARM32_NETLINK_ADD_MEMBERSHIP 1u
#define ARM32_MSG_PEEK 0x02u
#define ARM32_MSG_TRUNC 0x20u
#define ARM32_MSG_DONTWAIT 0x40u
#define ARM32_MSG_NOSIGNAL 0x4000u
#define ARM32_NLMSG_DONE 3u
#define ARM32_NLM_F_MULTI 2u
#define ARM32_RTM_NEWLINK 16u
#define ARM32_RTM_GETLINK 18u
#define ARM32_RTM_NEWADDR 20u
#define ARM32_RTM_GETADDR 22u
#define ARM32_RTM_NEWROUTE 24u
#define ARM32_RTM_GETROUTE 26u
#define ARM32_IFLA_ADDRESS 1u
#define ARM32_IFLA_BROADCAST 2u
#define ARM32_IFLA_IFNAME 3u
#define ARM32_IFLA_MTU 4u
#define ARM32_IFLA_OPERSTATE 16u
#define ARM32_IFA_ADDRESS 1u
#define ARM32_IFA_LOCAL 2u
#define ARM32_IFA_LABEL 3u
#define ARM32_IFA_BROADCAST 4u
#define ARM32_RTA_DST 1u
#define ARM32_RTA_OIF 4u
#define ARM32_RTA_GATEWAY 5u
#define ARM32_RTA_PREFSRC 7u
#define ARM32_SIOCGIFNAME 0x8910u
#define ARM32_SIOCGIFHWADDR 0x8927u
#define ARM32_SIOCGIFINDEX 0x8933u
#define ARM32_ARPHRD_ETHER 1u
#define ARM32_IFF_UP 0x1u
#define ARM32_IFF_BROADCAST 0x2u
#define ARM32_IFF_RUNNING 0x40u
#define ARM32_IFF_MULTICAST 0x1000u
#define ARM32_RT_TABLE_MAIN 254u
#define ARM32_RTPROT_KERNEL 2u
#define ARM32_RTPROT_BOOT 3u
#define ARM32_RT_SCOPE_UNIVERSE 0u
#define ARM32_RT_SCOPE_LINK 253u
#define ARM32_RTN_UNICAST 1u
#define ARM32_NETLINK_RESPONSE_CAPACITY 512u
#define ARM32_SYNTHETIC_INTERFACE_INDEX 2u

#define ARM32_POLLIN   0x0001u
#define ARM32_POLLOUT  0x0004u
#define ARM32_POLLHUP  0x0010u
#define ARM32_POLLNVAL 0x0020u

#define ARM32_TCGETS       0x5401u
#define ARM32_TCSETS       0x5402u
#define ARM32_TCSETSW      0x5403u
#define ARM32_TCSETSF      0x5404u
#define ARM32_TCSBRK       0x5409u
#define ARM32_TCXONC       0x540au
#define ARM32_TCFLSH       0x540bu
#define ARM32_TIOCOUTQ     0x5411u
#define ARM32_TIOCMGET     0x5415u
#define ARM32_TIOCMBIS     0x5416u
#define ARM32_TIOCMBIC     0x5417u
#define ARM32_TIOCMSET     0x5418u
#define ARM32_FIONREAD     0x541bu
#define ARM32_TIOCGSERIAL  0x541eu
#define ARM32_TIOCSSERIAL  0x541fu

#define ARM32_TERMIOS_SIZE 36u
#define ARM32_TERMIOS_VTIME_OFFSET 22u
#define ARM32_TERMIOS_VMIN_OFFSET 23u
#define ARM32_SERIAL_STRUCT_SIZE 60u

#define ARM32_CLONE_VM             0x00000100u
#define ARM32_CLONE_SIGHAND        0x00000800u
#define ARM32_CLONE_THREAD         0x00010000u
#define ARM32_CLONE_SETTLS         0x00080000u
#define ARM32_CLONE_PARENT_SETTID  0x00100000u
#define ARM32_CLONE_CHILD_CLEARTID 0x00200000u
#define ARM32_CLONE_CHILD_SETTID   0x01000000u

#define ARM32_MREMAP_MAYMOVE 0x1u
#define ARM32_MREMAP_FIXED   0x2u

#define ARM32_FUTEX_WAIT 0u
#define ARM32_FUTEX_WAKE 1u
#define ARM32_FUTEX_CMP_REQUEUE 4u
#define ARM32_FUTEX_WAKE_OP 5u
#define ARM32_FUTEX_WAIT_BITSET 9u
#define ARM32_FUTEX_WAKE_BITSET 10u
#define ARM32_FUTEX_PRIVATE_FLAG 0x80u
#define ARM32_FUTEX_CLOCK_REALTIME 0x100u
#define ARM32_FUTEX_CMD_MASK \
	(~(ARM32_FUTEX_PRIVATE_FLAG | ARM32_FUTEX_CLOCK_REALTIME))
#define ARM32_FUTEX_BITSET_MATCH_ANY UINT32_MAX

#define ARM32_FUTEX_OP_SET 0u
#define ARM32_FUTEX_OP_ADD 1u
#define ARM32_FUTEX_OP_OR 2u
#define ARM32_FUTEX_OP_ANDN 3u
#define ARM32_FUTEX_OP_XOR 4u

#define ARM32_FUTEX_CMP_EQ 0u
#define ARM32_FUTEX_CMP_NE 1u
#define ARM32_FUTEX_CMP_LT 2u
#define ARM32_FUTEX_CMP_LE 3u
#define ARM32_FUTEX_CMP_GT 4u
#define ARM32_FUTEX_CMP_GE 5u

enum {
	FD_UNUSED = 0,
	FD_HOST_FILE,
	FD_HOST_DIRECTORY,
	FD_STDIN,
	FD_STDOUT,
	FD_STDERR,
	FD_NULL,
	FD_ZERO,
	FD_RANDOM,
	FD_SPIKE2_UART,
	FD_SPIKE2_SPI,
	FD_SPIKE2_I2C,
	FD_KIKI_PCM,
	FD_KIKI_VIDEO,
	FD_KIKI_GL,
	FD_PROC_TEXT,
	FD_GPIO_SYSFS,
	FD_EVENTFD,
	FD_LOCAL_SOCKET,
	FD_LOCAL_STREAM,
	FD_NETLINK_ROUTE,
	FD_INET_DGRAM,
	FD_HTTP_STREAM,
	FD_KIKI_PCM_CABINET,
	FD_TYPE_COUNT
};

#define ARM32_IO_MASK_BIT(fd_type) (UINT32_C(1) << (unsigned)(fd_type))
#define ARM32_IO_MASK_ALL          UINT32_MAX

struct arm32_linux_thread;

typedef struct arm32_io_waiter {
	uint32_t mask;
	int woken;
	host_cond_t *cond;
	struct arm32_linux_thread *thread;
	struct arm32_io_waiter *next;
} arm32_io_waiter_t;

typedef struct {
	uint64_t global;
	uint32_t by_type[32];
} arm32_io_snapshot_t;

typedef struct {
	int active;
	uint32_t references;
	uint64_t counter;
	uint32_t status_flags;
	int semaphore;
} arm32_eventfd_t;

typedef struct arm32_local_stream_pair arm32_local_stream_pair_t;

typedef struct {
	arm32_local_stream_pair_t *pair;
	uint32_t service_calls;
	uint32_t references;
	uint32_t status_flags;
	uint8_t side;
	uint8_t shutdown; /* bit 0: receive closed; bit 1: send closed */
} arm32_local_stream_endpoint_t;

typedef struct {
	uint8_t bytes[ARM32_SOCKET_BUFFER_CAPACITY];
	uint8_t *expanded;
	size_t capacity;
	size_t head;
	size_t size;
} arm32_local_stream_buffer_t;

struct arm32_local_stream_pair {
	arm32_local_stream_endpoint_t endpoints[2];
	arm32_local_stream_buffer_t incoming[2];
};

typedef guest_vfs_directory_entry_t arm32_directory_entry_t;
typedef guest_vfs_directory_t arm32_directory_t;

typedef struct {
	int type;
	FILE *file;
	/* The guest file's bytes within `file`: the whole host file, or one
	 * member of a ROM-set archive. Use the fd_stream_* helpers, never the
	 * FILE position or size directly. */
	kiki_host_fs_extent_t file_extent;
	int reading;
	uint64_t file_id;
	/* For a bounded stream, the member's metadata as stat reported it at
	 * open; the FILE's own metadata describes the whole archive. */
	guest_vfs_metadata_t file_metadata;
	arm32_directory_t *directory;
	uint32_t flags;
	uint32_t descriptor_flags;
	uint64_t inode;
	uint32_t mode;
	arm32_eventfd_t *eventfd;
	arm32_local_stream_endpoint_t *local_stream;
	void *http_exchange_token; /* owned by an in-flight host call */
	uint8_t *http_request;
	size_t http_request_length;
	uint8_t *http_response;
	size_t http_response_length;
	size_t http_response_offset;
	int http_response_ready;
	uint8_t socket_shutdown;
	uint8_t socket_local_address[28];
	uint32_t socket_local_address_length;
	uint8_t socket_peer_address[28];
	uint32_t socket_peer_address_length;
	int socket_bound;
	int socket_listening;
	uint16_t socket_domain;
	uint32_t socket_send_buffer;
	uint32_t socket_receive_buffer;
	char socket_name[110];
	uint32_t socket_name_length;
	arm32_local_stream_endpoint_t
		*socket_pending[ARM32_SOCKET_BACKLOG_CAPACITY];
	uint32_t socket_pending_head;
	uint32_t socket_pending_size;
	uint8_t *gl_response;
	size_t gl_response_length;
	size_t gl_response_offset;
	uint64_t gl_exchange;
	char guest_path[ARM32_LINUX_PATH_MAX];
} arm32_fd_t;

typedef guest_vfs_mutable_mode_t arm32_mutable_mode_t;

typedef struct {
	uint32_t references;
	/* mmap2 request provenance is distinct from a direct host file view:
	 * smaller file mappings use owned copied backing but remain file-origin
	 * mappings to an inspector. */
	int requested_file;
	int requested_shared;
	uint64_t source_file_offset;
	int file_backed;
	int file_writable;
	guest_mem_t origin;
	void *file_mapping_object;
	void *file_view_base;
	size_t file_view_size;
} arm32_mapping_backing_t;

typedef struct {
	int active;
	uint32_t base;
	uint32_t size;
	uint8_t *page_protections;
	uint8_t *page_present;
	uint32_t present_page_count;
	uint32_t protection_edits_since_compaction;
	uint8_t is_stack;
	/* This is a non-owning guest-address view. Only backing->origin owns the
	 * host allocation or file view. Topology-changing syscalls are exclusive,
	 * so the backing reference count does not need to be atomic. */
	guest_mem_t memory;
	arm32_mapping_backing_t *backing;
} arm32_mapping_t;

typedef struct {
	arm32_linux_region_t region;
	uint8_t *page_protections;
} arm32_fixed_region_t;

typedef struct arm32_linux_impl arm32_linux_impl_t;

#define ARM32_BLOCK_PROFILE_BUCKETS 4096u
typedef struct {
	uint32_t page;
	uint64_t blocks;
} arm32_block_profile_bucket_t;

typedef struct {
	uint64_t started_ns;
	uint64_t blocks;
	uint64_t spill;
	arm32_block_profile_bucket_t buckets[ARM32_BLOCK_PROFILE_BUCKETS];
} arm32_block_profile_t;

/* Ordinary syscall numbers, futex commands 0..15, then an explicit other row.
 * These are diagnostic buckets, never limits on guest requests. */
#define ARM32_SERVICE_PROFILE_OTHER 528u
typedef struct {
	uint64_t calls, bql_ns, body_ns, max_body_ns;
} arm32_service_profile_row_t;
typedef struct {
	uint64_t started_ns;
	arm32_service_profile_row_t rows[ARM32_SERVICE_PROFILE_OTHER + 1u];
} arm32_service_profile_t;

typedef struct {
	int created;
	int armed;
	uint32_t id;
	uint32_t helper_tid;
	uint32_t object_address;
	uint32_t callback;
	uint32_t callback_argument;
	uint32_t trampoline_address;
	uint64_t delivery_count;
	uint64_t interval_nanoseconds;
	uint64_t next_deadline_nanoseconds;
} arm32_timer_t;

typedef struct arm32_linux_thread {
	arm32_linux_impl_t *process;
	kiki_cpu_t *cpu; /* Main may be caller-owned; children belong to the kernel. */
	int owns_cpu;
	arm32_eabi_cpu_t eabi;
	kiki_cpu_hook_t *invalid_hook;
	kiki_cpu_hook_t *memory_fault_hook;
	kiki_cpu_hook_t *stop_hook;
	kiki_cpu_hook_t *proc_dispatch_hook;
	kiki_cpu_hook_t *debug_guest_call_hook;
	kiki_cpu_hook_t *return_trampoline_hook;
	kiki_cpu_hook_t *radium_text_render_hook;
	kiki_cpu_hook_t *radium_text_frame_boundary_hook;
	kiki_cpu_hook_t *switch_translate_hook;
	kiki_cpu_hook_t *switch_event_enqueue_hook;
	kiki_cpu_hook_t *switch_event_dispatch_hook;
	kiki_cpu_hook_t *switch_event_schedule_hook;
	kiki_cpu_hook_t *ball_device_update_hook;
	kiki_cpu_hook_t *ball_device_increment_hook;
	kiki_cpu_hook_t *ball_device_decrement_hook;
	kiki_cpu_hook_t *ball_device_count_write_hook;
	kiki_cpu_hook_t *memory_write_trace_hook;
	kiki_cpu_hook_t *ball_device_callback_hooks[
		ARM32_LINUX_BALL_DEVICE_SLOT_CAPACITY];
	kiki_cpu_hook_t *guest_trace_hooks[ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
    kiki_cpu_hook_t *startup_hooks[ARM32_LINUX_STARTUP_POINT_COUNT];
	kiki_cpu_hook_t *kuser_hook;
	int kuser_hook_installed;
	int kuser_page_mapped;
	int invalid_hook_installed;
	int memory_fault_hook_installed;
	int stop_hook_installed;
	int proc_dispatch_hook_installed;
	int debug_guest_call_hook_installed;
	int return_trampoline_hook_installed;
	int radium_text_render_hook_installed;
	int radium_text_frame_boundary_hook_installed;
	int switch_translate_hook_installed;
	int switch_event_enqueue_hook_installed;
	int switch_event_dispatch_hook_installed;
	int switch_event_schedule_hook_installed;
	int ball_device_update_hook_installed;
	int ball_device_increment_hook_installed;
	int ball_device_decrement_hook_installed;
	int ball_device_count_write_hook_installed;
	int memory_write_trace_hook_installed;
	uint8_t ball_device_callback_hook_installed[
		ARM32_LINUX_BALL_DEVICE_SLOT_CAPACITY];
	uint8_t guest_trace_hook_installed[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	host_thread_t *host_thread;
	struct arm32_linux_thread *next;
	int pooled;
	arm32_block_profile_t *block_profile;
	arm32_service_profile_t *service_profile;
	guest_futex_waiter_t futex_waiter;
	host_cond_t io_cond;
	int io_cond_initialized;
	/* Per-lifetime state: reset this tail when a joined engine is reused. */
	uint32_t tid;
	uint32_t clear_tid;
	uint32_t robust_list;
	uint32_t scheduler_policy;
	int32_t scheduler_priority;
	char name[ARM32_TASK_COMM_LEN];
	uint32_t start_pc;
	int start_thumb;
	int legacy_syscall_thumb; /* Only the raw-engine dispatch compatibility entry. */
	kiki_cpu_status_t run_error;
	int is_main;
	int done;
	int reapable;
	int execution_holds_bql;
	int execution_active;
	int checkpoint_parked;
	int checkpoint_retire;
	int checkpoint_context_restored;
	uint32_t diagnostic_state;
	uint32_t diagnostic_wait_reason;
	uint64_t last_syscall_pc;
	uint64_t last_arguments[7];
	int64_t last_result;
	uint32_t last_result_valid;
	uint64_t exit_lr;
	uint64_t exit_sp;
	uint32_t last_syscall;
	uint32_t checkpoint_syscall_number;
	uint32_t checkpoint_syscall_arguments[7];
	uint32_t checkpoint_syscall_resume_pc;
	int checkpoint_syscall_thumb;
	int checkpoint_syscall_restart_pending;
	int checkpoint_futex_requeued;
	uint32_t checkpoint_resume_pc;
	int checkpoint_resume_thumb_pending;
	uint32_t current_pc;
	uint32_t last_pc;
	uint64_t current_syscall_sequence;
	uint64_t thread_syscall_count;
	atomic_uint_least64_t fast_syscall_count;
	atomic_uint_least64_t fast_futex_wake_count;
	atomic_uint_least64_t fast_futex_other_count;
	uint64_t slice_count;
	uint64_t cpu_profile_ns;
	uint64_t futex_wait_count;
	uint64_t futex_wake_count;
	uint64_t futex_other_count;
	uint64_t futex_cmp_requeue_count;
	uint64_t futex_wake_op_count;
	uint64_t futex_wait_bitset_count;
	uint64_t bql_wait_started_ns;
	uint64_t bql_wait_total_ns;
	uint64_t bql_wait_max_ns;
	uint64_t first_run_ns;
	uint64_t last_run_ns;
	uint64_t last_slice_ns;
	uint64_t max_slice_ns;
	uint32_t slice_blocks;
	uint8_t *read_scratch;
	int boot_waking;
	uint32_t timed_wait_kind;
	uint64_t timed_wait_deadline_ns;
	host_cond_t *timed_wait_cond;
} arm32_linux_thread_t;

typedef enum {
	ARM32_DEPENDENCY_FUTEX_ENQUEUE,
	ARM32_DEPENDENCY_FUTEX_WAKE,
	ARM32_DEPENDENCY_FUTEX_REQUEUE,
	ARM32_DEPENDENCY_FUTEX_RETURN,
	ARM32_DEPENDENCY_TIMER_DELIVER,
	ARM32_DEPENDENCY_TIMER_NEXT_WAIT,
	ARM32_DEPENDENCY_PRESENT_BEGIN,
	ARM32_DEPENDENCY_PRESENT_END,
	ARM32_DEPENDENCY_TOPOLOGY_END
} arm32_dependency_kind_t;

typedef struct {
	uint64_t sequence;
	uint64_t timestamp_ns;
	uint64_t syscall_sequence;
	uint32_t tid;
	uint32_t pc;
	arm32_dependency_kind_t kind;
	union {
		struct {
			uint64_t wait_sequence;
			uint32_t address;
			uint32_t expected;
			uint32_t bitset;
			uint32_t target_tid;
			uint32_t operation;
			uint32_t destination;
			int32_t result;
		} futex;
		struct {
			uint64_t delivery;
			uint64_t deadline_ns;
			uint64_t guest_now_ns;
			uint32_t callback;
		} timer;
		struct {
			uint64_t submission;
			uint32_t presents;
			uint32_t bytes;
			int result;
		} present;
		struct {
			uint64_t started_ns, quiesced_ns;
			uint32_t number, arguments[4];
			int32_t result;
		} topology;
	} detail;
} arm32_dependency_event_t;

typedef struct {
	arm32_dependency_event_t *events;
	host_mutex_t lock;
	uint32_t capacity;
	uint32_t retained;
	uint32_t next_index;
	uint64_t total;
} arm32_dependency_trace_t;

/* Linux allows signals 1..64. Index 0 is unused. */
#define ARM32_SIGNAL_COUNT 65u

typedef enum {
	ARM32_DEBUG_GUEST_CALL_IDLE = 0,
	ARM32_DEBUG_GUEST_CALL_REQUESTED = 1,
	ARM32_DEBUG_GUEST_CALL_IN_FLIGHT = 2,
} arm32_debug_guest_call_state_t;

typedef struct {
	uint32_t general[6];
	uint32_t cpsr;
	uint64_t vfp[32];
	uint32_t fpscr;
	uint32_t fpexc;
} arm32_debug_guest_call_frame_t;

typedef struct {
	uint32_t state;
	uint32_t function_address;
	uint32_t argument;
	uint32_t tid;
	arm32_debug_guest_call_frame_t saved_frame;
} arm32_debug_guest_call_t;

#define ARM32_BOOT_WAIT_BUCKETS 48u

enum {
	ARM32_BOOT_WAIT_NANOSLEEP = 0,
	ARM32_BOOT_WAIT_FUTEX_TIMED = 1,
	ARM32_BOOT_WAIT_FUTEX_INDEF = 2,
	ARM32_BOOT_WAIT_IO_TIMED = 3,
	ARM32_BOOT_WAIT_IO_INDEF = 4,
	ARM32_BOOT_WAIT_TIMER = 5,
	ARM32_BOOT_WAIT_UART = 6,
	ARM32_BOOT_WAIT_SPI = 7,
	ARM32_BOOT_WAIT_GL = 8,
	ARM32_BOOT_WAIT_VIDEO = 9,
	ARM32_BOOT_WAIT_HOST_SVC = 10,
	ARM32_BOOT_WAIT_KIND_COUNT = 11,
};

typedef struct {
	uint32_t pc;
	uint32_t kind;
	uint64_t count;
	uint64_t total_ns;
	uint64_t max_ns;
} arm32_boot_wait_bucket_t;

typedef enum {
	ARM32_TIMED_WAIT_NONE = 0,
	ARM32_TIMED_WAIT_STATE_COND = 1,
	ARM32_TIMED_WAIT_TIMER = 2,
	ARM32_TIMED_WAIT_FUTEX = 3,
	ARM32_TIMED_WAIT_UART = 4,
} arm32_timed_wait_kind_t;

typedef struct {
	int wake_futex;
	int wake_uart;
} arm32_boot_ff_wakes_t;

typedef struct {
	int dumped;
	uint64_t start_ns;
	uint64_t end_ns;
	uint64_t last_state_ns;
	uint32_t finite_waiters;
	int audio_pcm_started;
	uint64_t any_runnable_ns;
	uint64_t runnable_exec_ns;
	uint64_t runnable_bql_ns;
	uint64_t runnable_waking_ns;
	uint64_t all_blocked_any_ns;
	uint64_t all_blocked_finite_no_ext_no_audio_ns;
	uint64_t all_blocked_finite_no_ext_incl_audio_ns;
	uint64_t all_blocked_ext_busy_ns;
	uint64_t all_blocked_indef_only_ns;
	uint64_t first_open_us;
	uint64_t first_so_open_us;
	uint64_t first_gl_open_us;
	uint64_t first_gl_submit_us;
	uint64_t first_video_write_us;
	uint64_t first_audio_pcm_us;
	uint64_t first_nonzero_audio_pcm_us;
	uint64_t audio_pcm_writes;
	uint64_t audio_pcm_nonzero_writes;
	uint64_t last_enotdir_us;
	uint64_t open_calls;
	uint64_t open_ns;
	uint64_t enotdir_count;
	uint64_t enotdir_resolve_ns;
	uint64_t enotdir_log_ns;
	uint64_t enoent_count;
	uint64_t enoent_ns;
	uint64_t fill_mapping_count;
	uint64_t fill_mapping_bytes;
	uint64_t fill_mapping_zero_ns;
	uint64_t fill_mapping_read_ns;
	uint64_t read_calls;
	uint64_t read_bytes;
	uint64_t read_ns;
	uint64_t fsync_calls;
	uint64_t fsync_ns;
	uint64_t brk_calls;
	uint32_t brk_peak;
	uint64_t mmap_anon_count;
	uint64_t mmap_anon_bytes;
	uint64_t mmap_file_count;
	uint64_t mmap_file_bytes;
	uint64_t mmap_file_view_count;
	uint64_t mmap_file_view_bytes;
	uint64_t stack_mapping_count;
	uint64_t stack_mapping_bytes;
	uint64_t worker_stack_peak_bytes;
	uint64_t worker_stack_sampled_count;
	uint64_t agent_defer_count;
	uint64_t agent_defer_park;
	uint64_t agent_defer_timeout;
	atomic_uint_least64_t startup_hook_hits;
	uint64_t wait_count[ARM32_BOOT_WAIT_KIND_COUNT];
	uint64_t wait_ns[ARM32_BOOT_WAIT_KIND_COUNT];
	uint32_t wait_bucket_count;
	arm32_boot_wait_bucket_t wait_buckets[ARM32_BOOT_WAIT_BUCKETS];
} arm32_boot_profile_t;

enum { BQL_SLOW_MS = 250, BQL_EVENT_COUNT = 32 };

typedef struct {
	const char *site;
	uint32_t tid, number, pc;
	uint64_t started_ms;
} bql_operation_t;

typedef struct {
	bql_operation_t operation;
	uint64_t elapsed_ms;
	int waiting;
} bql_event_t;

typedef struct {
	const char *reason;
	int32_t result;
	uint32_t flags;
	uint64_t repeats;
	char paths[512]; /* normalized path, then original path, both NUL-terminated */
} open_failure_t;

struct arm32_linux_impl {
	guest_mem_t heap;
	guest_mem_t return_trampoline;
	uint32_t brk_base;
	uint32_t brk_current;
	uint32_t brk_limit;
	size_t heap_committed_size;
	uint32_t mmap_cursor;
	uint32_t mmap_base;
	uint32_t mmap_limit;
	uint32_t stack_limit;
	uint32_t pid;
	uint32_t next_tid;
	uint32_t random_state;
	uint32_t fake_cycle_counter;
	uint64_t guest_monotonic_origin_host_ns;
	uint64_t guest_monotonic_origin_value_ns;
	uint64_t guest_realtime_origin_host_ns;
	uint64_t guest_realtime_origin_value_ns;
	/* Host pause support. The guest clock origins above are expressed in
	 * "unpaused host time": the host monotonic clock frozen at the pause start
	 * while paused, minus every completed pause. pause_seq is a seqlock with a
	 * single writer (arm32_linux_set_paused under state_lock), so clock readers
	 * on any guest worker see a consistent started/total pair. */
	atomic_uint pause_seq;
	atomic_int pause_requested;
	atomic_uint_fast64_t pause_started_host_ns;
	atomic_uint_fast64_t paused_total_ns;
	/* Monotonic virtual-clock offset accumulated during boot fast-forwarding.
	 * Only ever increased under state_lock (wrapped in pause_seq), and never
	 * decremented after disarm so guest clocks remain strictly monotonic. */
	atomic_uint_fast64_t boot_clock_offset_ns;
	uint32_t creation_mask;
	uint32_t slice_instructions;
	int concurrent_execution;
	kiki_cpu_domain_t *cpu_domain;
	int owns_cpu_domain;
	int shared_address_space;
	int kuser_helpers;
	uint32_t frame_timer_callback_address;
	uint32_t frame_timer_callback_argument;
	int discover_frame_timer;
	uint32_t proc_dispatch_address;
	uint32_t debug_guest_call_address;
	uint32_t radium_text_render_address;
	uint32_t radium_text_vtable_address_point;
	uint32_t radium_text_frame_boundary_address;
	uint32_t radium_text_name_string_offset;
	uint32_t radium_text_value_string_offset;
	uint32_t radium_text_render_enabled_offset;
	void *display_text_user;
	arm32_linux_display_text_publish_t display_text_publish;
	arm32_linux_display_text_frame_t display_text_staging;
	uint64_t display_text_frame_number;
	arm32_debug_guest_call_t debug_guest_call;
	/* Guest signal dispositions recorded by rt_sigaction, indexed by signal
	 * number. 0 is SIG_DFL and 1 is SIG_IGN; anything else is a guest handler
	 * address that arm32_linux_deliver_signal can invoke. */
	uint32_t signal_handlers[ARM32_SIGNAL_COUNT];
	/* Spike 2 mains state exposed through the guest's IIO power attribute. */
	uint32_t power_failed;
	/* Signals raised but not yet run. Linux delivers on the way out of the
	 * kernel, so these are consumed at the next syscall boundary. Atomic so
	 * BQL-free syscall fast paths can check for pending delivery lock-free. */
	atomic_uint_least64_t pending_signals;
	arm32_timer_t timer;
	uint8_t *heap_page_protections;
	arm32_linux_thread_t *threads;
	arm32_linux_thread_t *main_thread;
	uint32_t thread_count;
	uint32_t pooled_engines;
	uint64_t reused_engines;
	uint32_t successful_clones;
	uint64_t clone_attempts;
	uint64_t clone_failures;
	uint64_t clone_failure_counts[ARM32_LINUX_CLONE_FAILURE_STAGE_CAPACITY];
	uint64_t last_clone_failure_sequence;
	uint64_t last_clone_syscall_sequence;
	uint32_t last_clone_parent_tid;
	uint32_t last_clone_pc;
	uint32_t last_clone_stage;
	uint32_t last_clone_guest_errno;
	int32_t last_clone_host_error;
	uint32_t last_clone_native_error;
	uint32_t last_clone_thread_count;
	uint32_t last_clone_arguments[5];
	uint64_t syscall_count;
	uint64_t reaped_fast_syscall_count;
	uint64_t uart_write_log_count;
	uint64_t uart_read_log_count;
	int uart_trace_enabled;
	int debug_logs;
	uint64_t stdio_tap_calls[2];
	uint64_t stdio_tap_bytes[2];
	uint64_t diagnostic_epoch_ns;
	uint32_t thread_high_water;
	uint32_t runnable_threads;
	uint32_t waiting_threads;
	uint32_t done_threads;
	uint32_t runnable_high_water;
	uint32_t waiting_high_water;
	uint32_t done_high_water;
	int stop_requested;
	atomic_int execution_interrupt_requested;
#if defined(KIKI_ARM32_LINUX_TEST_SUPPORT)
	void (*test_before_execution_enter)(void *);
	void *test_before_execution_enter_user;
#endif
	atomic_int checkpoint_requested;
	uint32_t fault_tid;
	uint32_t fault_pc;
	uint32_t fault_cpsr;
	uint32_t fault_instruction;
	kiki_cpu_status_t fault_error;
	int fault_memory_valid;
	uint32_t fault_memory_tid;
	kiki_cpu_status_t fault_memory_status;
	uint32_t fault_memory_address;
	uint32_t fault_memory_size;
	uint64_t fault_memory_value;
	uint32_t fault_memory_mapping_base;
	uint32_t fault_memory_mapping_size;
	uint32_t fault_memory_recorded_protection;
	uint32_t fault_memory_parent_protection;
	uint32_t fault_memory_child_protection;
	uint32_t fault_memory_r0;
	uint32_t fault_memory_r1;
	uint32_t fault_memory_r4;
	uint32_t fault_memory_r2;
	uint32_t fault_memory_r3;
	uint32_t fault_memory_r5;
	uint32_t fault_memory_r6;
	uint32_t fault_memory_r7;
	uint32_t fault_memory_lr;
	host_mutex_t state_lock;
	host_mutex_t bql;
	bql_operation_t bql_owner;
	bql_event_t bql_events[BQL_EVENT_COUNT];
	atomic_uint bql_write, bql_read, bql_dropped;
	host_cond_t read_done;
	unsigned read_waiters;
	host_cond_t execution_cond;
	host_cond_t io_ready_cond;
	host_cond_t timer_ready_cond;
	atomic_uint_least64_t io_global_generation;
	atomic_uint_least32_t io_type_generation[32];
	uint64_t timer_ready_generation;
	arm32_io_waiter_t *io_waiter_head;
	uint32_t io_waiter_mask;
	uint32_t io_waiters;
	uint32_t execution_waiters;
	uint32_t timer_waiters;
	uint32_t active_executors;
	/* state_lock-owned native UART handlers; not checkpoint payload. */
	uint32_t uart_write_preflight_users;
	int topology_exclusive;
	/* state_lock-owned; mirrors pause_requested for executor admission. */
	int execution_paused;
	/* Opt-in, BQL-owned aggregates. No per-call clock reads when disabled. */
	int topology_profile_enabled;
	int cpu_profile_enabled;
	int block_profile_enabled;
	int service_profile_enabled;
	uint64_t topology_profile_started_ns;
	struct {
		uint64_t calls, bql_ns, quiesce_ns, body_ns, maximum_pause_ns;
		uint32_t maximum_tid, syscall_number;
	} topology_profile[9]; /* Indexed by syscall_changes_topology(). */
	uint64_t clone_profile_ns[9];
	host_mutex_t switch_trace_lock;
	host_mutex_t uart_lock;
	host_cond_t uart_ready;
	host_cond_t node_request_space;
	uint32_t uart_waiters;
	uint32_t node_request_space_waiters;
	host_mutex_t futex_lock;
	guest_futex_table_t futex_table;
	arm32_dependency_trace_t dependency_trace;
	uint32_t futex_trace_address;
	int futex_trace_mode;
	uint32_t memory_write_trace_address;
	atomic_uint memory_write_trace_emitted;
	int memory_write_trace_enabled;
	uint32_t nanosleep_trace_tid;
	uint32_t nanosleep_trace_emitted;
	int nanosleep_trace_mode;
	uint32_t clone_trace_tid;
	uint32_t clone_trace_emitted;
	int clone_trace_mode;
	int locks_initialized;
	int uart_sync_initialized;
	int futex_sync_initialized;
	int futex_stopping;
	kiki_cpu_t *last_guest_cpu;
	kiki_cpu_t *dispatch_cpu;
	arm32_linux_thread_t *dispatch_thread;
	arm32_fixed_region_t fixed_regions[ARM32_LINUX_FIXED_MAX];
	size_t fixed_region_count;
	guest_vfs_t vfs;
	char executable[ARM32_LINUX_PATH_MAX];
	char executable_target[ARM32_LINUX_PATH_MAX];
	char last_missing_open[ARM32_LINUX_PATH_MAX];
	uint32_t last_madvise_address;
	uint32_t last_madvise_length;
	uint32_t last_madvise_advice;
	uint32_t madvise_count;
	uint32_t brk_rejection_count;
	uint32_t last_failed_brk_requested;
	uint32_t last_failed_brk_current;
	uint32_t last_failed_brk_limit;
	uint32_t mmap_failure_count;
	uint32_t last_failed_mmap_requested;
	uint32_t last_failed_mmap_length;
	uint32_t last_failed_mmap_protection;
	uint32_t last_failed_mmap_flags;
	uint32_t last_failed_mmap_active_maps;
	uint32_t last_failed_mmap_cursor;
	uint32_t last_failed_mmap_reason;
	spike2_uart_t *spike2_uart;
	struct spike2_spi *spike2_spi;
	struct spike2_i2c *spike2_i2c;
	int spike2_game_sd_access_compat;
	int spike2_network_monitor;
	void *pcm_user;
	arm32_linux_pcm_write_t pcm_write;
	arm32_linux_pcm_write_t cabinet_pcm_write;
	kiki_audio_mixer_write_fn mixer_write;
	void *video_user;
	arm32_linux_video_submit_t video_submit;
	arm32_linux_video_exchange_t video_exchange;
	int (*video_open_file)(void *, uint32_t, FILE *,
		const kiki_host_fs_extent_t *, uint8_t **, size_t *);
	void *gl_user;
	arm32_linux_gl_submit_t gl_submit;
	void *http_user;
	arm32_linux_http_exchange_t http_exchange;
	void *local_service_user;
	arm32_linux_local_service_exchange_t local_service_exchange;
	host_mutex_t service_lock;
	host_cond_t service_cond;
	uint64_t service_next_ticket, service_serving_ticket;
	unsigned service_calls;
	uint32_t service_waiters;
	size_t local_service_response_capacity;
	arm32_local_stream_endpoint_t *agent_service_endpoint;
	arm32_agent_startup_t agent_startup;
	uint8_t uart_termios[36];
	uint32_t uart_modem_bits;
	uint8_t uart_serial[60];
	arm32_fd_t fds[ARM32_LINUX_FD_MAX];
	uint64_t next_file_id;
	uint64_t next_gl_exchange;
	arm32_eventfd_t eventfds[ARM32_LINUX_FD_MAX];
	arm32_mapping_t mappings[ARM32_LINUX_MAP_MAX];
	int continue_on_unknown_syscall;
	/* A guest thread that signals itself (or a sibling) with a fatal signal is
	 * deliberately terminating the process. There is no signal-delivery
	 * machinery here, so the stop is recorded separately from an unsupported
	 * syscall: reporting a guest abort as an emulator limitation sends every
	 * investigation in the wrong direction. */
	int stopped_fatal_signal;
	uint32_t fatal_signal;
	uint32_t fatal_signal_tid;
	uint32_t fatal_signal_target_tid;
	uint32_t fatal_signal_pc;
	/* A guest that ends its own process through exit/exit_group is likewise a
	 * guest decision rather than an emulator limitation. Recording the status
	 * is what separates a deliberate shutdown from the game's own watchdog
	 * firing; without it a clean run-loop return reads exactly like threads
	 * disappearing underneath the scheduler. */
	int stopped_guest_exit;
	uint32_t guest_exit_syscall;
	uint32_t guest_exit_status;
	uint32_t guest_exit_tid;
	uint32_t guest_exit_pc;
	int stopped_unknown;
	uint32_t unknown_tid;
	uint32_t unknown_number;
	uint32_t unknown_pc;
	uint32_t unknown_arguments[7];
	arm32_linux_unknown_syscall_entry_t
		unknown_syscalls[ARM32_LINUX_UNKNOWN_SYSCALL_CAPACITY];
	uint32_t unknown_syscall_write_index;
	uint32_t unknown_syscall_count;
	uint64_t unknown_syscall_total;
	arm32_linux_unknown_syscall_entry_t
		recent_syscalls[ARM32_LINUX_RECENT_SYSCALL_CAPACITY];
	uint32_t recent_syscall_write_index;
	uint32_t recent_syscall_count;
	uint32_t switch_translate_address;
	uint32_t switch_channel_state_base;
	uint32_t switch_channel_state_stride;
	uint32_t switch_channel_state_bytes;
	uint32_t switch_channel_alias_count;
	uint32_t switch_channel_alias_guest[
		ARM32_LINUX_SWITCH_CHANNEL_ALIAS_CAPACITY];
	uint32_t switch_channel_alias_wire[
		ARM32_LINUX_SWITCH_CHANNEL_ALIAS_CAPACITY];
	uint32_t switch_event_enqueue_address;
	uint32_t switch_event_dispatch_address;
	uint32_t switch_event_schedule_address;
	uint32_t ball_device_update_address;
	uint32_t ball_device_increment_address;
	uint32_t ball_device_decrement_address;
	uint32_t ball_device_table_address;
	uint32_t ball_device_stride;
	uint32_t ball_device_object_offset;
	uint32_t ball_device_count_offset;
	uint32_t ball_device_first;
	uint32_t ball_device_last;
	uint32_t guest_trace_point_count;
    uint32_t startup_addresses[ARM32_LINUX_STARTUP_POINT_COUNT];
    arm32_linux_startup_event_fn startup_event;
    void *startup_user;
	uint32_t guest_trace_point_addresses[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	uint32_t guest_trace_point_mask;
	uint32_t guest_trace_point_register_filter_indices[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	uint32_t guest_trace_point_register_filter_masks[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	uint32_t guest_trace_point_register_filter_values[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	uint32_t guest_trace_point_indirect_filter_bases[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	int32_t guest_trace_point_indirect_filter_offsets[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	uint32_t guest_trace_point_indirect_filter_dereference_counts[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	int32_t guest_trace_point_indirect_filter_pointee_offsets[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	uint32_t guest_trace_point_indirect_filter_widths[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	uint32_t guest_trace_point_indirect_filter_masks[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	uint32_t guest_trace_point_indirect_filter_values[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	int guest_tracing;
	int switch_translation_tracing;
	arm32_linux_switch_translation_entry_t
		switch_translations[ARM32_LINUX_SWITCH_TRANSLATION_CAPACITY];
	uint32_t switch_translation_write_index;
	uint32_t switch_translation_count;
	uint64_t switch_translation_total;
	arm32_linux_switch_event_entry_t
		switch_events[ARM32_LINUX_SWITCH_EVENT_CAPACITY];
	uint32_t switch_event_write_index;
	uint32_t switch_event_count;
	uint64_t switch_event_total;
	arm32_linux_ball_device_event_entry_t
		ball_device_events[ARM32_LINUX_BALL_DEVICE_EVENT_CAPACITY];
	uint32_t ball_device_event_write_index;
	uint32_t ball_device_event_count;
	uint64_t ball_device_event_total;
	uint32_t ball_device_count_addresses[
		ARM32_LINUX_BALL_DEVICE_SLOT_CAPACITY];
	uint32_t ball_device_callback_addresses[
		ARM32_LINUX_BALL_DEVICE_SLOT_CAPACITY];
	uint8_t ball_device_counts[ARM32_LINUX_BALL_DEVICE_SLOT_CAPACITY];
	uint8_t ball_device_count_valid[
		ARM32_LINUX_BALL_DEVICE_SLOT_CAPACITY];
	arm32_linux_guest_trace_entry_t
		guest_trace_events[ARM32_LINUX_GUEST_TRACE_EVENT_CAPACITY];
	uint32_t guest_trace_write_index;
	uint32_t guest_trace_event_count;
	uint64_t guest_trace_total;
	uint64_t guest_trace_point_hits[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	uint64_t suppressed_enotdir_opens;
	open_failure_t open_failures[64];
	unsigned next_open_failure;
	/* Always-maintained occupancy counters under state_lock so both boot
	 * profiling and boot virtual-clock fast-forwarding share one truth. */
	uint32_t sched_bql_waiters;
	uint32_t sched_waking_waiters;
	uint32_t sched_external_busy;
	/* Boot virtual-clock fast-forwarding state. */
	atomic_int boot_ff_armed;
	atomic_int boot_ff_disarmed;
	atomic_int boot_startup_root_completed;
	int boot_ff_enabled;
	uint64_t boot_ff_max_offset_ns;
	uint64_t boot_ff_jumps;
	uint64_t boot_ff_last_startup_check_guest_ns;
	const char *boot_ff_disarm_reason;
	atomic_int *boot_ff_external_disarm;
	int (*external_host_busy)(void *user);
	int (*startup_complete_probe)(
		void *user, arm32_linux_startup_read_fn read, void *read_user);
	void (*boot_clock_advance_notify)(void *user, uint64_t delta_ns);
	void *boot_clock_user;
	arm32_boot_profile_t *boot_profile;
};

typedef struct {
	uint32_t kind;
	uint32_t index;
	uint32_t base;
	uint32_t size;
	void *host;
	const void *backing;
	uint32_t backing_retained;
	uint32_t page_count;
	uint32_t committed_pages;
	uint8_t *page_protections;
	uint8_t *page_present;
} arm32_checkpoint_region_t;

typedef struct {
	kiki_cpu_t *cpu;
	kiki_cpu_state_t *context;
	uint32_t tid;
	uint32_t clear_tid;
	uint32_t robust_list;
	uint32_t scheduler_policy;
	int32_t scheduler_priority;
	uint32_t start_pc;
	int start_thumb;
	int resume_thumb;
	uint32_t current_pc;
	uint32_t last_pc;
	uint32_t last_syscall;
	uint32_t checkpoint_syscall_number;
	uint32_t checkpoint_syscall_arguments[7];
	uint32_t checkpoint_syscall_resume_pc;
	int checkpoint_syscall_thumb;
	int checkpoint_syscall_restart_pending;
	int is_main;
	char name[ARM32_TASK_COMM_LEN];
} arm32_checkpoint_thread_t;

typedef struct {
	int type;
	FILE *file;
	/* A bounded stream's member metadata; restore re-derives the extent by
	 * reopening the member. */
	guest_vfs_metadata_t file_metadata;
	arm32_directory_t *directory;
	arm32_eventfd_t *eventfd;
	arm32_local_stream_endpoint_t *local_stream;
	uint32_t flags;
	uint32_t descriptor_flags;
	uint64_t inode;
	uint32_t mode;
	int32_t file_origin;
	int32_t eventfd_index;
	int32_t local_stream_index;
	uint8_t local_stream_side;
	int socket_bound;
	int socket_listening;
	uint16_t socket_domain;
	char socket_name[110];
	uint32_t socket_name_length;
	int32_t socket_pending_indices[ARM32_SOCKET_BACKLOG_CAPACITY];
	uint8_t socket_pending_sides[ARM32_SOCKET_BACKLOG_CAPACITY];
	uint32_t socket_pending_head;
	uint32_t socket_pending_size;
	uint32_t socket_send_buffer;
	uint32_t socket_receive_buffer;
	uint8_t socket_local_address[28];
	uint32_t socket_local_address_length;
	uint8_t socket_peer_address[28];
	uint32_t socket_peer_address_length;
	int64_t file_position;
	size_t directory_count;
	size_t directory_position;
	size_t http_request_length;
	uint8_t *http_request;
	size_t http_response_length;
	size_t http_response_offset;
	int http_response_ready;
	uint8_t socket_shutdown;
	uint8_t *http_response;
	size_t gl_response_length;
	size_t gl_response_offset;
	uint8_t *gl_response;
	char guest_path[ARM32_LINUX_PATH_MAX];
} arm32_checkpoint_fd_t;

typedef struct {
	arm32_local_stream_pair_t *identity;
	uint32_t references[2];
	uint32_t status_flags[2];
	uint8_t shutdown[2];
	uint8_t sides[2];
	arm32_local_stream_buffer_t incoming[2];
} arm32_checkpoint_local_stream_t;

struct arm32_linux_checkpoint {
	const arm32_linux_impl_t *owner;
	uint32_t thread_count;
	arm32_checkpoint_thread_t threads[ARM32_LINUX_THREAD_MAX];
	uint32_t region_count;
	arm32_checkpoint_region_t *regions;
	uint32_t writable_page_count;
	uint32_t *page_addresses;
	void **page_hosts;
	uint8_t *page_data;
	uint64_t payload_bytes;
	uint32_t brk_current;
	uint32_t mmap_cursor;
	uint32_t next_tid;
	uint32_t random_state;
	uint32_t fake_cycle_counter;
	uint32_t creation_mask;
	uint32_t signal_handlers[ARM32_SIGNAL_COUNT];
	uint64_t pending_signals;
	uint64_t guest_monotonic_nanoseconds;
	uint64_t guest_realtime_nanoseconds;
	uint32_t audio_tid;
	arm32_timer_t timer;
	uint64_t timer_remaining_nanoseconds;
	uint8_t uart_termios[sizeof(((arm32_linux_impl_t *)0)->uart_termios)];
	uint32_t uart_modem_bits;
	uint8_t uart_serial[sizeof(((arm32_linux_impl_t *)0)->uart_serial)];
	arm32_eventfd_t eventfds[ARM32_LINUX_FD_MAX];
	arm32_checkpoint_fd_t fds[ARM32_LINUX_FD_MAX];
	uint32_t local_stream_count;
	arm32_checkpoint_local_stream_t local_streams[
		ARM32_LINUX_FD_MAX / 2u];
	int32_t agent_service_stream_index;
	arm32_agent_startup_t agent_startup;
	uint8_t agent_service_stream_side;
	char vfs_cwd[ARM32_LINUX_PATH_MAX];
	guest_vfs_mutable_mode_t vfs_mutable_modes[GUEST_VFS_MODE_MAX];
};

typedef guest_vfs_metadata_t host_metadata_t;

static uint32_t align_down(uint32_t value)
{
	return value & ~(ARM32_PAGE_SIZE - 1u);
}

static int align_size(uint32_t length, uint32_t *aligned)
{
	if (!length || length > UINT32_MAX - (ARM32_PAGE_SIZE - 1u))
		return -1;
	*aligned = (length + ARM32_PAGE_SIZE - 1u) & ~(ARM32_PAGE_SIZE - 1u);
	return 0;
}

static int copy_text(char *destination, size_t capacity, const char *source)
{
	if (!source)
		source = "";
	size_t length = strlen(source);
	if (length >= capacity)
		return -1;
	memcpy(destination, source, length + 1);
	return 0;
}

static arm32_linux_impl_t *implementation(const arm32_linux_t *linux)
{
	return linux ? (arm32_linux_impl_t *)linux->implementation : NULL;
}

/* The BQL serializes producers. The session worker consumes copies only,
 * so a slow log write can never delay a lock handoff. */
static void bql_record(arm32_linux_impl_t *impl, bql_operation_t op,
                       uint64_t now, int waiting)
{
	if (now < op.started_ms || now - op.started_ms < BQL_SLOW_MS) return;
	unsigned write = atomic_load_explicit(&impl->bql_write, memory_order_relaxed);
	if (write - atomic_load_explicit(&impl->bql_read, memory_order_acquire) >= BQL_EVENT_COUNT) {
		atomic_fetch_add_explicit(&impl->bql_dropped, 1, memory_order_relaxed);
		return;
	}
	impl->bql_events[write % BQL_EVENT_COUNT] =
		(bql_event_t){op, now - op.started_ms, waiting};
	atomic_store_explicit(&impl->bql_write, write + 1, memory_order_release);
}

void arm32_linux_drain_lock_events(arm32_linux_t *linux)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->debug_logs) return;
	unsigned read = atomic_load_explicit(&impl->bql_read, memory_order_relaxed);
	unsigned end = atomic_load_explicit(&impl->bql_write, memory_order_acquire);
	while (read != end) {
		bql_event_t event = impl->bql_events[read % BQL_EVENT_COUNT];
		atomic_store_explicit(&impl->bql_read, ++read, memory_order_release);
		bql_operation_t op = event.operation;
		uint64_t epoch = impl->diagnostic_epoch_ns / UINT64_C(1000000);
		(void)kiki_run_log_printf("runtime.log",
			"[arm32-lock] %s start_ms=%llu elapsed_ms=%llu site=%s tid=%u syscall=%d pc=0x%08x\n",
			event.waiting ? "wait" : "hold",
			(unsigned long long)(op.started_ms >= epoch ? op.started_ms - epoch : 0),
			(unsigned long long)event.elapsed_ms, op.site, op.tid, (int32_t)op.number, op.pc);
	}
	if (atomic_load_explicit(&impl->bql_dropped, memory_order_relaxed))
		(void)kiki_run_log_printf("runtime.log", "[arm32-lock] dropped=%u\n",
			atomic_exchange_explicit(&impl->bql_dropped, 0, memory_order_relaxed));
}

static void bql_lock(arm32_linux_impl_t *impl, const char *site,
                     uint32_t tid, uint32_t number, uint32_t pc)
{
	if (!impl->debug_logs) {
		host_mutex_lock(&impl->bql);
		return;
	}
	bql_operation_t op = {site, tid, number, pc, host_now_ms()};
	host_mutex_lock(&impl->bql);
	uint64_t now = host_now_ms();
	bql_record(impl, op, now, 1);
	op.started_ms = now;
	impl->bql_owner = op;
}

static void bql_unlock(arm32_linux_impl_t *impl)
{
	if (impl->debug_logs)
		bql_record(impl, impl->bql_owner, host_now_ms(), 0);
	host_mutex_unlock(&impl->bql);
}

static void lock_guest_execution(
	arm32_linux_impl_t *impl, arm32_linux_thread_t *thread,
	const char *site, uint32_t number, uint32_t pc)
{
	bql_lock(impl, site, thread->tid, number, pc);
	/* Linux may clear the local monitor whenever a task is rescheduled. Kiki
	 * must do so because another CPU may have written the shared
	 * reservation granule while this guest thread was not executing. */
	if (impl->last_guest_cpu != thread->cpu) {
		(void)kiki_cpu_clear_exclusive(thread->cpu);
		impl->last_guest_cpu = thread->cpu;
	}
}

static void resume_guest_execution(
	arm32_linux_impl_t *impl, arm32_linux_thread_t *thread, const char *site)
{
	lock_guest_execution(impl, thread, site, thread->last_syscall,
	                     (uint32_t)thread->last_syscall_pc);
}

static int process_stopping(arm32_linux_impl_t *impl);
static int checkpoint_requested(arm32_linux_impl_t *impl);
static int32_t linux_host_error(void);
static uint64_t monotonic_nanoseconds(void);
static int execution_pause_requested(const arm32_linux_impl_t *impl);
static uint64_t guest_clock_host_nanoseconds(
	const arm32_linux_impl_t *impl);
static uint64_t guest_monotonic_nanoseconds(
	const arm32_linux_impl_t *impl);
static uint64_t guest_realtime_nanoseconds(
	const arm32_linux_impl_t *impl);
static uint64_t host_realtime_nanoseconds(void);
static int startup_read(
	void *user, uint32_t address, void *destination, size_t length);
static void boot_ff_disarm_locked(arm32_linux_impl_t *impl, const char *reason);
static void signal_timed_state_waiters_locked(arm32_linux_impl_t *impl);

/* state_lock protects the executor list and CPU lifetimes. The asynchronous
 * stop request is consumed by the execution owner, including requests made
 * before entering guest execution. */
static void request_execution_interrupt_locked(arm32_linux_impl_t *impl)
{
	atomic_store_explicit(
		&impl->execution_interrupt_requested, 1, memory_order_release);
	for (arm32_linux_thread_t *thread = impl->threads;
	     thread; thread = thread->next)
		if (thread->execution_active && thread->cpu)
			(void)kiki_cpu_request_stop(thread->cpu);
}

static void signal_io_state_mask_locked(arm32_linux_impl_t *impl, uint32_t mask);
static void signal_io_state_locked(arm32_linux_impl_t *impl);
static void signal_timer_state_locked(arm32_linux_impl_t *impl);
static void wake_device_waiters_for_stop(arm32_linux_impl_t *impl, int wake_uart);

static void signal_execution_state_locked(arm32_linux_impl_t *impl)
{
	if (impl->execution_waiters)
		host_cond_broadcast(&impl->execution_cond);
}

static void mark_thread_waking_locked(
	arm32_linux_impl_t *impl, arm32_linux_thread_t *thread);

static void signal_uart_ready_locked(arm32_linux_impl_t *impl)
{
	if (impl->uart_waiters) {
		if (atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed) ||
		    impl->boot_profile) {
			host_mutex_lock(&impl->state_lock);
			for (arm32_linux_thread_t *t = impl->threads; t; t = t->next) {
				if (!t->pooled && !t->done &&
				    t->diagnostic_state == ARM32_LINUX_THREAD_WAITING &&
				    t->diagnostic_wait_reason == ARM32_LINUX_THREAD_WAIT_UART)
					mark_thread_waking_locked(impl, t);
			}
			host_mutex_unlock(&impl->state_lock);
		}
		host_cond_broadcast(&impl->uart_ready);
	}
}

static void signal_node_request_space_locked(arm32_linux_impl_t *impl)
{
	if (impl->node_request_space_waiters)
		host_cond_broadcast(&impl->node_request_space);
}

static void request_process_stop_locked(arm32_linux_impl_t *impl)
{
	impl->stop_requested = 1;
	boot_ff_disarm_locked(impl, "stop");
	request_execution_interrupt_locked(impl);
	signal_execution_state_locked(impl);
	signal_io_state_locked(impl);
	signal_timed_state_waiters_locked(impl);
	signal_timer_state_locked(impl);
}

static void wake_device_waiters_for_stop(arm32_linux_impl_t *impl, int wake_uart)
{
	if (impl->futex_sync_initialized) {
		host_mutex_lock(&impl->futex_lock);
		impl->futex_stopping = 1;
		guest_futex_interrupt_all_locked(&impl->futex_table);
		host_mutex_unlock(&impl->futex_lock);
	}
	if (wake_uart && impl->uart_sync_initialized) {
		host_mutex_lock(&impl->uart_lock);
		signal_uart_ready_locked(impl);
		signal_node_request_space_locked(impl);
		host_mutex_unlock(&impl->uart_lock);
	}
}

static int execution_enter(arm32_linux_thread_t *thread)
{
	arm32_linux_impl_t *impl = thread->process;
	host_mutex_lock(&impl->state_lock);
#if defined(KIKI_ARM32_LINUX_TEST_SUPPORT)
	void (*test_hook)(void *) = impl->test_before_execution_enter;
	void *test_user = impl->test_before_execution_enter_user;
	impl->test_before_execution_enter = NULL;
	if (test_hook) {
		host_mutex_unlock(&impl->state_lock);
		test_hook(test_user);
		host_mutex_lock(&impl->state_lock);
	}
#endif
	/* A host pause is not waited for here: a syscall re-enters with the BQL
	 * held. execution_interrupt_requested stays set while paused, so the
	 * re-entered slice stops at once and the worker parks at its loop top. */
	if (impl->topology_exclusive && !impl->stop_requested) {
		impl->execution_waiters++;
		while (impl->topology_exclusive && !impl->stop_requested)
			(void)host_cond_timedwait(
				&impl->execution_cond, &impl->state_lock, 10u);
		impl->execution_waiters--;
	}
	if (impl->stop_requested) {
		host_mutex_unlock(&impl->state_lock);
		return -1;
	}
	impl->active_executors++;
	thread->execution_active = 1;
	/* A checkpoint can be requested after this worker's pre-entry park check.
	 * A newly admitted executor must observe that request too. */
	if (atomic_load_explicit(
	        &impl->execution_interrupt_requested, memory_order_acquire))
		(void)kiki_cpu_request_stop(thread->cpu);
	host_mutex_unlock(&impl->state_lock);
	return 0;
}

static void execution_leave(arm32_linux_thread_t *thread)
{
	arm32_linux_impl_t *impl = thread->process;
	host_mutex_lock(&impl->state_lock);
	if (thread->execution_active) {
		thread->execution_active = 0;
		if (impl->active_executors)
			impl->active_executors--;
		if (!impl->active_executors)
			signal_execution_state_locked(impl);
	}
	host_mutex_unlock(&impl->state_lock);
}

static void execution_quiesce_begin(arm32_linux_impl_t *impl)
{
	host_mutex_lock(&impl->state_lock);
	impl->topology_exclusive = 1;
	request_execution_interrupt_locked(impl);
	if (impl->active_executors) {
		impl->execution_waiters++;
		while (impl->active_executors)
			(void)host_cond_timedwait(
				&impl->execution_cond, &impl->state_lock, 10u);
		impl->execution_waiters--;
	}
	host_mutex_unlock(&impl->state_lock);
}

static void topology_begin(arm32_linux_impl_t *impl)
{
	execution_quiesce_begin(impl);
	(void)kiki_cpu_domain_clear_exclusive(impl->cpu_domain);
}

static void execution_quiesce_end(arm32_linux_impl_t *impl)
{
	host_mutex_lock(&impl->state_lock);
	impl->topology_exclusive = 0;
	atomic_store_explicit(
		&impl->execution_interrupt_requested,
		(impl->stop_requested || checkpoint_requested(impl) ||
		 impl->execution_paused) ? 1 : 0,
		memory_order_release);
	signal_execution_state_locked(impl);
	host_mutex_unlock(&impl->state_lock);
}

static void topology_end(arm32_linux_impl_t *impl)
{
	execution_quiesce_end(impl);
}

static int syscall_changes_topology(uint32_t number)
{
	switch (number) {
	/* Nonzero values also index the private profiling aggregates. */
	case 45u:  return 1; /* brk */
	case 91u:  return 2; /* munmap */
	case 120u: return 3; /* clone */
	case 125u: return 4; /* mprotect */
	case 163u: return 5; /* mremap */
	case 192u: return 6; /* mmap2 */
	case 220u: return 7; /* madvise */
	case 0x000f0002u: return 8; /* cacheflush: invalidates every thread's CPU */
	default:
		return 0;
	}
}

static void topology_profile_record(
	arm32_linux_impl_t *impl, int slot, uint32_t number, uint32_t tid,
	uint64_t started, uint64_t locked, uint64_t quiesced, uint64_t finished)
{
	if (!impl->topology_profile_started_ns)
		impl->topology_profile_started_ns = started;
	impl->topology_profile[slot].calls++;
	impl->topology_profile[slot].syscall_number = number;
	impl->topology_profile[slot].bql_ns += locked - started;
	impl->topology_profile[slot].quiesce_ns += quiesced - locked;
	impl->topology_profile[slot].body_ns += finished - quiesced;
	uint64_t pause = finished - locked;
	if (pause > impl->topology_profile[slot].maximum_pause_ns) {
		impl->topology_profile[slot].maximum_pause_ns = pause;
		impl->topology_profile[slot].maximum_tid = tid;
	}
	uint64_t interval = finished - impl->topology_profile_started_ns;
	if (interval < UINT64_C(5000000000))
		return;
	/* Emitted after reopening execution, but still under the BQL. BQL waits
	 * can overlap peer work and must not be added to process-wide pause time.
	 * The final partial window is deliberately not a complete-run accounting. */
	for (unsigned i = 1; i < 9; ++i) {
		if (!impl->topology_profile[i].calls)
			continue;
		fprintf(stderr,
		        "[arm32-topology] end_ns=%llu interval_ns=%llu syscall=%u "
		        "calls=%llu bql_ns=%llu quiesce_ns=%llu body_ns=%llu "
		        "max_pause_ns=%llu max_tid=%u\n",
		        (unsigned long long)finished,
		        (unsigned long long)interval,
		        impl->topology_profile[i].syscall_number,
		        (unsigned long long)impl->topology_profile[i].calls,
		        (unsigned long long)impl->topology_profile[i].bql_ns,
		        (unsigned long long)impl->topology_profile[i].quiesce_ns,
		        (unsigned long long)impl->topology_profile[i].body_ns,
		        (unsigned long long)impl->topology_profile[i].maximum_pause_ns,
		        impl->topology_profile[i].maximum_tid);
	}
	if (impl->topology_profile[3].calls)
		fprintf(stderr,
		        "[arm32-clone-work] end_ns=%llu interval_ns=%llu "
		        "reap_ns=%llu setup_ns=%llu maps_ns=%llu hooks_regs_ns=%llu "
		        "host_start_ns=%llu join_ns=%llu unhook_ns=%llu "
		        "detach_ns=%llu close_ns=%llu pooled=%u reused=%llu\n",
		        (unsigned long long)finished, (unsigned long long)interval,
		        (unsigned long long)impl->clone_profile_ns[0],
		        (unsigned long long)impl->clone_profile_ns[1],
		        (unsigned long long)impl->clone_profile_ns[2],
		        (unsigned long long)impl->clone_profile_ns[3],
		        (unsigned long long)impl->clone_profile_ns[4],
		        (unsigned long long)impl->clone_profile_ns[5],
		        (unsigned long long)impl->clone_profile_ns[6],
		        (unsigned long long)impl->clone_profile_ns[7],
		        (unsigned long long)impl->clone_profile_ns[8],
		        impl->pooled_engines, (unsigned long long)impl->reused_engines);
	memset(impl->clone_profile_ns, 0, sizeof(impl->clone_profile_ns));
	memset(impl->topology_profile, 0, sizeof(impl->topology_profile));
	impl->topology_profile_started_ns = finished;
}

static void mark_thread_waking_locked(
	arm32_linux_impl_t *impl, arm32_linux_thread_t *thread)
{
	if (impl && thread && !thread->boot_waking) {
		thread->boot_waking = 1;
		impl->sched_waking_waiters++;
	}
}

static uint64_t guest_monotonic_ms(const arm32_linux_impl_t *impl)
{
	return guest_monotonic_nanoseconds(impl) / UINT64_C(1000000);
}

static uint64_t guest_monotonic_ns_to_clock_ns(
	const arm32_linux_impl_t *impl, uint64_t target_mono_ns)
{
	if (!impl || !impl->guest_monotonic_origin_host_ns)
		return target_mono_ns;
	if (target_mono_ns <= impl->guest_monotonic_origin_value_ns)
		return impl->guest_monotonic_origin_host_ns;
	uint64_t delta = target_mono_ns - impl->guest_monotonic_origin_value_ns;
	return impl->guest_monotonic_origin_host_ns > UINT64_MAX - delta
		? UINT64_MAX : impl->guest_monotonic_origin_host_ns + delta;
}

static uint64_t guest_realtime_ns_to_clock_ns(
	const arm32_linux_impl_t *impl, uint64_t target_rt_ns)
{
	if (!impl || !impl->guest_realtime_origin_host_ns)
		return guest_clock_host_nanoseconds(impl);
	if (target_rt_ns <= impl->guest_realtime_origin_value_ns)
		return impl->guest_realtime_origin_host_ns;
	uint64_t delta = target_rt_ns - impl->guest_realtime_origin_value_ns;
	return impl->guest_realtime_origin_host_ns > UINT64_MAX - delta
		? UINT64_MAX : impl->guest_realtime_origin_host_ns + delta;
}

static void signal_timed_state_waiters_locked(arm32_linux_impl_t *impl)
{
	if (!impl)
		return;
	for (arm32_linux_thread_t *t = impl->threads; t; t = t->next) {
		if (!t->pooled &&
		    t->timed_wait_kind == ARM32_TIMED_WAIT_STATE_COND &&
		    t->timed_wait_cond) {
			if (t->timed_wait_cond == &impl->io_ready_cond)
				host_cond_broadcast(t->timed_wait_cond);
			else
				host_cond_signal(t->timed_wait_cond);
		}
	}
}

static void boot_ff_disarm_locked(arm32_linux_impl_t *impl, const char *reason)
{
	if (!impl)
		return;
	atomic_store_explicit(&impl->boot_ff_disarmed, 1, memory_order_release);
	if (atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed)) {
		atomic_store_explicit(&impl->boot_ff_armed, 0, memory_order_release);
		if (!impl->boot_ff_disarm_reason)
			impl->boot_ff_disarm_reason = reason ? reason : "disarmed";
	}
}

static void boot_clock_maybe_advance_locked(
	arm32_linux_impl_t *impl, arm32_linux_thread_t *self_thread,
	arm32_boot_ff_wakes_t *wakes)
{
	if (!impl ||
	    !atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed))
		return;
	if (impl->boot_ff_external_disarm &&
	    atomic_load_explicit(
		    impl->boot_ff_external_disarm, memory_order_seq_cst) >= 2) {
		boot_ff_disarm_locked(impl, "user_switch");
		return;
	}
	if (impl->stop_requested || impl->execution_paused ||
	    checkpoint_requested(impl) || impl->topology_exclusive)
		return;
	if (impl->active_executors > 0 || impl->runnable_threads > 0 ||
	    impl->sched_bql_waiters > 0 || impl->sched_waking_waiters > 0 ||
	    impl->sched_external_busy > 0)
		return;
	if (impl->external_host_busy &&
	    impl->external_host_busy(impl->boot_clock_user))
		return;

	int found = 0;
	uint64_t earliest = UINT64_MAX;
	for (arm32_linux_thread_t *t = impl->threads; t; t = t->next) {
		if (t->pooled || t->done ||
		    t->timed_wait_kind == ARM32_TIMED_WAIT_NONE)
			continue;
		if (!found || t->timed_wait_deadline_ns < earliest) {
			earliest = t->timed_wait_deadline_ns;
			found = 1;
		}
	}
	if (!found)
		return;

	uint64_t now_clock = guest_clock_host_nanoseconds(impl);
	uint64_t delta_ns = earliest > now_clock ? earliest - now_clock : 0u;
	if (impl->startup_complete_probe &&
	    atomic_load_explicit(
		    &impl->boot_startup_root_completed, memory_order_acquire)) {
		uint64_t now_mono = guest_monotonic_nanoseconds(impl);
		uint64_t after_mono = delta_ns > UINT64_MAX - now_mono
			? UINT64_MAX : now_mono + delta_ns;
		if (!impl->boot_ff_last_startup_check_guest_ns ||
		    now_mono < impl->boot_ff_last_startup_check_guest_ns ||
		    after_mono - impl->boot_ff_last_startup_check_guest_ns >= UINT64_C(20000000)) {
			kiki_cpu_t *probe_cpu = (self_thread && self_thread->cpu)
				? self_thread->cpu
				: (impl->main_thread ? impl->main_thread->cpu : NULL);
			if (probe_cpu) {
				impl->boot_ff_last_startup_check_guest_ns = now_mono;
				int probe = impl->startup_complete_probe(
					impl->startup_user, startup_read, probe_cpu);
				if (probe != 0) {
					boot_ff_disarm_locked(
						impl,
						probe > 0 ? "startup_complete" : "startup_probe_invalid");
					return;
				}
				/* Host time elapsed during the probe; resample before
				 * committing the delta and running the wake sweep. */
				now_clock = guest_clock_host_nanoseconds(impl);
				delta_ns = earliest > now_clock ? earliest - now_clock : 0u;
			}
		}
	}
	if (delta_ns > 0) {
		int claimed_commit = 0;
		if (impl->boot_ff_external_disarm) {
			int expected = 0;
			if (!atomic_compare_exchange_strong_explicit(
				    impl->boot_ff_external_disarm, &expected, 1,
				    memory_order_seq_cst, memory_order_seq_cst)) {
				boot_ff_disarm_locked(impl, "user_switch");
				return;
			}
			claimed_commit = 1;
		}
		uint64_t cur_offset = atomic_load_explicit(
			&impl->boot_clock_offset_ns, memory_order_relaxed);
		if (cur_offset >= impl->boot_ff_max_offset_ns ||
		    delta_ns > impl->boot_ff_max_offset_ns - cur_offset) {
			if (claimed_commit) {
				int expected = 1;
				(void)atomic_compare_exchange_strong_explicit(
					impl->boot_ff_external_disarm, &expected, 0,
					memory_order_seq_cst, memory_order_seq_cst);
			}
			boot_ff_disarm_locked(impl, "max_offset");
			return;
		}
		uint64_t new_offset = cur_offset + delta_ns;
		atomic_fetch_add(&impl->pause_seq, 1u);
		atomic_store_explicit(&impl->boot_clock_offset_ns,
			new_offset, memory_order_release);
		atomic_fetch_add(&impl->pause_seq, 1u);
		impl->boot_ff_jumps++;
		if (impl->boot_clock_advance_notify)
			impl->boot_clock_advance_notify(impl->boot_clock_user, delta_ns);
		if (claimed_commit) {
			int expected = 1;
			if (!atomic_compare_exchange_strong_explicit(
				    impl->boot_ff_external_disarm, &expected, 0,
				    memory_order_seq_cst, memory_order_seq_cst))
				boot_ff_disarm_locked(impl, "user_switch");
		}
		if (new_offset >= impl->boot_ff_max_offset_ns)
			boot_ff_disarm_locked(impl, "max_offset");
	}
	uint64_t target_clock = now_clock > UINT64_MAX - delta_ns
		? UINT64_MAX : now_clock + delta_ns;
	int wake_timer = 0;
	for (arm32_linux_thread_t *t = impl->threads; t; t = t->next) {
		if (t->pooled || t->done ||
		    t->timed_wait_kind == ARM32_TIMED_WAIT_NONE)
			continue;
		if (t->timed_wait_deadline_ns > target_clock)
			continue;
		if (t == self_thread) {
			if (t->timed_wait_kind == ARM32_TIMED_WAIT_FUTEX ||
			    t->timed_wait_kind == ARM32_TIMED_WAIT_UART)
				mark_thread_waking_locked(impl, t);
			continue;
		}
		mark_thread_waking_locked(impl, t);
		switch (t->timed_wait_kind) {
		case ARM32_TIMED_WAIT_STATE_COND:
			if (t->timed_wait_cond) {
				if (t->timed_wait_cond == &impl->io_ready_cond)
					host_cond_broadcast(t->timed_wait_cond);
				else
					host_cond_signal(t->timed_wait_cond);
			}
			break;
		case ARM32_TIMED_WAIT_TIMER:
			wake_timer = 1;
			break;
		case ARM32_TIMED_WAIT_FUTEX:
			if (wakes) wakes->wake_futex = 1;
			break;
		case ARM32_TIMED_WAIT_UART:
			if (wakes) wakes->wake_uart = 1;
			break;
		default:
			break;
		}
	}
	if (wake_timer)
		signal_timer_state_locked(impl);
}

static void boot_clock_flush_external_wakes(
	arm32_linux_impl_t *impl, const arm32_boot_ff_wakes_t *wakes)
{
	if (!impl || !wakes)
		return;
	if (wakes->wake_futex && impl->futex_sync_initialized) {
		host_mutex_lock(&impl->futex_lock);
		guest_futex_broadcast_timed_locked(&impl->futex_table);
		host_mutex_unlock(&impl->futex_lock);
	}
	if (wakes->wake_uart && impl->uart_sync_initialized) {
		host_mutex_lock(&impl->uart_lock);
		signal_uart_ready_locked(impl);
		host_mutex_unlock(&impl->uart_lock);
	}
}

static void boot_profile_account_locked(arm32_linux_impl_t *impl, uint64_t now_ns)
{
	arm32_boot_profile_t *bp = impl->boot_profile;
	if (!bp || !bp->start_ns || bp->end_ns)
		return;
	if (!bp->last_state_ns) {
		bp->last_state_ns = now_ns;
		return;
	}
	if (now_ns <= bp->last_state_ns)
		return;
	uint64_t dt = now_ns - bp->last_state_ns;
	bp->last_state_ns = now_ns;
	if (impl->runnable_threads > 0 || impl->sched_bql_waiters > 0 ||
	    impl->sched_waking_waiters > 0) {
		bp->any_runnable_ns += dt;
		if (impl->runnable_threads > 0)
			bp->runnable_exec_ns += dt;
		else if (impl->sched_bql_waiters > 0)
			bp->runnable_bql_ns += dt;
		else
			bp->runnable_waking_ns += dt;
		return;
	}
	bp->all_blocked_any_ns += dt;
	if (impl->sched_external_busy > 0) {
		bp->all_blocked_ext_busy_ns += dt;
	} else if (bp->finite_waiters > 0) {
		bp->all_blocked_finite_no_ext_incl_audio_ns += dt;
		if (!bp->audio_pcm_started)
			bp->all_blocked_finite_no_ext_no_audio_ns += dt;
	} else {
		bp->all_blocked_indef_only_ns += dt;
	}
}

static uint64_t boot_profile_wait_enter(
	arm32_linux_impl_t *impl, int is_finite, int is_external)
{
	if (!impl)
		return 0u;
	arm32_boot_profile_t *bp = impl->boot_profile;
	if (!bp &&
	    (!is_external ||
	     !atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed)))
		return 0u;
	host_mutex_lock(&impl->state_lock);
	uint64_t now = bp ? monotonic_nanoseconds() : 1u;
	if (!now) now = 1u;
	if (bp) {
		boot_profile_account_locked(impl, now);
		if (is_finite) bp->finite_waiters++;
	}
	if (is_external) impl->sched_external_busy++;
	host_mutex_unlock(&impl->state_lock);
	return now;
}

static void boot_profile_wait_exit(
	arm32_linux_impl_t *impl, arm32_linux_thread_t *thread,
	uint32_t kind, uint32_t pc, uint64_t started_ns,
	int is_finite, int is_external, int mark_waking)
{
	if (!impl || !started_ns)
		return;
	arm32_boot_profile_t *bp = impl->boot_profile;
	host_mutex_lock(&impl->state_lock);
	uint64_t now = bp ? monotonic_nanoseconds() : 0u;
	if (bp) {
		boot_profile_account_locked(impl, now);
		if (is_finite && bp->finite_waiters) bp->finite_waiters--;
	}
	if (is_external && impl->sched_external_busy) impl->sched_external_busy--;
	if (mark_waking)
		mark_thread_waking_locked(impl, thread);
	if (bp) {
		uint64_t elapsed_ns = now >= started_ns ? now - started_ns : 0u;
		if (kind < ARM32_BOOT_WAIT_KIND_COUNT) {
			bp->wait_count[kind]++;
			bp->wait_ns[kind] += elapsed_ns;
			if (pc) {
				int found = 0;
				for (uint32_t i = 0; i < bp->wait_bucket_count; i++) {
					if (bp->wait_buckets[i].pc == pc &&
					    bp->wait_buckets[i].kind == kind) {
						bp->wait_buckets[i].count++;
						bp->wait_buckets[i].total_ns += elapsed_ns;
						if (elapsed_ns > bp->wait_buckets[i].max_ns)
							bp->wait_buckets[i].max_ns = elapsed_ns;
						found = 1;
						break;
					}
				}
				if (!found && bp->wait_bucket_count < ARM32_BOOT_WAIT_BUCKETS) {
					arm32_boot_wait_bucket_t *b =
						&bp->wait_buckets[bp->wait_bucket_count++];
					b->pc = pc;
					b->kind = kind;
					b->count = 1;
					b->total_ns = elapsed_ns;
					b->max_ns = elapsed_ns;
				}
			}
		}
	}
	host_mutex_unlock(&impl->state_lock);
}

static void boot_profile_freeze(arm32_linux_impl_t *impl)
{
	arm32_boot_profile_t *bp = impl ? impl->boot_profile : NULL;
	if (!bp)
		return;
	host_mutex_lock(&impl->state_lock);
	if (bp->start_ns && !bp->end_ns) {
		uint64_t now = monotonic_nanoseconds();
		boot_profile_account_locked(impl, now);
		bp->end_ns = now;
	}
	host_mutex_unlock(&impl->state_lock);
}

static uint64_t measure_stack_depth_bytes(
	const uint8_t *host, uint32_t size, const uint8_t *protections,
	const uint8_t *present)
{
	if (!host || !size)
		return 0u;
	uint32_t page_count = size / ARM32_PAGE_SIZE;
	for (uint32_t page = 0; page < page_count; page++) {
		if (present && !present[page])
			continue;
		if (protections && protections[page] == 0u)
			continue;
		const uint64_t *words =
			(const uint64_t *)(host + (size_t)page * ARM32_PAGE_SIZE);
		size_t word_count = ARM32_PAGE_SIZE / sizeof(uint64_t);
		for (size_t w = 0; w < word_count; w++) {
			if (words[w] != 0u) {
				uint64_t lowest =
					(uint64_t)page * ARM32_PAGE_SIZE +
					(uint64_t)w * sizeof(uint64_t);
				return (uint64_t)size - lowest;
			}
		}
	}
	return 0u;
}

static void boot_profile_dump(arm32_linux_impl_t *impl)
{
	arm32_boot_profile_t *bp = impl->boot_profile;
	if (!bp || !bp->start_ns || bp->dumped)
		return;
	bp->dumped = 1;
	static const char *const wait_names[ARM32_BOOT_WAIT_KIND_COUNT] = {
		"nanosleep", "futex_timed", "futex_indef", "io_timed",
		"io_indef", "timer", "uart", "spi_handoff",
		"gl_submit", "video_io", "host_svc",
	};
	host_mutex_lock(&impl->state_lock);
	uint64_t end_ns = bp->end_ns ? bp->end_ns : monotonic_nanoseconds();
	if (!bp->end_ns) {
		boot_profile_account_locked(impl, end_ns);
		bp->end_ns = end_ns;
	}
	uint64_t wall_us = end_ns >= bp->start_ns
		? (end_ns - bp->start_ns) / UINT64_C(1000) : 0u;
	uint64_t brk_peak_bytes = bp->brk_peak > impl->brk_base
		? (uint64_t)(bp->brk_peak - impl->brk_base) : 0u;
	uint64_t hook_hits = atomic_load_explicit(
		&bp->startup_hook_hits, memory_order_relaxed);
	uint64_t spi_count = bp->wait_count[ARM32_BOOT_WAIT_SPI];
	uint64_t spi_ns = bp->wait_ns[ARM32_BOOT_WAIT_SPI];
	fprintf(stderr,
	        "[boot-profile-occ] wall_ms=%.2f runnable_ms=%.2f all_blocked_ms=%.2f "
	        "idle_finite_pre_audio_ms=%.2f idle_finite_incl_audio_ms=%.2f "
	        "blocked_ext_ms=%.2f blocked_indef_only_ms=%.2f "
	        "threads_hw_run=%u threads_hw_wait=%u\n",
	        (double)wall_us / 1000.0,
	        (double)bp->any_runnable_ns / 1e6,
	        (double)bp->all_blocked_any_ns / 1e6,
	        (double)bp->all_blocked_finite_no_ext_no_audio_ns / 1e6,
	        (double)bp->all_blocked_finite_no_ext_incl_audio_ns / 1e6,
	        (double)bp->all_blocked_ext_busy_ns / 1e6,
	        (double)bp->all_blocked_indef_only_ns / 1e6,
	        impl->runnable_high_water,
	        impl->waiting_high_water);
	(void)kiki_run_log_printf("boot_profile.log",
	        "[boot-profile-occ] wall_ms=%.2f runnable_ms=%.2f all_blocked_ms=%.2f "
	        "idle_finite_pre_audio_ms=%.2f idle_finite_incl_audio_ms=%.2f "
	        "blocked_ext_ms=%.2f blocked_indef_only_ms=%.2f "
	        "threads_hw_run=%u threads_hw_wait=%u\n",
	        (double)wall_us / 1000.0,
	        (double)bp->any_runnable_ns / 1e6,
	        (double)bp->all_blocked_any_ns / 1e6,
	        (double)bp->all_blocked_finite_no_ext_no_audio_ns / 1e6,
	        (double)bp->all_blocked_finite_no_ext_incl_audio_ns / 1e6,
	        (double)bp->all_blocked_ext_busy_ns / 1e6,
	        (double)bp->all_blocked_indef_only_ns / 1e6,
	        impl->runnable_high_water,
	        impl->waiting_high_water);
	(void)kiki_run_log_printf("boot_profile.log",
	        "[boot-profile-milestones] first_open_ms=%.2f first_so_ms=%.2f "
	        "first_gl_open_ms=%.2f first_gl_submit_ms=%.2f "
	        "first_video_ms=%.2f first_audio_pcm_ms=%.2f first_nz_audio_ms=%.2f "
	        "audio_writes=%llu(nz=%llu) last_enotdir_ms=%.2f\n",
	        (double)bp->first_open_us / 1000.0,
	        (double)bp->first_so_open_us / 1000.0,
	        (double)bp->first_gl_open_us / 1000.0,
	        (double)bp->first_gl_submit_us / 1000.0,
	        (double)bp->first_video_write_us / 1000.0,
	        (double)bp->first_audio_pcm_us / 1000.0,
	        (double)bp->first_nonzero_audio_pcm_us / 1000.0,
	        (unsigned long long)bp->audio_pcm_writes,
	        (unsigned long long)bp->audio_pcm_nonzero_writes,
	        (double)bp->last_enotdir_us / 1000.0);
	(void)kiki_run_log_printf("boot_profile.log",
	        "[boot-profile-io] open_calls=%llu open_ms=%.2f "
	        "enotdir_count=%llu enotdir_resolve_ms=%.2f enotdir_log_ms=%.2f "
	        "enoent_count=%llu enoent_ms=%.2f "
	        "fill_maps=%llu fill_mb=%.2f fill_zero_ms=%.2f fill_read_ms=%.2f "
	        "read_calls=%llu read_mb=%.2f read_ms=%.2f\n",
	        (unsigned long long)bp->open_calls,
	        (double)bp->open_ns / 1e6,
	        (unsigned long long)bp->enotdir_count,
	        (double)bp->enotdir_resolve_ns / 1e6,
	        (double)bp->enotdir_log_ns / 1e6,
	        (unsigned long long)bp->enoent_count,
	        (double)bp->enoent_ns / 1e6,
	        (unsigned long long)bp->fill_mapping_count,
	        (double)bp->fill_mapping_bytes / (1024.0 * 1024.0),
	        (double)bp->fill_mapping_zero_ns / 1e6,
	        (double)bp->fill_mapping_read_ns / 1e6,
	        (unsigned long long)bp->read_calls,
	        (double)bp->read_bytes / (1024.0 * 1024.0),
	        (double)bp->read_ns / 1e6);
	uint64_t main_stack_peak_bytes = 0u;
	uint64_t worker_stack_peak_bytes = bp->worker_stack_peak_bytes;
	uint64_t worker_stack_sampled = bp->worker_stack_sampled_count;
	for (size_t i = 0; i < impl->fixed_region_count; i++) {
		const arm32_fixed_region_t *fixed = &impl->fixed_regions[i];
		if (fixed->region.memory && fixed->region.memory->host &&
		    fixed->region.memory->base == ARM32_PROCESS_STACK_BASE) {
			main_stack_peak_bytes = measure_stack_depth_bytes(
				(const uint8_t *)fixed->region.memory->host,
				(uint32_t)fixed->region.memory->size,
				fixed->page_protections, NULL);
			break;
		}
	}
	for (int i = 0; i < ARM32_LINUX_MAP_MAX; i++) {
		const arm32_mapping_t *m = &impl->mappings[i];
		if (!m->active || !m->is_stack || !m->memory.host)
			continue;
		uint64_t depth = measure_stack_depth_bytes(
			(const uint8_t *)m->memory.host, m->size,
			m->page_protections, m->page_present);
		worker_stack_sampled++;
		if (depth > worker_stack_peak_bytes)
			worker_stack_peak_bytes = depth;
	}
	(void)kiki_run_log_printf("boot_profile.log",
	        "[boot-profile-mem] brk_calls=%llu brk_peak_mb=%.2f "
	        "mmap_anon=%llu(%.2fMB) mmap_file=%llu(%.2fMB) mmap_view=%llu(%.2fMB) "
	        "stacks=%llu(%.2fMB) main_stk_kb=%.1f worker_stk_max_kb=%.1f(n=%llu) "
	        "spi_handoffs=%llu(%.2fms) "
	        "agent_defers=%llu(park=%llu,to=%llu) startup_hooks=%llu\n",
	        (unsigned long long)bp->brk_calls,
	        (double)brk_peak_bytes / (1024.0 * 1024.0),
	        (unsigned long long)bp->mmap_anon_count,
	        (double)bp->mmap_anon_bytes / (1024.0 * 1024.0),
	        (unsigned long long)bp->mmap_file_count,
	        (double)bp->mmap_file_bytes / (1024.0 * 1024.0),
	        (unsigned long long)bp->mmap_file_view_count,
	        (double)bp->mmap_file_view_bytes / (1024.0 * 1024.0),
	        (unsigned long long)bp->stack_mapping_count,
	        (double)bp->stack_mapping_bytes / (1024.0 * 1024.0),
	        (double)main_stack_peak_bytes / 1024.0,
	        (double)worker_stack_peak_bytes / 1024.0,
	        (unsigned long long)worker_stack_sampled,
	        (unsigned long long)spi_count,
	        (double)spi_ns / 1e6,
	        (unsigned long long)bp->agent_defer_count,
	        (unsigned long long)bp->agent_defer_park,
	        (unsigned long long)bp->agent_defer_timeout,
	        (unsigned long long)hook_hits);
	(void)kiki_run_log_printf("boot_profile.log",
	        "[boot-profile-ff] enabled=%d jumps=%llu offset_ms=%.2f disarm_reason=%s "
	        "exec_ms=%.2f bql_ms=%.2f waking_ms=%.2f fsync=%llu(%.2fms)\n",
	        impl->boot_ff_enabled,
	        (unsigned long long)impl->boot_ff_jumps,
	        (double)atomic_load_explicit(
		        &impl->boot_clock_offset_ns, memory_order_relaxed) / 1e6,
	        impl->boot_ff_disarm_reason ? impl->boot_ff_disarm_reason : "none",
	        (double)bp->runnable_exec_ns / 1e6,
	        (double)bp->runnable_bql_ns / 1e6,
	        (double)bp->runnable_waking_ns / 1e6,
	        (unsigned long long)bp->fsync_calls,
	        (double)bp->fsync_ns / 1e6);
	for (uint32_t k = 0; k < ARM32_BOOT_WAIT_KIND_COUNT; k++) {
		if (!bp->wait_count[k])
			continue;
		(void)kiki_run_log_printf("boot_profile.log",
		        "[boot-profile-wait] kind=%s count=%llu total_ms=%.2f\n",
		        wait_names[k],
		        (unsigned long long)bp->wait_count[k],
		        (double)bp->wait_ns[k] / 1e6);
	}
	for (uint32_t i = 0; i < bp->wait_bucket_count; i++) {
		const arm32_boot_wait_bucket_t *b = &bp->wait_buckets[i];
		if (b->total_ns < UINT64_C(5000000))
			continue;
		(void)kiki_run_log_printf("boot_profile.log",
		        "[boot-profile-pc] kind=%s pc=0x%08x count=%llu total_ms=%.2f max_ms=%.2f\n",
		        wait_names[b->kind], b->pc,
		        (unsigned long long)b->count,
		        (double)b->total_ns / 1e6,
		        (double)b->max_ns / 1e6);
	}
	fflush(stderr);
	fprintf(stderr,
	        "[boot-profile-milestones] first_open_ms=%.2f first_so_ms=%.2f "
	        "first_gl_open_ms=%.2f first_gl_submit_ms=%.2f "
	        "first_video_ms=%.2f first_audio_pcm_ms=%.2f last_enotdir_ms=%.2f\n",
	        (double)bp->first_open_us / 1000.0,
	        (double)bp->first_so_open_us / 1000.0,
	        (double)bp->first_gl_open_us / 1000.0,
	        (double)bp->first_gl_submit_us / 1000.0,
	        (double)bp->first_video_write_us / 1000.0,
	        (double)bp->first_audio_pcm_us / 1000.0,
	        (double)bp->last_enotdir_us / 1000.0);
	fprintf(stderr,
	        "[boot-profile-io] open_calls=%llu open_ms=%.2f "
	        "enotdir_count=%llu enotdir_resolve_ms=%.2f enotdir_log_ms=%.2f "
	        "enoent_count=%llu enoent_ms=%.2f "
	        "fill_maps=%llu fill_mb=%.2f fill_zero_ms=%.2f fill_read_ms=%.2f "
	        "read_calls=%llu read_mb=%.2f read_ms=%.2f\n",
	        (unsigned long long)bp->open_calls,
	        (double)bp->open_ns / 1e6,
	        (unsigned long long)bp->enotdir_count,
	        (double)bp->enotdir_resolve_ns / 1e6,
	        (double)bp->enotdir_log_ns / 1e6,
	        (unsigned long long)bp->enoent_count,
	        (double)bp->enoent_ns / 1e6,
	        (unsigned long long)bp->fill_mapping_count,
	        (double)bp->fill_mapping_bytes / (1024.0 * 1024.0),
	        (double)bp->fill_mapping_zero_ns / 1e6,
	        (double)bp->fill_mapping_read_ns / 1e6,
	        (unsigned long long)bp->read_calls,
	        (double)bp->read_bytes / (1024.0 * 1024.0),
	        (double)bp->read_ns / 1e6);
	fprintf(stderr,
	        "[boot-profile-mem] brk_calls=%llu brk_peak_mb=%.2f "
	        "mmap_anon=%llu(%.2fMB) mmap_file=%llu(%.2fMB) mmap_view=%llu(%.2fMB) "
	        "stacks=%llu(%.2fMB) spi_handoffs=%llu(%.2fms) "
	        "agent_defers=%llu(park=%llu,to=%llu) startup_hooks=%llu\n",
	        (unsigned long long)bp->brk_calls,
	        (double)brk_peak_bytes / (1024.0 * 1024.0),
	        (unsigned long long)bp->mmap_anon_count,
	        (double)bp->mmap_anon_bytes / (1024.0 * 1024.0),
	        (unsigned long long)bp->mmap_file_count,
	        (double)bp->mmap_file_bytes / (1024.0 * 1024.0),
	        (unsigned long long)bp->mmap_file_view_count,
	        (double)bp->mmap_file_view_bytes / (1024.0 * 1024.0),
	        (unsigned long long)bp->stack_mapping_count,
	        (double)bp->stack_mapping_bytes / (1024.0 * 1024.0),
	        (unsigned long long)spi_count,
	        (double)spi_ns / 1e6,
	        (unsigned long long)bp->agent_defer_count,
	        (unsigned long long)bp->agent_defer_park,
	        (unsigned long long)bp->agent_defer_timeout,
	        (unsigned long long)hook_hits);
	fprintf(stderr,
	        "[boot-profile-ff] enabled=%d jumps=%llu offset_ms=%.2f disarm_reason=%s "
	        "exec_ms=%.2f bql_ms=%.2f waking_ms=%.2f fsync=%llu(%.2fms)\n",
	        impl->boot_ff_enabled,
	        (unsigned long long)impl->boot_ff_jumps,
	        (double)atomic_load_explicit(
		        &impl->boot_clock_offset_ns, memory_order_relaxed) / 1e6,
	        impl->boot_ff_disarm_reason ? impl->boot_ff_disarm_reason : "none",
	        (double)bp->runnable_exec_ns / 1e6,
	        (double)bp->runnable_bql_ns / 1e6,
	        (double)bp->runnable_waking_ns / 1e6,
	        (unsigned long long)bp->fsync_calls,
	        (double)bp->fsync_ns / 1e6);
	for (uint32_t k = 0; k < ARM32_BOOT_WAIT_KIND_COUNT; k++) {
		if (!bp->wait_count[k])
			continue;
		fprintf(stderr, "[boot-profile-wait] kind=%s count=%llu total_ms=%.2f\n",
		        wait_names[k],
		        (unsigned long long)bp->wait_count[k],
		        (double)bp->wait_ns[k] / 1e6);
	}
	for (uint32_t i = 0; i < bp->wait_bucket_count; i++) {
		const arm32_boot_wait_bucket_t *b = &bp->wait_buckets[i];
		if (b->total_ns < UINT64_C(5000000))
			continue;
		fprintf(stderr,
		        "[boot-profile-pc] kind=%s pc=0x%08x count=%llu total_ms=%.2f max_ms=%.2f\n",
		        wait_names[b->kind], b->pc,
		        (unsigned long long)b->count,
		        (double)b->total_ns / 1e6,
		        (double)b->max_ns / 1e6);
	}
	fflush(stderr);
	host_mutex_unlock(&impl->state_lock);
}

static void set_thread_state_locked(
	arm32_linux_thread_t *thread, uint32_t state, uint32_t wait_reason)
{
	arm32_linux_impl_t *impl = thread->process;
	if (impl->boot_profile)
		boot_profile_account_locked(impl, monotonic_nanoseconds());
	if (thread->boot_waking &&
	    (state != ARM32_LINUX_THREAD_WAITING ||
	     wait_reason == ARM32_LINUX_THREAD_WAIT_BQL)) {
		thread->boot_waking = 0;
		if (impl->sched_waking_waiters)
			impl->sched_waking_waiters--;
	}
	if (thread->diagnostic_state == ARM32_LINUX_THREAD_WAITING &&
	    thread->diagnostic_wait_reason == ARM32_LINUX_THREAD_WAIT_BQL &&
	    impl->sched_bql_waiters)
		impl->sched_bql_waiters--;
	if (state == ARM32_LINUX_THREAD_WAITING &&
	    wait_reason == ARM32_LINUX_THREAD_WAIT_BQL)
		impl->sched_bql_waiters++;
	if (thread->diagnostic_state != state) {
		switch (thread->diagnostic_state) {
		case ARM32_LINUX_THREAD_RUNNABLE:
			if (impl->runnable_threads) impl->runnable_threads--;
			break;
		case ARM32_LINUX_THREAD_WAITING:
			if (impl->waiting_threads) impl->waiting_threads--;
			break;
		case ARM32_LINUX_THREAD_DONE:
			if (impl->done_threads) impl->done_threads--;
			break;
		default: break;
		}
		switch (state) {
		case ARM32_LINUX_THREAD_RUNNABLE:
			impl->runnable_threads++;
			if (impl->runnable_threads > impl->runnable_high_water)
				impl->runnable_high_water = impl->runnable_threads;
			break;
		case ARM32_LINUX_THREAD_WAITING:
			impl->waiting_threads++;
			if (impl->waiting_threads > impl->waiting_high_water)
				impl->waiting_high_water = impl->waiting_threads;
			break;
		case ARM32_LINUX_THREAD_DONE:
			impl->done_threads++;
			if (impl->done_threads > impl->done_high_water)
				impl->done_high_water = impl->done_threads;
			break;
		default: break;
		}
		thread->diagnostic_state = state;
	}
	thread->diagnostic_wait_reason = wait_reason;
}

static void thread_begin_bql_wait(arm32_linux_thread_t *thread)
{
	arm32_linux_impl_t *impl = thread->process;
	uint64_t now = monotonic_nanoseconds();
	host_mutex_lock(&impl->state_lock);
	thread->bql_wait_started_ns = now;
	set_thread_state_locked(
		thread, ARM32_LINUX_THREAD_WAITING,
		ARM32_LINUX_THREAD_WAIT_BQL);
	host_mutex_unlock(&impl->state_lock);
}

static void thread_acquired_bql(arm32_linux_thread_t *thread)
{
	arm32_linux_impl_t *impl = thread->process;
	uint64_t now = monotonic_nanoseconds();
	host_mutex_lock(&impl->state_lock);
	if (thread->bql_wait_started_ns) {
		uint64_t waited = now - thread->bql_wait_started_ns;
		thread->bql_wait_total_ns += waited;
		if (waited > thread->bql_wait_max_ns)
			thread->bql_wait_max_ns = waited;
		thread->bql_wait_started_ns = 0;
	}
	set_thread_state_locked(
		thread, ARM32_LINUX_THREAD_RUNNABLE,
		ARM32_LINUX_THREAD_WAIT_NONE);
	host_mutex_unlock(&impl->state_lock);
}

static void thread_account_bql_wait(
	arm32_linux_thread_t *thread, uint64_t started_ns)
{
	if (!thread) return;
	arm32_linux_impl_t *impl = thread->process;
	uint64_t now = monotonic_nanoseconds();
	uint64_t waited = now - started_ns;
	host_mutex_lock(&impl->state_lock);
	thread->bql_wait_total_ns += waited;
	if (waited > thread->bql_wait_max_ns)
		thread->bql_wait_max_ns = waited;
	host_mutex_unlock(&impl->state_lock);
}

/* CRITICAL_SECTION has no fairness guarantee. In the serial ARM fallback, a
 * tight guest loop can release and immediately retake the BQL for thousands
 * of slices while peers remain blocked in EnterCriticalSection. Give a known
 * waiting peer one bounded scheduling quantum after a slice; idle one-engine
 * execution remains on the zero-delay yield path. */
static int bql_waiter_pending(
	arm32_linux_impl_t *impl, const arm32_linux_thread_t *current)
{
	int pending = 0;
	host_mutex_lock(&impl->state_lock);
	for (const arm32_linux_thread_t *thread = impl->threads;
	     thread; thread = thread->next) {
		if (thread != current && !thread->done &&
		    thread->diagnostic_state == ARM32_LINUX_THREAD_WAITING &&
		    thread->diagnostic_wait_reason == ARM32_LINUX_THREAD_WAIT_BQL) {
			pending = 1;
			break;
		}
	}
	host_mutex_unlock(&impl->state_lock);
	return pending;
}

static void thread_begin_explicit_wait(
	arm32_linux_thread_t *thread, uint32_t wait_reason)
{
	if (!thread) return;
	arm32_linux_impl_t *impl = thread->process;
	host_mutex_lock(&impl->state_lock);
	set_thread_state_locked(
		thread, ARM32_LINUX_THREAD_WAITING, wait_reason);
	host_mutex_unlock(&impl->state_lock);
}

static void thread_end_explicit_wait(arm32_linux_thread_t *thread)
{
	if (!thread) return;
	arm32_linux_impl_t *impl = thread->process;
	host_mutex_lock(&impl->state_lock);
	set_thread_state_locked(
		thread, ARM32_LINUX_THREAD_RUNNABLE,
		ARM32_LINUX_THREAD_WAIT_NONE);
	host_mutex_unlock(&impl->state_lock);
}

/* Reacquire as a BQL waiter so a tight sibling cannot immediately retake
 * Windows' non-fair CRITICAL_SECTION after a blocking host operation. */
static void reacquire_guest_execution_after_explicit_wait(
	arm32_linux_impl_t *impl, arm32_linux_thread_t *thread,
	kiki_cpu_t *saved_cpu)
{
	thread_begin_bql_wait(thread);
	resume_guest_execution(impl, thread, __func__);
	thread_acquired_bql(thread);
	impl->dispatch_cpu = saved_cpu;
	impl->dispatch_thread = thread;
}

static arm32_io_snapshot_t snapshot_io_generations(const arm32_linux_impl_t *impl)
{
	arm32_io_snapshot_t snap;
	snap.global = atomic_load_explicit(
		(atomic_uint_least64_t *)&impl->io_global_generation,
		memory_order_acquire);
	for (unsigned i = 0; i < (unsigned)FD_TYPE_COUNT; ++i) {
		snap.by_type[i] = atomic_load_explicit(
			(atomic_uint_least32_t *)&impl->io_type_generation[i],
			memory_order_acquire);
	}
	return snap;
}

static int io_snapshot_changed_locked(
	const arm32_linux_impl_t *impl, const arm32_io_snapshot_t *snap,
	uint32_t wait_mask)
{
	if (atomic_load_explicit(
		    (atomic_uint_least64_t *)&impl->io_global_generation,
		    memory_order_relaxed) != snap->global)
		return 1;
	uint32_t bits = wait_mask;
	while (bits) {
		unsigned bit = 0u;
		uint32_t lsb = bits & (0u - bits);
		while ((lsb >> bit) > 1u)
			bit++;
		if (bit < (unsigned)FD_TYPE_COUNT &&
		    atomic_load_explicit(
			    (atomic_uint_least32_t *)&impl->io_type_generation[bit],
			    memory_order_relaxed) != snap->by_type[bit])
			return 1;
		bits &= bits - 1u;
	}
	return 0;
}

static void signal_io_state_mask_locked(arm32_linux_impl_t *impl, uint32_t mask)
{
	int track_waking =
		atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed) ||
		impl->boot_profile != NULL;
	if (mask == ARM32_IO_MASK_ALL) {
		uint64_t next = atomic_load_explicit(
			&impl->io_global_generation, memory_order_relaxed) + 1u;
		atomic_store_explicit(
			&impl->io_global_generation, next, memory_order_release);
		for (arm32_io_waiter_t *w = impl->io_waiter_head; w; w = w->next) {
			w->woken = 1;
			if (track_waking && w->thread)
				mark_thread_waking_locked(impl, w->thread);
			if (w->cond == &impl->io_ready_cond)
				host_cond_broadcast(w->cond);
			else
				host_cond_signal(w->cond);
		}
		return;
	}
	uint32_t bits = mask;
	while (bits) {
		unsigned bit = 0u;
		uint32_t lsb = bits & (0u - bits);
		while ((lsb >> bit) > 1u)
			bit++;
		if (bit < (unsigned)FD_TYPE_COUNT) {
			uint32_t next = atomic_load_explicit(
				&impl->io_type_generation[bit], memory_order_relaxed) + 1u;
			atomic_store_explicit(
				&impl->io_type_generation[bit], next, memory_order_release);
		}
		bits &= bits - 1u;
	}
	if ((impl->io_waiter_mask & mask) == 0u)
		return;
	for (arm32_io_waiter_t *w = impl->io_waiter_head; w; w = w->next) {
		if ((w->mask & mask) != 0u && !w->woken) {
			w->woken = 1;
			if (track_waking && w->thread)
				mark_thread_waking_locked(impl, w->thread);
			if (w->cond == &impl->io_ready_cond)
				host_cond_broadcast(w->cond);
			else
				host_cond_signal(w->cond);
		}
	}
}

static void signal_io_state_locked(arm32_linux_impl_t *impl)
{
	signal_io_state_mask_locked(impl, ARM32_IO_MASK_ALL);
}

static void signal_io_state_mask(arm32_linux_impl_t *impl, uint32_t mask)
{
	host_mutex_lock(&impl->state_lock);
	signal_io_state_mask_locked(impl, mask);
	host_mutex_unlock(&impl->state_lock);
}

static void signal_io_state(arm32_linux_impl_t *impl)
{
	signal_io_state_mask(impl, ARM32_IO_MASK_ALL);
}

static void signal_timer_state_locked(arm32_linux_impl_t *impl)
{
	impl->timer_ready_generation++;
	if (impl->timer_waiters) {
		if (atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed) ||
		    impl->boot_profile) {
			for (arm32_linux_thread_t *t = impl->threads; t; t = t->next) {
				if (!t->pooled && !t->done &&
				    t->diagnostic_state == ARM32_LINUX_THREAD_WAITING &&
				    t->diagnostic_wait_reason == ARM32_LINUX_THREAD_WAIT_TIMER_SIGNAL)
					mark_thread_waking_locked(impl, t);
			}
		}
		host_cond_broadcast(&impl->timer_ready_cond);
	}
}

static void signal_timer_state(arm32_linux_impl_t *impl)
{
	host_mutex_lock(&impl->state_lock);
	signal_timer_state_locked(impl);
	host_mutex_unlock(&impl->state_lock);
}

static int wait_for_io_event(
	arm32_linux_impl_t *impl, uint32_t wait_reason, uint32_t wait_mask,
	const arm32_io_snapshot_t *observed_io, int has_deadline,
	uint64_t deadline_ms, int watch_agent_startup)
{
	kiki_cpu_t *sleeping_cpu = impl->dispatch_cpu;
	arm32_linux_thread_t *sleeping_thread = impl->dispatch_thread;
	uint64_t agent_deadline = watch_agent_startup && impl->agent_startup.owner_tid
		? impl->agent_startup.deadline_ms : 0u;
	if (agent_deadline && (!has_deadline || agent_deadline < deadline_ms)) {
		has_deadline = 1;
		deadline_ms = agent_deadline;
	}
	uint64_t deadline_clock_ns = has_deadline
		? guest_monotonic_ns_to_clock_ns(
			impl, deadline_ms > UINT64_MAX / UINT64_C(1000000)
				? UINT64_MAX : deadline_ms * UINT64_C(1000000))
		: 0u;
	host_cond_t *wait_cond = (sleeping_thread && sleeping_thread->io_cond_initialized)
		? &sleeping_thread->io_cond : &impl->io_ready_cond;
	arm32_io_waiter_t waiter = {wait_mask, 0, wait_cond, sleeping_thread, NULL};
	arm32_boot_ff_wakes_t wakes = {0, 0};
	host_mutex_lock(&impl->state_lock);
	uint64_t bp_wait_start = 0;
	if (impl->boot_profile) {
		bp_wait_start = monotonic_nanoseconds();
		boot_profile_account_locked(impl, bp_wait_start);
		if (has_deadline)
			impl->boot_profile->finite_waiters++;
	}
	int already_ready =
		io_snapshot_changed_locked(impl, observed_io, wait_mask) ||
		impl->stop_requested || checkpoint_requested(impl) ||
		(has_deadline && guest_monotonic_ms(impl) >= deadline_ms);
	if (sleeping_thread) {
		set_thread_state_locked(
			sleeping_thread, ARM32_LINUX_THREAD_WAITING, wait_reason);
		if (has_deadline && !already_ready) {
			sleeping_thread->timed_wait_kind = ARM32_TIMED_WAIT_STATE_COND;
			sleeping_thread->timed_wait_deadline_ns = deadline_clock_ns;
			sleeping_thread->timed_wait_cond = wait_cond;
		}
	}
	waiter.next = impl->io_waiter_head;
	impl->io_waiter_head = &waiter;
	impl->io_waiter_mask |= wait_mask;
	impl->io_waiters++;
	bql_unlock(impl);
	if (!already_ready && !waiter.woken) {
		boot_clock_maybe_advance_locked(impl, sleeping_thread, &wakes);
		if (wakes.wake_futex || wakes.wake_uart) {
			host_mutex_unlock(&impl->state_lock);
			boot_clock_flush_external_wakes(impl, &wakes);
			host_mutex_lock(&impl->state_lock);
		}
	}
	while (!waiter.woken &&
	       !io_snapshot_changed_locked(impl, observed_io, wait_mask) &&
	       !impl->stop_requested && !checkpoint_requested(impl)) {
		if (!has_deadline) {
			host_cond_wait(wait_cond, &impl->state_lock);
			continue;
		}
		uint64_t now = guest_monotonic_ms(impl);
		if (now >= deadline_ms)
			break;
		uint64_t remaining = deadline_ms - now;
		unsigned wait_ms = remaining > 60000u ? 60000u : (unsigned)remaining;
		if (!wait_ms)
			wait_ms = 1u;
		if (host_cond_timedwait(wait_cond, &impl->state_lock, wait_ms) &&
		    guest_monotonic_ms(impl) >= deadline_ms)
			break;
	}
	if (sleeping_thread) {
		sleeping_thread->timed_wait_kind = ARM32_TIMED_WAIT_NONE;
		sleeping_thread->timed_wait_deadline_ns = 0u;
		sleeping_thread->timed_wait_cond = NULL;
	}
	arm32_io_waiter_t **cursor = &impl->io_waiter_head;
	uint32_t new_mask = 0u;
	while (*cursor) {
		if (*cursor == &waiter) {
			*cursor = waiter.next;
			continue;
		}
		new_mask |= (*cursor)->mask;
		cursor = &(*cursor)->next;
	}
	impl->io_waiter_mask = new_mask;
	impl->io_waiters--;
	if (atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed) ||
	    impl->boot_profile)
		mark_thread_waking_locked(impl, sleeping_thread);
	if (bp_wait_start) {
		arm32_boot_profile_t *bp = impl->boot_profile;
		uint64_t bp_wait_end = monotonic_nanoseconds();
		boot_profile_account_locked(impl, bp_wait_end);
		if (has_deadline && bp->finite_waiters)
			bp->finite_waiters--;
		uint32_t kind = has_deadline ? ARM32_BOOT_WAIT_IO_TIMED : ARM32_BOOT_WAIT_IO_INDEF;
		uint32_t pc = sleeping_thread ? sleeping_thread->current_pc : 0u;
		uint64_t elapsed_ns = bp_wait_end >= bp_wait_start ? bp_wait_end - bp_wait_start : 0u;
		bp->wait_count[kind]++;
		bp->wait_ns[kind] += elapsed_ns;
		if (pc) {
			int found = 0;
			for (uint32_t i = 0; i < bp->wait_bucket_count; i++) {
				if (bp->wait_buckets[i].pc == pc && bp->wait_buckets[i].kind == kind) {
					bp->wait_buckets[i].count++;
					bp->wait_buckets[i].total_ns += elapsed_ns;
					if (elapsed_ns > bp->wait_buckets[i].max_ns)
						bp->wait_buckets[i].max_ns = elapsed_ns;
					found = 1;
					break;
				}
			}
			if (!found && bp->wait_bucket_count < ARM32_BOOT_WAIT_BUCKETS) {
				arm32_boot_wait_bucket_t *b = &bp->wait_buckets[bp->wait_bucket_count++];
				b->pc = pc; b->kind = kind; b->count = 1;
				b->total_ns = elapsed_ns; b->max_ns = elapsed_ns;
			}
		}
	}
	host_mutex_unlock(&impl->state_lock);
	resume_guest_execution(impl, sleeping_thread, __func__);
	impl->dispatch_cpu = sleeping_cpu;
	impl->dispatch_thread = sleeping_thread;
	thread_end_explicit_wait(sleeping_thread);
	return process_stopping(impl) || checkpoint_requested(impl);
}

static int fs_trace_enabled(void)
{
	return kiki_diagnostic_getenv("KIKI_ARM32_FS_TRACE") != NULL;
}

static int uart_trace_enabled(const arm32_linux_impl_t *impl)
{
	return impl ? impl->uart_trace_enabled
		: kiki_diagnostic_getenv("KIKI_ARM32_UART_TRACE") != NULL;
}

static int timer_trace_enabled(void)
{
	return kiki_diagnostic_getenv("KIKI_ARM32_TIMER_TRACE") != NULL;
}

static int checkpoint_trace_enabled(void)
{
	return kiki_diagnostic_getenv("KIKI_ARM32_CHECKPOINT_TRACE") != NULL;
}

static int conagent_trace_enabled(const arm32_linux_impl_t *impl)
{
	return impl ? impl->debug_logs : kiki_debug_logs_enabled();
}

static int guest_read(
	arm32_linux_impl_t *impl, uint32_t address, void *destination,
	size_t length);

static int exit_trace_enabled(void)
{
	return kiki_diagnostic_getenv("KIKI_ARM32_EXIT_TRACE") != NULL;
}

static void trace_exit(
	arm32_linux_impl_t *impl, arm32_linux_thread_t *thread,
	const char *operation, uint32_t status, uint32_t pc)
{
	if (!exit_trace_enabled() && !fs_trace_enabled() &&
	    !timer_trace_enabled())
		return;
	uint32_t lr = 0, sp = 0;
	uint32_t stack[4] = {0};
	(void)kiki_cpu_read_register(thread->cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 14}, &lr, sizeof(lr));
	(void)kiki_cpu_read_register(thread->cpu, (kiki_cpu_register_t){KIKI_CPU_SP, 0}, &sp, sizeof(sp));
	int stack_valid = sp &&
		guest_read(impl, sp, stack, sizeof(stack)) == 0;
	fprintf(stderr,
	        "[arm32-exit] %s tid=%u name=%s status=%u pc=%08x "
	        "lr=%08x sp=%08x stack=%s%08x,%08x,%08x,%08x cwd=%s\n",
	        operation, thread->tid, thread->name, status, pc, lr, sp,
	        stack_valid ? "" : "unreadable:", stack[0], stack[1],
	        stack[2], stack[3], impl->vfs.cwd);
}

/* First writer wins: an exit_group from any thread is the process-level cause,
 * and a later initial-thread exit(2) must not overwrite it. */
static void record_guest_exit_locked(
	arm32_linux_impl_t *impl, arm32_linux_thread_t *thread,
	uint32_t syscall_number, uint32_t status, uint32_t pc)
{
	if (impl->stopped_guest_exit)
		return;
	impl->stopped_guest_exit = 1;
	impl->guest_exit_syscall = syscall_number;
	impl->guest_exit_status = status;
	impl->guest_exit_tid = thread ? thread->tid : 0;
	impl->guest_exit_pc = pc;
}

/* This opt-in trace never drains while guest workers run. Events may arrive
 * under the BQL or futex lock; the trace mutex never acquires either lock.
 * Store scalar identities, not thread pointers, because workers are reaped
 * before the retained window is dumped at kernel destruction. */
static void dependency_trace_configure(arm32_linux_impl_t *impl)
{
	const char *configured_capacity = kiki_diagnostic_getenv("KIKI_ARM32_DEPENDENCY_TRACE_EVENTS");
	if (!configured_capacity || !*configured_capacity)
		return;
	char *end = NULL;
	errno = 0;
	unsigned long capacity = strtoul(configured_capacity, &end, 10);
	if (configured_capacity[0] < '0' || configured_capacity[0] > '9' ||
	    errno != 0 || !end || *end || capacity > 1048576u ||
	    (capacity && sizeof(arm32_dependency_event_t) > SIZE_MAX / (size_t)capacity)) {
		fprintf(stderr,
		        "[arm32-dependency] config-error reason=invalid-capacity "
		        "maximum=1048576\n");
		return;
	}
	if (!capacity)
		return;
	arm32_dependency_trace_t *trace = &impl->dependency_trace;
	trace->events = calloc((size_t)capacity, sizeof(*trace->events));
	if (!trace->events) {
		fprintf(stderr,
		        "[arm32-dependency] config-error reason=allocation-failed "
		        "capacity=%lu\n", capacity);
		return;
	}
	host_mutex_init(&trace->lock);
	trace->capacity = (uint32_t)capacity;
}

static void dependency_trace_record(
	arm32_linux_impl_t *impl, const arm32_linux_thread_t *thread,
	arm32_dependency_event_t *event)
{
	arm32_dependency_trace_t *trace = &impl->dependency_trace;
	if (!trace->events)
		return;
	event->tid = thread ? thread->tid : 0;
	event->pc = thread ? (uint32_t)thread->last_syscall_pc : 0;
	event->syscall_sequence = thread ? thread->current_syscall_sequence : 0;
	host_mutex_lock(&trace->lock);
	event->sequence = ++trace->total;
	event->timestamp_ns = host_now_ns();
	if (event->kind == ARM32_DEPENDENCY_PRESENT_BEGIN)
		event->detail.present.submission = event->sequence;
	trace->events[trace->next_index] = *event;
	trace->next_index = (trace->next_index + 1u) % trace->capacity;
	if (trace->retained < trace->capacity)
		trace->retained++;
	host_mutex_unlock(&trace->lock);
}

static void dependency_trace_dump_and_destroy(arm32_linux_impl_t *impl)
{
	arm32_dependency_trace_t *trace = &impl->dependency_trace;
	if (!trace->events)
		return;
	fprintf(stderr,
	        "[arm32-dependency] summary capacity=%u retained=%u total=%llu "
	        "overwritten=%llu\n",
	        trace->capacity, trace->retained, (unsigned long long)trace->total,
	        (unsigned long long)(trace->total - trace->retained));
	uint32_t oldest_index = trace->retained == trace->capacity
		? trace->next_index : 0;
	for (uint32_t event_index = 0; event_index < trace->retained; event_index++) {
		const arm32_dependency_event_t *event =
			&trace->events[(oldest_index + event_index) % trace->capacity];
		const char *kind = "unknown";
		char payload[256] = {0};
		switch (event->kind) {
		case ARM32_DEPENDENCY_FUTEX_ENQUEUE:
			kind = "futex-enqueue";
			snprintf(payload, sizeof(payload),
			         "address=%08x expected=%08x bitset=%08x wait_seq=%llu",
			         event->detail.futex.address, event->detail.futex.expected,
			         event->detail.futex.bitset,
			         (unsigned long long)event->detail.futex.wait_sequence);
			break;
		case ARM32_DEPENDENCY_FUTEX_WAKE:
			kind = "futex-wake";
			snprintf(payload, sizeof(payload),
			         "target_tid=%u wait_seq=%llu address=%08x operation=%u",
			         event->detail.futex.target_tid,
			         (unsigned long long)event->detail.futex.wait_sequence,
			         event->detail.futex.address, event->detail.futex.operation);
			break;
		case ARM32_DEPENDENCY_FUTEX_REQUEUE:
			kind = "futex-requeue";
			snprintf(payload, sizeof(payload),
			         "target_tid=%u wait_seq=%llu address=%08x destination=%08x",
			         event->detail.futex.target_tid,
			         (unsigned long long)event->detail.futex.wait_sequence,
			         event->detail.futex.address, event->detail.futex.destination);
			break;
		case ARM32_DEPENDENCY_FUTEX_RETURN:
			kind = "futex-return";
			snprintf(payload, sizeof(payload),
			         "address=%08x wait_seq=%llu result=%d",
			         event->detail.futex.address,
			         (unsigned long long)event->detail.futex.wait_sequence,
			         event->detail.futex.result);
			break;
		case ARM32_DEPENDENCY_TIMER_DELIVER:
			kind = "timer-deliver";
			snprintf(payload, sizeof(payload),
			         "delivery=%llu deadline_ns=%llu guest_now_ns=%llu callback=%08x",
			         (unsigned long long)event->detail.timer.delivery,
			         (unsigned long long)event->detail.timer.deadline_ns,
			         (unsigned long long)event->detail.timer.guest_now_ns,
			         event->detail.timer.callback);
			break;
		case ARM32_DEPENDENCY_TIMER_NEXT_WAIT:
			kind = "timer-next-wait";
			snprintf(payload, sizeof(payload), "delivery=%llu",
			         (unsigned long long)event->detail.timer.delivery);
			break;
		case ARM32_DEPENDENCY_PRESENT_BEGIN:
			kind = "present-begin";
			snprintf(payload, sizeof(payload),
			         "submission=%llu presents=%u bytes=%u",
			         (unsigned long long)event->detail.present.submission,
			         event->detail.present.presents, event->detail.present.bytes);
			break;
		case ARM32_DEPENDENCY_PRESENT_END:
			kind = "present-end";
			snprintf(payload, sizeof(payload),
			         "submission=%llu presents=%u bytes=%u result=%d accepted=%u",
			         (unsigned long long)event->detail.present.submission,
			         event->detail.present.presents, event->detail.present.bytes,
			         event->detail.present.result,
			         event->detail.present.result == 0 ? 1u : 0u);
			break;
		case ARM32_DEPENDENCY_TOPOLOGY_END:
			kind = "topology-end";
			snprintf(payload, sizeof(payload),
			         "started_ns=%llu quiesced_ns=%llu syscall=%u "
			         "arg0=%u arg1=%u arg2=%u arg3=%u result=%d",
			         (unsigned long long)event->detail.topology.started_ns,
			         (unsigned long long)event->detail.topology.quiesced_ns,
			         event->detail.topology.number,
			         event->detail.topology.arguments[0],
			         event->detail.topology.arguments[1],
			         event->detail.topology.arguments[2],
			         event->detail.topology.arguments[3],
			         event->detail.topology.result);
			break;
		}
		fprintf(stderr,
		        "[arm32-dependency] seq=%llu ns=%llu event=%s tid=%u "
		        "pc=%08x syscall_seq=%llu %s\n",
		        (unsigned long long)event->sequence,
		        (unsigned long long)event->timestamp_ns, kind, event->tid,
		        event->pc, (unsigned long long)event->syscall_sequence, payload);
	}
	free(trace->events);
	trace->events = NULL;
	host_mutex_destroy(&trace->lock);
}

typedef struct {
	arm32_linux_impl_t *impl;
	const arm32_linux_thread_t *caller;
	uint32_t operation;
} arm32_dependency_futex_selection_t;

static void dependency_trace_futex_selection(
	void *user, guest_futex_selection_t selection,
	const guest_futex_waiter_t *waiter,
	guest_futex_key_t source, guest_futex_key_t destination)
{
	const arm32_dependency_futex_selection_t *context = user;
	const arm32_linux_thread_t *target = (const arm32_linux_thread_t *)(
		(const char *)waiter - offsetof(arm32_linux_thread_t, futex_waiter));
	arm32_dependency_event_t event = {0};
	event.kind = selection == GUEST_FUTEX_SELECTED_WAKE
		? ARM32_DEPENDENCY_FUTEX_WAKE : ARM32_DEPENDENCY_FUTEX_REQUEUE;
	event.detail.futex.target_tid = target->tid;
	event.detail.futex.wait_sequence = target->current_syscall_sequence;
	event.detail.futex.address = (uint32_t)source.offset;
	event.detail.futex.destination = (uint32_t)destination.offset;
	event.detail.futex.operation = context->operation;
	dependency_trace_record(context->impl, context->caller, &event);
}

static void futex_wake_mark_waking_locked(
	arm32_linux_impl_t *impl, uint32_t woken)
{
	if (!woken)
		return;
	if (!atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed) &&
	    !impl->boot_profile)
		return;
	host_mutex_lock(&impl->state_lock);
	for (arm32_linux_thread_t *t = impl->threads; t; t = t->next) {
		if (!t->pooled && !t->done &&
		    t->diagnostic_state == ARM32_LINUX_THREAD_WAITING &&
		    t->diagnostic_wait_reason == ARM32_LINUX_THREAD_WAIT_FUTEX &&
		    t->futex_waiter.woken)
			mark_thread_waking_locked(impl, t);
	}
	host_mutex_unlock(&impl->state_lock);
}

static uint32_t futex_wake_with_dependency_trace_locked(
	arm32_linux_impl_t *impl, const arm32_linux_thread_t *caller,
	uint32_t operation, uint32_t address, uint32_t maximum, uint32_t mask)
{
	guest_futex_table_t *table = &impl->futex_table;
	if (!impl->dependency_trace.events) {
		uint32_t woken = guest_futex_wake_locked(table, address, maximum, mask);
		futex_wake_mark_waking_locked(impl, woken);
		return woken;
	}
	arm32_dependency_futex_selection_t context = {impl, caller, operation};
	table->observe_selection = dependency_trace_futex_selection;
	table->selection_user = &context;
	uint32_t woken = guest_futex_wake_locked(table, address, maximum, mask);
	table->observe_selection = NULL;
	table->selection_user = NULL;
	futex_wake_mark_waking_locked(impl, woken);
	return woken;
}

static uint32_t futex_requeue_with_dependency_trace_locked(
	arm32_linux_impl_t *impl, const arm32_linux_thread_t *caller,
	uint32_t source, uint32_t destination, uint32_t maximum)
{
	guest_futex_table_t *table = &impl->futex_table;
	if (!impl->dependency_trace.events)
		return guest_futex_requeue_locked(table, source, destination, maximum);
	arm32_dependency_futex_selection_t context = {
		impl, caller, ARM32_FUTEX_CMP_REQUEUE
	};
	table->observe_selection = dependency_trace_futex_selection;
	table->selection_user = &context;
	uint32_t moved = guest_futex_requeue_locked(table, source, destination, maximum);
	table->observe_selection = NULL;
	table->selection_user = NULL;
	return moved;
}

/* Inspect only the copied command buffer when tracing is enabled. This is
 * diagnostic framing validation, not a second protocol acceptance decision. */
static uint32_t dependency_trace_present_count(
	const uint8_t *commands, uint32_t command_bytes)
{
	size_t offset = 0;
	uint32_t command_count = 0;
	uint32_t present_count = 0;
	int synchronous = 0;
	while (offset < command_bytes) {
		if (command_bytes - offset < sizeof(struct gl_msg_header))
			return 0;
		struct gl_msg_header header;
		memcpy(&header, commands + offset, sizeof(header));
		offset += sizeof(header);
		if (header.payload_len > command_bytes - offset)
			return 0;
		if (header.op == GL_OP_GL_PRESENT) {
			if (header.payload_len < sizeof(struct gl_payload_present))
				return 0;
			present_count++;
		}
		synchronous |= (header.flags & GL_FLAG_SYNC) != 0;
		offset += header.payload_len;
		command_count++;
	}
	return synchronous && command_count != 1u ? 0 : present_count;
}

static void futex_trace_configure(arm32_linux_impl_t *impl)
{
	const char *mode = kiki_diagnostic_getenv("KIKI_ARM32_FUTEX_TRACE");
	impl->futex_trace_mode = 0;
	impl->futex_trace_address = 0;
	if (!mode || !*mode)
		return;
	if (strcmp(mode, "all") == 0) {
		impl->futex_trace_mode = 1;
		fprintf(stderr, "[arm32-futex] trace-config mode=all\n");
		return;
	}
	char *end = NULL;
	errno = 0;
	unsigned long traced_address = strtoul(mode, &end, 0);
	if (errno == 0 && end && *end == '\0' &&
	    traced_address <= UINT32_MAX) {
		impl->futex_trace_address = (uint32_t)traced_address;
		impl->futex_trace_mode = 2;
		fprintf(stderr,
		        "[arm32-futex] trace-config mode=exact address=%08x\n",
		        impl->futex_trace_address);
		return;
	}
	fprintf(stderr,
	        "[arm32-futex] trace-config mode=invalid value='%s'\n", mode);
}

static int futex_trace_matches(
	const arm32_linux_impl_t *impl, uint32_t address)
{
	return impl->futex_trace_mode == 1 ||
	       (impl->futex_trace_mode == 2 &&
	        impl->futex_trace_address == address);
}

/* KIKI_ARM32_MEM_WRITE_TRACE accepts one exact guest virtual address. It is a
 * bounded observer for correlating a futex word's guest stores with its Linux
 * wake traffic; it never reads or changes guest state outside the write hook. */
static void memory_write_trace_configure(arm32_linux_impl_t *impl)
{
	const char *value = kiki_diagnostic_getenv("KIKI_ARM32_MEM_WRITE_TRACE");
	impl->memory_write_trace_enabled = 0;
	impl->memory_write_trace_address = 0;
	atomic_init(&impl->memory_write_trace_emitted, 0);
	if (!value || !*value)
		return;
	char *end = NULL;
	errno = 0;
	unsigned long address = strtoul(value, &end, 0);
	if (errno == 0 && end && *end == '\0' && address <= UINT32_MAX) {
		impl->memory_write_trace_address = (uint32_t)address;
		impl->memory_write_trace_enabled = 1;
		fprintf(stderr,
		        "[arm32-mem-write] trace-config mode=exact address=%08x\n",
		        impl->memory_write_trace_address);
	}
}

static void nanosleep_trace_configure(arm32_linux_impl_t *impl)
{
	const char *mode = kiki_diagnostic_getenv("KIKI_ARM32_NANOSLEEP_TRACE");
	impl->nanosleep_trace_mode = 0;
	impl->nanosleep_trace_tid = 0;
	if (!mode || !*mode)
		return;
	if (strcmp(mode, "all") == 0) {
		impl->nanosleep_trace_mode = 1;
		return;
	}
	char *end = NULL;
	errno = 0;
	unsigned long traced_tid = strtoul(mode, &end, 0);
	if (errno == 0 && end && *end == '\0' && traced_tid <= UINT32_MAX) {
		impl->nanosleep_trace_tid = (uint32_t)traced_tid;
		impl->nanosleep_trace_mode = 2;
	}
}

static int nanosleep_trace_matches(
	const arm32_linux_impl_t *impl, uint32_t tid)
{
	return impl->nanosleep_trace_mode == 1 ||
	       (impl->nanosleep_trace_mode == 2 &&
	        impl->nanosleep_trace_tid == tid);
}

/* KIKI_ARM32_CLONE_TRACE accepts "all" or a parent TID. The bounded trace
 * identifies rejected process-style clones without changing scheduler state. */
static void clone_trace_configure(arm32_linux_impl_t *impl)
{
	const char *mode = kiki_diagnostic_getenv("KIKI_ARM32_CLONE_TRACE");
	impl->clone_trace_mode = 0;
	impl->clone_trace_tid = 0;
	if (!mode || !*mode)
		return;
	if (strcmp(mode, "all") == 0) {
		impl->clone_trace_mode = 1;
		return;
	}
	char *end = NULL;
	errno = 0;
	unsigned long traced_tid = strtoul(mode, &end, 0);
	if (errno == 0 && end && *end == '\0' && traced_tid <= UINT32_MAX) {
		impl->clone_trace_tid = (uint32_t)traced_tid;
		impl->clone_trace_mode = 2;
	}
}

static int clone_trace_matches(
	const arm32_linux_impl_t *impl, uint32_t tid)
{
	return impl->clone_trace_mode == 1 ||
	       (impl->clone_trace_mode == 2 && impl->clone_trace_tid == tid);
}

static void log_uart_bytes(
	const char *header, const uint8_t *bytes, size_t length)
{
	char line[256];
	int written = snprintf(line, sizeof(line), "%s", header);
	if (written < 0)
		written = 0;
	for (size_t index = 0;
	     index < length && index < 32u && written < (int)sizeof(line);
	     index++)
		written += snprintf(
			line + written, sizeof(line) - (size_t)written,
			" %02x", bytes[index]);
	if (length > 32u && written < (int)sizeof(line))
		written += snprintf(
			line + written, sizeof(line) - (size_t)written, " ...");
	(void)kiki_run_log_printf("uart.log", "%s\n", line);
}

static void trace_uart_transfer(
	arm32_linux_impl_t *impl, const char *operation, int fd,
	uint32_t requested, int32_t result,
	const uint8_t *bytes, size_t length)
{
	if (impl && bytes && length && result > 0 && conagent_trace_enabled(impl)) {
		if (!strcmp(operation, "write")) {
			char header[64];
			uint64_t index = ++impl->uart_write_log_count;
			(void)snprintf(
				header, sizeof(header), "UART write #%llu (%zu bytes):",
				(unsigned long long)index, length);
			log_uart_bytes(header, bytes, length);
		} else {
			uint64_t index = ++impl->uart_read_log_count;
			if (index <= 10u || (index % 1000u) == 0u) {
				char header[64];
				(void)snprintf(
					header, sizeof(header),
					"UART read #%llu got %zu bytes:",
					(unsigned long long)index, length);
				log_uart_bytes(header, bytes, length);
			}
		}
	}
	if (uart_trace_enabled(impl)) {
		fprintf(stderr,
		        "[arm32-uart] %s fd=%d requested=%u result=%d bytes=",
		        operation, fd, requested, result);
		if (!bytes || length == 0) {
			fprintf(stderr, "-");
		} else {
			for (size_t index = 0; index < length; index++)
				fprintf(stderr, "%s%02x", index ? " " : "", bytes[index]);
		}
		fprintf(stderr, "\n");
	}
}

int arm32_linux_guest_read(
	const arm32_linux_t *linux, uint32_t address, void *destination, size_t length)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->main_thread || (!destination && length) ||
	    (uint64_t)address + length > (uint64_t)UINT32_MAX + 1u)
		return -1;
	return !length || kiki_cpu_read_memory(
		impl->main_thread->cpu, address, destination, length) == KIKI_CPU_OK ? 0 : -1;
}

int arm32_linux_guest_write(
	arm32_linux_t *linux, uint32_t address, const void *source, size_t length)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->main_thread || (!source && length) ||
	    (uint64_t)address + length > (uint64_t)UINT32_MAX + 1u)
		return -1;
	bql_lock(impl, __func__, 0, UINT32_MAX, 0);
	topology_begin(impl);
	int result =
		!length || kiki_cpu_write_memory(impl->main_thread->cpu, address, source, length) ==
			KIKI_CPU_OK
		? 0 : -1;
	topology_end(impl);
	bql_unlock(impl);
	return result;
}

int arm32_linux_guest_string(
	const arm32_linux_t *linux, uint32_t address, char *destination, size_t capacity)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->main_thread || !destination || capacity == 0)
		return -1;
	for (size_t index = 0; index < capacity; index++) {
		if (kiki_cpu_read_memory(
			impl->main_thread->cpu, (uint64_t)address + index, &destination[index], 1) != KIKI_CPU_OK)
			return -1;
		if (!destination[index])
			return 0;
	}
	destination[capacity - 1] = '\0';
	return -1;
}

static int snapshot_read(
	void *read_user, uint32_t address, void *destination, size_t length)
{
	arm32_linux_impl_t *impl = (arm32_linux_impl_t *)read_user;
	if (!impl || !impl->main_thread || (!destination && length) ||
	    (uint64_t)address + length > (uint64_t)UINT32_MAX + 1u)
		return -1;
	return !length || kiki_cpu_read_memory(
		impl->main_thread->cpu, address, destination, length) == KIKI_CPU_OK
		? 0 : -1;
}

static int mutation_write(
	void *write_user, uint32_t address, const void *source, size_t length)
{
	arm32_linux_impl_t *impl = (arm32_linux_impl_t *)write_user;
	if (!impl || !impl->main_thread || (!source && length) ||
	    (uint64_t)address + length > (uint64_t)UINT32_MAX + 1u)
		return -1;
	return !length || kiki_cpu_write_memory(impl->main_thread->cpu, address, source, length) == KIKI_CPU_OK
		? 0 : -1;
}

int arm32_linux_guest_snapshot(
	const arm32_linux_t *linux, arm32_linux_snapshot_fn snapshot,
	void *snapshot_user)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->main_thread || !snapshot)
		return -1;
	bql_lock(impl, __func__, 0, UINT32_MAX, 0);
	execution_quiesce_begin(impl);
	int result = snapshot(snapshot_user, snapshot_read, impl);
	execution_quiesce_end(impl);
	bql_unlock(impl);
	return result;
}

int arm32_linux_guest_mutation(
	arm32_linux_t *linux, arm32_linux_mutation_fn mutation,
	void *mutation_user)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->main_thread || !mutation)
		return -1;
	bql_lock(impl, __func__, 0, UINT32_MAX, 0);
	topology_begin(impl);
	int result = mutation(
		mutation_user, snapshot_read, mutation_write, impl);
	topology_end(impl);
	bql_unlock(impl);
	return result;
}

static int arm32_address_span_is_within(
	uint64_t address, uint64_t size, uint64_t container_base,
	uint64_t container_size)
{
	return size && address >= container_base &&
	       address + size >= address &&
	       container_base + container_size >= container_base &&
	       address + size <= container_base + container_size;
}

static void arm32_classify_memory_region(
	arm32_linux_impl_t *impl, arm32_linux_memory_region_t *region)
{
	region->kind = ARM32_LINUX_MEMORY_REGION_RUNTIME;
	for (size_t index = 0; index < impl->fixed_region_count; index++) {
		const guest_mem_t *memory = impl->fixed_regions[index].region.memory;
		if (!memory || !arm32_address_span_is_within(
		        region->base, region->size, memory->base, memory->size))
			continue;
		region->kind = index == 0
			? ARM32_LINUX_MEMORY_REGION_IMAGE
			: (index + 1u == impl->fixed_region_count
				? ARM32_LINUX_MEMORY_REGION_STACK
				: ARM32_LINUX_MEMORY_REGION_INTERPRETER);
		return;
	}
	if (arm32_address_span_is_within(
	        region->base, region->size, impl->heap.base, impl->heap.size)) {
		region->kind = ARM32_LINUX_MEMORY_REGION_HEAP;
		uint64_t present_end =
			((uint64_t)impl->brk_current + ARM32_PAGE_SIZE - 1u) &
			~((uint64_t)ARM32_PAGE_SIZE - 1u);
		region->present_bytes = present_end > region->base
			? (present_end < region->base + region->size
				? present_end - region->base : region->size)
			: 0;
		return;
	}
	for (int index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
		const arm32_mapping_t *mapping = &impl->mappings[index];
		if (!mapping->active || !arm32_address_span_is_within(
		        region->base, region->size, mapping->base, mapping->size))
			continue;
		region->kind = ARM32_LINUX_MEMORY_REGION_MMAP;
		region->present_bytes = region->size;
		if (mapping->backing && mapping->backing->requested_file) {
			region->flags |= ARM32_LINUX_MEMORY_REGION_FILE_BACKED;
			if (mapping->backing->requested_shared)
				region->flags |= ARM32_LINUX_MEMORY_REGION_SHARED;
			region->backing_offset =
				mapping->backing->source_file_offset +
				(region->base - mapping->backing->origin.base);
		}
		return;
	}
}

static uint64_t arm32_hash_memory_region_value(uint64_t hash, uint64_t value)
{
	for (size_t index = 0; index < sizeof(value); index++) {
		hash ^= (uint8_t)(value >> (index * 8u));
		hash *= UINT64_C(1099511628211);
	}
	return hash;
}

static int arm32_memory_regions_locked(
	arm32_linux_impl_t *impl, arm32_linux_memory_region_t *regions,
	size_t region_capacity, size_t *region_count,
	uint64_t *topology_generation)
{
	kiki_cpu_region_t *observed = NULL;
	uint32_t observed_count = 0;
	if (kiki_cpu_regions(impl->main_thread->cpu, &observed, &observed_count) != KIKI_CPU_OK)
		return -1;
	uint64_t hash = UINT64_C(1469598103934665603);
	for (uint32_t index = 0; index < observed_count; index++) {
		arm32_linux_memory_region_t region;
		memset(&region, 0, sizeof(region));
		region.base = observed[index].begin;
		region.size = observed[index].end - observed[index].begin + 1u;
		region.present_bytes = region.size;
		region.protection = observed[index].permissions & (KIKI_CPU_READ | KIKI_CPU_WRITE | KIKI_CPU_EXEC);
		arm32_classify_memory_region(impl, &region);
		hash = arm32_hash_memory_region_value(hash, region.base);
		hash = arm32_hash_memory_region_value(hash, region.size);
		hash = arm32_hash_memory_region_value(hash, region.protection);
		hash = arm32_hash_memory_region_value(hash, region.kind);
		hash = arm32_hash_memory_region_value(hash, region.flags);
		hash = arm32_hash_memory_region_value(hash, region.present_bytes);
		hash = arm32_hash_memory_region_value(hash, region.backing_offset);
		if (regions && index < region_capacity)
			regions[index] = region;
	}
	(void)kiki_cpu_regions_free(observed);
	*region_count = observed_count;
	*topology_generation = hash ? hash : 1u;
	return region_capacity < observed_count ? 1 : 0;
}

int arm32_linux_memory_regions(
	arm32_linux_t *linux, arm32_linux_memory_region_t *regions,
	size_t region_capacity, size_t *region_count,
	uint64_t *topology_generation)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->main_thread || !region_count || !topology_generation ||
	    (!regions && region_capacity))
		return -1;
	bql_lock(impl, __func__, 0, UINT32_MAX, 0);
	execution_quiesce_begin(impl);
	int result = arm32_memory_regions_locked(
		impl, regions, region_capacity, region_count, topology_generation);
	execution_quiesce_end(impl);
	bql_unlock(impl);
	return result;
}

static int process_range_is_backed(
	arm32_linux_impl_t *impl, uint32_t address, uint32_t size);

int arm32_linux_guest_compare_and_write(
	arm32_linux_t *linux, uint32_t address, const void *expected_bytes,
	const void *replacement_bytes, size_t length,
	uint64_t expected_topology_generation, int allow_protection_override,
	uint64_t *observed_topology_generation)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->main_thread || !length || !expected_bytes ||
	    !replacement_bytes ||
	    length > UINT32_MAX ||
	    (uint64_t)address + length > (uint64_t)UINT32_MAX + 1u ||
	    !observed_topology_generation)
		return -1;
	uint8_t *observed_bytes = (uint8_t *)malloc(length);
	if (!observed_bytes)
		return -1;
	bql_lock(impl, __func__, 0, UINT32_MAX, 0);
	topology_begin(impl);
	size_t region_count = 0;
	uint64_t generation = 0;
	int result = arm32_memory_regions_locked(
		impl, NULL, 0, &region_count, &generation);
	*observed_topology_generation = generation;
	if (result < 0 || generation != expected_topology_generation) {
		result = -2;
		goto finished;
	}
	arm32_linux_memory_region_t *regions =
		(arm32_linux_memory_region_t *)calloc(region_count, sizeof(*regions));
	if (!regions) {
		result = -1;
		goto finished;
	}
	result = arm32_memory_regions_locked(
		impl, regions, region_count, &region_count, &generation);
	const arm32_linux_memory_region_t *containing = NULL;
	for (size_t index = 0; result == 0 && index < region_count; index++)
		if (arm32_address_span_is_within(
		        address, length, regions[index].base, regions[index].size)) {
			containing = &regions[index];
			break;
		}
	if (!containing) result = -1;
	else if (!process_range_is_backed(impl, address, (uint32_t)length))
		result = -1;
	else if ((!(containing->protection & KIKI_CPU_WRITE) ||
	          (containing->protection & KIKI_CPU_EXEC)) &&
	         !allow_protection_override)
		result = -3;
	else if (snapshot_read(impl, address, observed_bytes, length) != 0)
		result = -1;
	else if (memcmp(observed_bytes, expected_bytes, length) != 0)
		result = -2;
	else if (mutation_write(impl, address, replacement_bytes, length) != 0)
		result = -1;
	else
		for (arm32_linux_thread_t *thread = impl->threads; thread;
		     thread = thread->next)
			if (kiki_cpu_flush(thread->cpu) != KIKI_CPU_OK) {
				result = -1;
				break;
			}
	free(regions);
finished:
	topology_end(impl);
	bql_unlock(impl);
	free(observed_bytes);
	return result;
}

int arm32_linux_debug_request_guest_call(
	arm32_linux_t *linux, uint32_t function_address, uint32_t argument)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->main_thread || !impl->debug_guest_call_address ||
	    !function_address || (function_address & 3u) != 0)
		return -1;
	host_mutex_lock(&impl->state_lock);
	if (impl->stop_requested || impl->main_thread->done ||
	    impl->debug_guest_call.state != ARM32_DEBUG_GUEST_CALL_IDLE) {
		host_mutex_unlock(&impl->state_lock);
		return -2;
	}
	impl->debug_guest_call.function_address = function_address;
	impl->debug_guest_call.argument = argument;
	impl->debug_guest_call.tid = 0;
	impl->debug_guest_call.state = ARM32_DEBUG_GUEST_CALL_REQUESTED;
	host_mutex_unlock(&impl->state_lock);
	return 0;
}

int arm32_linux_set_power_failed(arm32_linux_t *linux, int failed)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl)
		return -1;
	host_mutex_lock(&impl->state_lock);
	impl->power_failed = failed ? 1u : 0u;
	host_mutex_unlock(&impl->state_lock);
	return 0;
}

int arm32_linux_begin_power_off(arm32_linux_t *linux, int signal_number)
{
	if (arm32_linux_set_power_failed(linux, 1) != 0)
		return -1;
	/* Publish both stimuli before releasing parked executors. A queued
	 * signal alone cannot take a paused guest to its next syscall. */
	int status = arm32_linux_deliver_signal(linux, signal_number);
	if (arm32_linux_set_paused(linux, 0) != 0)
		return -1;
	return status;
}

static int raise_guest_signal(arm32_linux_impl_t *impl, uint32_t signal_number);

int arm32_linux_deliver_signal(arm32_linux_t *linux, int signal_number)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || signal_number <= 0 ||
	    (uint32_t)signal_number >= ARM32_SIGNAL_COUNT)
		return -1;
	/* Queued for the guest's next syscall boundary rather than injected as a
	 * guest call. The injection boundary was the Spike 2 frame-timer callback,
	 * which stops being entered once the host tears the display down -- which
	 * is exactly when a power-off signal is raised. Every thread reaches a
	 * syscall boundary, on both platforms, whatever the host is doing. */
	return raise_guest_signal(impl, (uint32_t)signal_number);
}

static int guest_read(arm32_linux_impl_t *impl, uint32_t address,
	                 void *destination, size_t length)
{
	if (!impl->dispatch_thread ||
	    (uint64_t)address + length > (uint64_t)UINT32_MAX + 1u)
		return -1;
	return !length || kiki_cpu_read_memory(
		impl->dispatch_thread->cpu, address, destination, length) == KIKI_CPU_OK ? 0 : -1;
}

static int guest_write_cpu(kiki_cpu_t *cpu, uint32_t address,
	                       const void *source, size_t length)
{
	if (!cpu || (uint64_t)address + length > (uint64_t)UINT32_MAX + 1u)
		return -1;
	return !length || kiki_cpu_write_memory(
		cpu, address, source, length) == KIKI_CPU_OK ? 0 : -1;
}

static int guest_write(arm32_linux_impl_t *impl, uint32_t address,
	                   const void *source, size_t length)
{
	if (!impl->dispatch_thread)
		return -1;
	return guest_write_cpu(impl->dispatch_thread->cpu, address, source, length);
}

static int guest_cstr(arm32_linux_impl_t *impl, uint32_t address,
	                 char *destination, size_t capacity)
{
	if (!destination || capacity == 0)
		return -1;
	for (size_t index = 0; index < capacity; index++) {
		if (guest_read(impl, address + (uint32_t)index, &destination[index], 1) != 0)
			return -1;
		if (!destination[index])
			return 0;
	}
	destination[capacity - 1] = '\0';
	return -1;
}

static int normalize_guest_path(arm32_linux_impl_t *impl, const char *input,
	                            char *output, size_t capacity)
{
	return guest_vfs_normalize_path(&impl->vfs, input, output, capacity);
}

static int join_host_path(const char *root, const char *guest,
	                      char *output, size_t capacity)
{
	return guest_vfs_join_host_path(root, guest, output, capacity);
}

static int is_nv_regular_path(const char *guest)
{
	return guest_vfs_is_nv_regular_path(guest);
}

static int mutable_state_relative(
	const char *guest, char *relative, size_t capacity)
{
	return guest_vfs_mutable_state_relative(guest, relative, capacity);
}

static int mutable_state_path(
	arm32_linux_impl_t *impl, const char *guest,
	char *host, size_t capacity)
{
	return guest_vfs_mutable_state_path(&impl->vfs, guest, host, capacity);
}

static int rooted_metadata(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	host_metadata_t *metadata)
{
	return guest_vfs_rooted_metadata(root, relative, follow_links, metadata);
}

static int can_remember_mutable_mode(
	arm32_linux_impl_t *impl, const char *guest)
{
	return guest_vfs_can_remember_mutable_mode(&impl->vfs, guest);
}

static int remember_mutable_mode(
	arm32_linux_impl_t *impl, const char *guest, uint32_t mode)
{
	return guest_vfs_remember_mutable_mode(&impl->vfs, guest, mode);
}

static int forget_mutable_mode(
	arm32_linux_impl_t *impl, const char *guest)
{
	return guest_vfs_forget_mutable_mode(&impl->vfs, guest);
}

static void update_open_mutable_modes(
	arm32_linux_impl_t *impl, const char *guest, uint32_t mode)
{
	/* chmod changes inode metadata, so every descriptor already referring to
	 * that mutable object must report the new mode through fstat64 as well. */
	for (int fd = 3; fd < ARM32_LINUX_FD_MAX; fd++) {
		arm32_fd_t *entry = &impl->fds[fd];
		if (entry->type == FD_HOST_FILE &&
		    strcmp(entry->guest_path, guest) == 0)
			entry->mode = mode;
	}
}

static void transfer_mutable_identity(
	arm32_linux_impl_t *impl, const char *source_guest,
	const char *destination_guest, uint32_t source_mode)
{
	for (size_t index = 0; index < GUEST_VFS_MODE_MAX; index++) {
		arm32_mutable_mode_t *entry = &impl->vfs.mutable_modes[index];
		if (entry->active &&
		    (strcmp(entry->guest_path, source_guest) == 0 ||
		     strcmp(entry->guest_path, destination_guest) == 0))
			memset(entry, 0, sizeof(*entry));
	}
	guest_vfs_cache_mutable_mode(
		&impl->vfs, destination_guest, source_mode);
	for (int fd = 3; fd < ARM32_LINUX_FD_MAX; fd++) {
		arm32_fd_t *entry = &impl->fds[fd];
		if (entry->type == FD_HOST_FILE &&
		    strcmp(entry->guest_path, source_guest) == 0)
			(void)copy_text(
				entry->guest_path, sizeof(entry->guest_path),
				destination_guest);
	}
}

static int resolve_existing(arm32_linux_impl_t *impl, const char *guest,
	                        char *host, size_t capacity, host_metadata_t *metadata,
	                        enum host_fs_origin *origin)
{
	return guest_vfs_resolve_existing(
		&impl->vfs, guest, host, capacity, metadata, origin);
}

static int resolved_root(
	arm32_linux_impl_t *impl, const char *guest, enum host_fs_origin origin,
	const kiki_host_fs_root_t **root, char *relative, size_t capacity,
	int *follow_links)
{
	if (!impl)
		return -1;
	return guest_vfs_resolved_root(
		&impl->vfs, guest, origin, root, relative, capacity, follow_links);
}

static FILE *open_existing(
	arm32_linux_impl_t *impl, const char *guest, enum host_fs_origin origin,
	const char *mode, kiki_host_fs_extent_t *extent)
{
	return guest_vfs_open_existing_extent(&impl->vfs, guest, origin, mode, extent);
}

static uint64_t inode_for_path(const char *path)
{
	return guest_vfs_inode_for_path(path);
}

static void destroy_directory(arm32_directory_t *directory)
{
	guest_vfs_directory_destroy(directory);
}

static int32_t open_directory(
	arm32_linux_impl_t *impl, const char *guest, enum host_fs_origin origin,
	arm32_directory_t **result)
{
	if (!impl)
		return -L_EINVAL;
	return guest_vfs_directory_open(&impl->vfs, guest, origin, result);
}

static int allocate_fd(arm32_linux_impl_t *impl)
{
	for (int fd = 3; fd < ARM32_LINUX_FD_MAX; fd++)
		if (impl->fds[fd].type == FD_UNUSED)
			return fd;
	return -1;
}

static arm32_eventfd_t *allocate_eventfd(arm32_linux_impl_t *impl)
{
	for (int index = 0; index < ARM32_LINUX_FD_MAX; index++) {
		arm32_eventfd_t *event = &impl->eventfds[index];
		if (!event->active) {
			memset(event, 0, sizeof(*event));
			event->active = 1;
			event->references = 1;
			return event;
		}
	}
	return NULL;
}

static void release_eventfd(arm32_eventfd_t *event)
{
	if (!event || !event->active || !event->references)
		return;
	event->references--;
	if (!event->references)
		memset(event, 0, sizeof(*event));
}

static void release_local_stream(arm32_local_stream_endpoint_t *endpoint)
{
	if (!endpoint || !endpoint->pair || !endpoint->references)
		return;
	arm32_local_stream_pair_t *pair = endpoint->pair;
	endpoint->references--;
	if (endpoint->references)
		return;
	if (!pair->endpoints[0].references && !pair->endpoints[1].references) {
		free(pair->incoming[0].expanded);
		free(pair->incoming[1].expanded);
		free(pair);
	}
}

static void release_listener_pending(
	arm32_linux_impl_t *impl, arm32_fd_t *descriptor)
{
	if (!descriptor)
		return;
	while (descriptor->socket_pending_size) {
		arm32_local_stream_endpoint_t *endpoint =
			descriptor->socket_pending[descriptor->socket_pending_head];
		if (endpoint && endpoint->pair) {
			arm32_local_stream_endpoint_t *peer =
				&endpoint->pair->endpoints[1u - endpoint->side];
			if (peer == impl->agent_service_endpoint) {
				release_local_stream(peer);
				impl->agent_service_endpoint = NULL;
				impl->agent_startup = (arm32_agent_startup_t){0};
			}
		}
		descriptor->socket_pending[descriptor->socket_pending_head] = NULL;
		descriptor->socket_pending_head =
			(descriptor->socket_pending_head + 1u) %
			ARM32_SOCKET_BACKLOG_CAPACITY;
		descriptor->socket_pending_size--;
		release_local_stream(endpoint);
	}
}

static void release_fd_local_stream(
	arm32_linux_impl_t *impl, arm32_local_stream_endpoint_t *endpoint)
{
	if (endpoint && endpoint->pair && endpoint->references == 1u + endpoint->service_calls) {
		arm32_local_stream_endpoint_t *peer =
			&endpoint->pair->endpoints[1u - endpoint->side];
		if (peer == impl->agent_service_endpoint) {
			release_local_stream(peer);
			impl->agent_service_endpoint = NULL;
		}
	}
	release_local_stream(endpoint);
}

static size_t local_stream_buffer_capacity(
	const arm32_local_stream_buffer_t *buffer)
{
	return buffer && buffer->expanded
		? buffer->capacity : ARM32_SOCKET_BUFFER_CAPACITY;
}

static uint8_t *local_stream_buffer_bytes(
	arm32_local_stream_buffer_t *buffer)
{
	return buffer && buffer->expanded ? buffer->expanded : buffer->bytes;
}

static const uint8_t *local_stream_buffer_const_bytes(
	const arm32_local_stream_buffer_t *buffer)
{
	return buffer && buffer->expanded ? buffer->expanded : buffer->bytes;
}

static int local_stream_buffer_expand(
	arm32_local_stream_buffer_t *buffer, size_t capacity)
{
	if (!buffer || buffer->size || buffer->expanded ||
	    capacity <= ARM32_SOCKET_BUFFER_CAPACITY)
		return -1;
	buffer->expanded = (uint8_t *)malloc(capacity);
	if (!buffer->expanded)
		return -1;
	buffer->capacity = capacity;
	return 0;
}

/* A conagent request is only accepted once the buffer has room for a whole
 * worst-case response, because the exchange runs inline and its reply has
 * nowhere else to go. Sizing the buffer to exactly that reservation makes the
 * gate mean "the guest has read every byte": one unread byte and the socket is
 * permanently unwritable, poll never reports POLLOUT again, and a blocking
 * write waits forever on a condition only the guest can satisfy. Carrying a
 * second response worth of room keeps the reservation additive instead, so the
 * guest may hold one complete undelivered response and still send its next
 * request. */
static size_t local_service_buffer_capacity(size_t response_capacity)
{
	size_t reserved = response_capacity <= SIZE_MAX / 2u
		? response_capacity * 2u : SIZE_MAX;
	return reserved > ARM32_SOCKET_BUFFER_CAPACITY
		? reserved : (size_t)ARM32_SOCKET_BUFFER_CAPACITY;
}

static size_t local_stream_buffer_write(
	arm32_local_stream_buffer_t *buffer, const uint8_t *source, size_t count)
{
	if (!count)
		return 0;
	size_t capacity = local_stream_buffer_capacity(buffer);
	uint8_t *storage = local_stream_buffer_bytes(buffer);
	size_t available = capacity - buffer->size;
	if (count > available)
		count = available;
	size_t tail = (buffer->head + buffer->size) % capacity;
	size_t first = capacity - tail;
	if (first > count)
		first = count;
	memcpy(storage + tail, source, first);
	memcpy(storage, source + first, count - first);
	buffer->size += count;
	return count;
}

static size_t local_stream_buffer_peek(
	const arm32_local_stream_buffer_t *buffer, uint8_t *destination,
	size_t count)
{
	if (count > buffer->size)
		count = buffer->size;
	size_t capacity = local_stream_buffer_capacity(buffer);
	const uint8_t *storage = local_stream_buffer_const_bytes(buffer);
	size_t first = capacity - buffer->head;
	if (first > count)
		first = count;
	memcpy(destination, storage + buffer->head, first);
	memcpy(destination + first, storage, count - first);
	return count;
}

static void local_stream_buffer_consume(
	arm32_local_stream_buffer_t *buffer, size_t count)
{
	if (count > buffer->size)
		count = buffer->size;
	buffer->head =
		(buffer->head + count) % local_stream_buffer_capacity(buffer);
	buffer->size -= count;
}

static int64_t fd_stream_tell(const arm32_fd_t *entry)
{
	return guest_stream_tell(entry->file, &entry->file_extent);
}

static int64_t fd_stream_size(const arm32_fd_t *entry)
{
	return guest_stream_size(entry->file, &entry->file_extent);
}

static int fd_stream_seek(const arm32_fd_t *entry, int64_t offset, int whence)
{
	return guest_stream_seek(entry->file, &entry->file_extent, offset, whence);
}

static size_t fd_stream_read(
	const arm32_fd_t *entry, void *buffer, size_t length, int *failed)
{
	return guest_stream_read(entry->file, &entry->file_extent, buffer, length, failed);
}

/* The host file offset of a guest file offset. */
static int fd_stream_host_offset(
	const arm32_fd_t *entry, uint64_t offset, uint64_t *host_offset)
{
	if (!entry->file_extent.bounded) {
		*host_offset = offset;
		return 0;
	}
	if (offset > UINT64_MAX - entry->file_extent.offset)
		return -1;
	*host_offset = entry->file_extent.offset + offset;
	return 0;
}

static int32_t linux_host_error(void)
{
	return guest_vfs_host_error();
}

static int32_t durable_flush(FILE *file)
{
	if (!file)
		return -L_EBADF;
	if (fflush(file) != 0)
		return linux_host_error();
#if defined(_WIN32)
	int descriptor = _fileno(file);
	if (descriptor < 0 || _commit(descriptor) != 0)
		return linux_host_error();
#else
	int descriptor = fileno(file);
	if (descriptor < 0 || fsync(descriptor) != 0)
		return linux_host_error();
#endif
	return 0;
}

static uint32_t next_random(arm32_linux_impl_t *impl)
{
	uint32_t value = impl->random_state;
	value ^= value << 13;
	value ^= value >> 17;
	value ^= value << 5;
	impl->random_state = value ? value : 0x6d2b79f5u;
	return impl->random_state;
}

static kiki_cpu_status_t mutate_process_backing(arm32_linux_impl_t *impl,
	void *backing, size_t size, kiki_cpu_backing_mutation_fn mutation, void *user)
{
	kiki_cpu_t *cpu = impl->dispatch_thread
		? impl->dispatch_thread->cpu : impl->main_thread->cpu;
	kiki_cpu_status_t status = kiki_cpu_mutate_backing(cpu, backing, size, mutation, user);
	/* Match the shared ownership boundary: C serializes the mutation and
	 * invalidates instruction buffers/reservations across the domain.
	 * A backend without transactions retains its existing native path. */
	if (status == KIKI_CPU_NOT_SUPPORTED) {
		mutation(backing, size, user);
		return KIKI_CPU_OK;
	}
	return status;
}

static void zero_backing_mutation(void *backing, size_t size, void *user)
{
	(void)user;
	memset(backing, 0, size);
}

static int process_has_region_headroom(
	arm32_linux_impl_t *impl, uint32_t additional);
static kiki_cpu_status_t map_process_memory(
	kiki_cpu_t *cpu, uint64_t address, size_t size, uint32_t protection,
	void *host, int host_ram);
static int attach_memory_with_page_protections(
	kiki_cpu_t *cpu, const guest_mem_t *memory, const uint8_t *pages);

static int32_t sys_brk(arm32_linux_impl_t *impl, uint32_t requested)
{
	if (!requested)
		return (int32_t)impl->brk_current;
	if (requested < impl->brk_base || requested > impl->brk_limit) {
		host_mutex_lock(&impl->state_lock);
		impl->brk_rejection_count++;
		impl->last_failed_brk_requested = requested;
		impl->last_failed_brk_current = impl->brk_current;
		impl->last_failed_brk_limit = impl->brk_limit;
		host_mutex_unlock(&impl->state_lock);
		return (int32_t)impl->brk_current;
	}
	uint64_t new_committed64 =
		((uint64_t)(requested - impl->brk_base) + ARM32_PAGE_SIZE - 1u) &
		~((uint64_t)ARM32_PAGE_SIZE - 1u);
	size_t new_committed = (size_t)new_committed64;
	size_t old_committed = impl->heap_committed_size;
	if (new_committed > old_committed) {
		uint32_t delta_base = impl->brk_base + (uint32_t)old_committed;
		size_t delta_size = new_committed - old_committed;
		if (!process_has_region_headroom(impl, 1u) ||
		    guest_mem_set_committed(&impl->heap, new_committed) != 0)
			return (int32_t)impl->brk_current;
		kiki_cpu_t *mapped[ARM32_LINUX_THREAD_MAX];
		size_t mapped_count = 0;
		for (arm32_linux_thread_t *thread = impl->threads; thread;
		     thread = thread->next) {
			if (map_process_memory(
			        thread->cpu, delta_base, delta_size,
			        KIKI_CPU_READ | KIKI_CPU_WRITE,
			        (uint8_t *)impl->heap.host + old_committed,
			        impl->heap.host_ram) != KIKI_CPU_OK) {
				while (mapped_count)
					(void)kiki_cpu_unmap(
						mapped[--mapped_count], delta_base, delta_size);
				(void)guest_mem_set_committed(&impl->heap, old_committed);
				return (int32_t)impl->brk_current;
			}
			mapped[mapped_count++] = thread->cpu;
			if (impl->shared_address_space)
				break;
		}
		memset(impl->heap_page_protections + (old_committed / ARM32_PAGE_SIZE),
		       KIKI_CPU_READ | KIKI_CPU_WRITE,
		       delta_size / ARM32_PAGE_SIZE);
		impl->heap_committed_size = new_committed;
	} else if (new_committed < old_committed) {
		uint32_t delta_base = impl->brk_base + (uint32_t)new_committed;
		size_t delta_size = old_committed - new_committed;
		if (!process_has_region_headroom(impl, 2u))
			return (int32_t)impl->brk_current;
		kiki_cpu_t *unmapped[ARM32_LINUX_THREAD_MAX];
		size_t unmapped_count = 0;
		int shrink_failed = 0;
		for (arm32_linux_thread_t *thread = impl->threads; thread;
		     thread = thread->next) {
			if (kiki_cpu_unmap(thread->cpu, delta_base, delta_size) != KIKI_CPU_OK) {
				shrink_failed = 1;
				break;
			}
			unmapped[unmapped_count++] = thread->cpu;
			if (impl->shared_address_space)
				break;
		}
		if (!shrink_failed &&
		    guest_mem_set_committed(&impl->heap, new_committed) != 0)
			shrink_failed = 1;
		if (shrink_failed) {
			uint8_t *delta_prots =
				impl->heap_page_protections + (new_committed / ARM32_PAGE_SIZE);
			guest_mem_t delta_view = impl->heap;
			delta_view.base = delta_base;
			delta_view.size = delta_size;
			delta_view.host = (uint8_t *)impl->heap.host + new_committed;
			int rollback_failed = 0;
			while (unmapped_count) {
				kiki_cpu_t *cpu = unmapped[--unmapped_count];
				if (attach_memory_with_page_protections(
				        cpu, &delta_view, delta_prots) != 0)
					rollback_failed = 1;
			}
			if (rollback_failed) {
				host_mutex_lock(&impl->state_lock);
				if (impl->fault_error == KIKI_CPU_OK) {
					impl->fault_tid = impl->dispatch_thread
						? impl->dispatch_thread->tid : 0;
					impl->fault_pc = impl->dispatch_thread
						? impl->dispatch_thread->current_pc : 0;
					impl->fault_error = KIKI_CPU_BACKEND_ERROR;
				}
				request_process_stop_locked(impl);
				host_mutex_unlock(&impl->state_lock);
				wake_device_waiters_for_stop(impl, 1);
			}
			return (int32_t)impl->brk_current;
		}
		impl->heap_committed_size = new_committed;
	}
	impl->brk_current = requested;
	if (impl->boot_profile) {
		impl->boot_profile->brk_calls++;
		if (requested > impl->boot_profile->brk_peak)
			impl->boot_profile->brk_peak = requested;
	}
	return (int32_t)requested;
}

static int32_t sys_umask(arm32_linux_impl_t *impl, uint32_t mask)
{
	uint32_t previous = impl->creation_mask;
	/* Linux silently discards every bit outside the nine permission bits. */
	impl->creation_mask = mask & 0777u;
	return (int32_t)previous;
}

static int32_t sys_uname(arm32_linux_impl_t *impl, uint32_t destination)
{
	uint8_t uts[65u * 6u];
	const char *node = "spike2";
	const char *machine = "armv7l";
	memset(uts, 0, sizeof(uts));
	memcpy(uts + 65u * 0u, "Linux", 5);
	memcpy(uts + 65u * 1u, node, strlen(node));
	memcpy(uts + 65u * 2u, "3.10.0-kiki", 11);
	memcpy(uts + 65u * 3u, "#1", 2);
	memcpy(uts + 65u * 4u, machine, strlen(machine));
	memcpy(uts + 65u * 5u, "(none)", 6);
	return guest_write(impl, destination, uts, sizeof(uts)) == 0 ? 0 : -L_EFAULT;
}

static int synthetic_path_type(arm32_linux_impl_t *impl, const char *path)
{
	if (!strcmp(path, "/dev/null")) return FD_NULL;
	if (!strcmp(path, "/dev/zero")) return FD_ZERO;
	if (!strcmp(path, "/dev/random") || !strcmp(path, "/dev/urandom")) return FD_RANDOM;
	if (impl->spike2_uart && !strcmp(path, "/dev/ttymxc1")) return FD_SPIKE2_UART;
	if (impl->spike2_spi && !strcmp(path, "/dev/spidev1.0")) return FD_SPIKE2_SPI;
	if (impl->spike2_i2c && !strcmp(path, "/dev/i2c-1")) return FD_SPIKE2_I2C;
	if (impl->pcm_write && !strcmp(path, "/dev/kiki-audio")) return FD_KIKI_PCM;
	if (impl->cabinet_pcm_write && !strcmp(path, "/dev/kiki-audio-cabinet"))
		return FD_KIKI_PCM_CABINET;
	if ((impl->video_submit || impl->video_exchange) &&
	    !strcmp(path, "/dev/kiki-video")) return FD_KIKI_VIDEO;
	if (impl->gl_submit && !strcmp(path, "/dev/kiki-gl")) return FD_KIKI_GL;
	return FD_UNUSED;
}

/* The guest names each worker through /proc/self/task/<tid>/comm. The ARM32
 * VFS previously synthesized only /proc/self/exe, so pthread_setname_np
 * received ENOENT while starting the game workers. It also needs a small,
 * stable view of OS and power-monitor telemetry during native startup. Keep
 * this deliberately narrow and use the descriptor response buffer already
 * owned by Kiki GL. */
static int is_static_text_path(const char *guest)
{
	return !strcmp(guest, "/proc/sys/vm/overcommit_memory") ||
	       !strcmp(guest, "/sys/bus/iio/devices/iio:device0/in_power_frequency") ||
	       !strcmp(guest, "/sys/bus/iio/devices/iio:device0/in_power_input");
}

static int is_readonly_virtual_file(
	const arm32_linux_impl_t *impl, const char *guest)
{
	return is_static_text_path(guest) ||
	       guest_vfs_is_utc_localtime_fallback(&impl->vfs, guest);
}

static int is_virtual_directory_path(const char *guest)
{
	/* The game probes this optional Linux backlight class before falling back to
	 * its DRM path. Kiki has no hardware backlight, but an empty class directory
	 * is the kernel's normal representation when no backlight driver is bound. */
	return !strcmp(guest, "/sys/class/backlight");
}

static int is_gpio_sysfs_path(const char *guest)
{
	return guest && !strncmp(guest, "/sys/class/gpio/", 16);
}

static int is_virtual_text_path(
	arm32_linux_impl_t *impl, const char *guest)
{
	if (is_readonly_virtual_file(impl, guest))
		return 1;
	size_t length = strlen(guest);
	if (length <= 21 || strncmp(guest, "/proc/self/task/", 16) ||
	    strcmp(guest + length - 5, "/comm"))
		return 0;
	uint64_t tid = 0;
	for (size_t index = 16; index < length - 5; index++) {
		if (guest[index] < '0' || guest[index] > '9' ||
		    tid > (UINT32_MAX - (uint32_t)(guest[index] - '0')) / 10u)
			return 0;
		tid = tid * 10u + (uint32_t)(guest[index] - '0');
	}
	int found = 0;
	host_mutex_lock(&impl->state_lock);
	for (arm32_linux_thread_t *thread = impl->threads;
	     thread; thread = thread->next) {
		if (thread->tid == (uint32_t)tid && !thread->done) {
			found = 1;
			break;
		}
	}
	host_mutex_unlock(&impl->state_lock);
	return found;
}

static int duplicate_virtual_text(
	const char *text, size_t text_length, uint8_t **out, size_t *out_length)
{
	uint8_t *buffer = (uint8_t *)malloc(text_length ? text_length : 1u);
	if (!buffer)
		return 0;
	if (text_length)
		memcpy(buffer, text, text_length);
	*out = buffer;
	*out_length = text_length;
	return 1;
}

static int build_gpio_sysfs_text(
	const char *guest, uint8_t **out, size_t *out_length)
{
	if (!is_gpio_sysfs_path(guest))
		return 0;
	/* The shared Stern shim exposes every GPIO sysfs path through an in-memory
	 * fake descriptor. Writes are discarded; reads return these stable values.
	 * This never opens or mutates a host GPIO device. */
	const char *value = "";
	if (strstr(guest, "/value")) value = "0\n";
	else if (strstr(guest, "/direction")) value = "out\n";
	else if (strstr(guest, "/edge")) value = "none\n";
	else if (strstr(guest, "/active_low")) value = "0\n";
	return duplicate_virtual_text(value, strlen(value), out, out_length);
}

static int build_virtual_text(
	arm32_linux_impl_t *impl, const char *guest,
	uint8_t **out, size_t *out_length)
{
	if (!is_virtual_text_path(impl, guest))
		return 0;
	if (guest_vfs_is_utc_localtime_fallback(&impl->vfs, guest))
		return guest_vfs_copy_utc_localtime(out, out_length);
	if (!strcmp(guest, "/proc/sys/vm/overcommit_memory"))
		return duplicate_virtual_text("0\n", 2u, out, out_length);
	if (!strcmp(guest, "/sys/bus/iio/devices/iio:device0/in_power_frequency"))
		return duplicate_virtual_text("60\n", 3u, out, out_length);
	if (!strcmp(guest, "/sys/bus/iio/devices/iio:device0/in_power_input")) {
		host_mutex_lock(&impl->state_lock);
		uint32_t power_failed = impl->power_failed;
		host_mutex_unlock(&impl->state_lock);
		return power_failed
			? duplicate_virtual_text("1\n", 2u, out, out_length)
			: duplicate_virtual_text("0\n", 2u, out, out_length);
	}
	return duplicate_virtual_text("game\n", 5u, out, out_length);
}

static int is_spike2_game_sd_access_path(
	const arm32_linux_impl_t *impl, const char *path)
{
	return impl->spike2_game_sd_access_compat &&
	       (!strcmp(path, "/dev/mmcblk2p1") ||
	        !strcmp(path, "/connectivity/EULA") ||
	        !strcmp(path, "/connectivity/bm66"));
}

static int32_t sys_access(arm32_linux_impl_t *impl, uint32_t path_address)
{
	char raw[ARM32_LINUX_PATH_MAX], guest[ARM32_LINUX_PATH_MAX];
	char host[ARM32_LINUX_PATH_MAX];
	host_metadata_t metadata;
	if (guest_cstr(impl, path_address, raw, sizeof(raw)) != 0)
		return -L_EFAULT;
	if (is_spike2_game_sd_access_path(impl, raw)) {
		if (fs_trace_enabled())
			fprintf(
				stderr,
				"[arm32-fs] Spike 2 GameSD access path=%s\n",
				raw);
		return 0;
	}
	if (normalize_guest_path(impl, raw, guest, sizeof(guest)) != 0)
		return -L_ENAMETOOLONG;
	/* Preserve the reference shim's intentional asymmetry: direct open is
	 * intercepted below, while access/stat still observe no host sysfs node. */
	if (is_gpio_sysfs_path(guest))
		return -L_ENOENT;
	if (synthetic_path_type(impl, guest) != FD_UNUSED ||
	    !strcmp(guest, "/proc/self/exe") || is_virtual_text_path(impl, guest) ||
	    is_virtual_directory_path(guest))
		return 0;
	return resolve_existing(
		impl, guest, host, sizeof(host), &metadata, NULL) == 0 ? 0 : -L_ENOENT;
}

static int32_t sys_chmod(
	arm32_linux_impl_t *impl, uint32_t path_address, uint32_t requested_mode)
{
	char raw[ARM32_LINUX_PATH_MAX], guest[ARM32_LINUX_PATH_MAX];
	char host[ARM32_LINUX_PATH_MAX], resolved[ARM32_LINUX_PATH_MAX];
	host_metadata_t metadata, resolved_metadata;
	if (guest_cstr(impl, path_address, raw, sizeof(raw)) != 0)
		return -L_EFAULT;
	if (!raw[0])
		return -L_ENOENT;
	if (normalize_guest_path(impl, raw, guest, sizeof(guest)) != 0)
		return -L_ENAMETOOLONG;

	int mutable_path = mutable_state_path(
		impl, guest, host, sizeof(host)) == 0;
	if (mutable_path) errno = 0;
	char relative[ARM32_LINUX_PATH_MAX];
	int relative_ok = mutable_state_relative(
		guest, relative, sizeof(relative)) == 0;
	if (!mutable_path || !relative_ok) {
		if (synthetic_path_type(impl, guest) != FD_UNUSED ||
		    !strcmp(guest, "/proc/self/exe") ||
		    is_virtual_text_path(impl, guest) ||
		    is_virtual_directory_path(guest) ||
		    resolve_existing(impl, guest, resolved, sizeof(resolved),
		                     &resolved_metadata, NULL) == 0)
			return -L_EROFS;
		return -L_ENOENT;
	}
	if (guest_vfs_copy_up(&impl->vfs, guest, 1) != 0) {
		int metadata_error = errno;
		if (metadata_error != ENOENT)
			return linux_host_error();
		if (synthetic_path_type(impl, guest) != FD_UNUSED ||
		    !strcmp(guest, "/proc/self/exe") ||
		    is_virtual_text_path(impl, guest) ||
		    is_virtual_directory_path(guest) ||
		    resolve_existing(impl, guest, resolved, sizeof(resolved),
		                     &resolved_metadata, NULL) == 0)
			return -L_EROFS;
		return -L_ENOENT;
	}
	if (rooted_metadata(
	        &impl->vfs.state_fs, relative, 0, &metadata) != 0)
		return linux_host_error();

	uint32_t effective_mode =
		(metadata.mode & 0170000u) | (requested_mode & 07777u);
	if (!can_remember_mutable_mode(impl, guest))
		return -L_ENOSPC;
	if (kiki_host_fs_chmod(
	        &impl->vfs.state_fs, relative, effective_mode,
	        metadata.is_directory) != 0)
		return linux_host_error();
	if (guest_vfs_remember_mutable_mode_identity(
	        &impl->vfs, metadata.identity, effective_mode) != 0) {
		int saved = errno;
		(void)kiki_host_fs_chmod(
			&impl->vfs.state_fs, relative, metadata.mode,
			metadata.is_directory);
		errno = saved;
		return linux_host_error();
	}
	update_open_mutable_modes(impl, guest, effective_mode);
	if (fs_trace_enabled())
		fprintf(stderr,
		        "[arm32-fs] chmod raw=%s guest=%s host=%s mode=0%o -> 0\n",
		        raw, guest, host, effective_mode);
	return 0;
}

static int32_t sys_mkdir(
	arm32_linux_impl_t *impl, uint32_t path_address, uint32_t requested_mode)
{
	char raw[ARM32_LINUX_PATH_MAX], guest[ARM32_LINUX_PATH_MAX];
	char host[ARM32_LINUX_PATH_MAX];
	host_metadata_t metadata;
	if (guest_cstr(impl, path_address, raw, sizeof(raw)) != 0)
		return -L_EFAULT;
	if (normalize_guest_path(impl, raw, guest, sizeof(guest)) != 0)
		return -L_ENAMETOOLONG;
	if (resolve_existing(
	        impl, guest, host, sizeof(host), &metadata, NULL) == 0)
		return -L_EEXIST;
	if (mutable_state_path(impl, guest, host, sizeof(host)) != 0)
		return -L_EROFS;
	char relative[ARM32_LINUX_PATH_MAX];
	if (mutable_state_relative(guest, relative, sizeof(relative)) != 0)
		return -L_EROFS;
	uint32_t effective_mode =
		0040000u | ((requested_mode & 0777u) & ~impl->creation_mask);
	if (guest_vfs_ensure_mutable_parents(&impl->vfs, guest) != 0)
		return linux_host_error();
	if (guest_vfs_prepare_new_mutable_path(
	        &impl->vfs, guest, 1) != 0)
		return linux_host_error();
	if (kiki_host_fs_mkdir(&impl->vfs.state_fs, relative, effective_mode) != 0)
		return linux_host_error();
	if (kiki_host_fs_chmod(
	        &impl->vfs.state_fs, relative, effective_mode, 1) != 0) {
		int32_t result = linux_host_error();
		(void)kiki_host_fs_rmdir(&impl->vfs.state_fs, relative);
		return result;
	}
	if (guest_vfs_remember_mutable_mode(
	        &impl->vfs, guest, effective_mode) != 0) {
		int32_t result = linux_host_error();
		(void)kiki_host_fs_rmdir(&impl->vfs.state_fs, relative);
		return result;
	}
	if (guest_vfs_clear_whiteout(&impl->vfs, guest) != 0) {
		int32_t result = linux_host_error();
		(void)guest_vfs_forget_mutable_mode(&impl->vfs, guest);
		(void)kiki_host_fs_rmdir(&impl->vfs.state_fs, relative);
		return result;
	}
	if (fs_trace_enabled())
		fprintf(stderr,
		        "[arm32-fs] mkdir raw=%s guest=%s host=%s mode=0%o -> 0\n",
		        raw, guest, host, effective_mode);
	return 0;
}

static int32_t sys_unlink(arm32_linux_impl_t *impl, uint32_t path_address)
{
	char raw[ARM32_LINUX_PATH_MAX];
	char guest[ARM32_LINUX_PATH_MAX];
	char host[ARM32_LINUX_PATH_MAX];
	host_metadata_t metadata;
	if (guest_cstr(impl, path_address, raw, sizeof(raw)) != 0)
		return -L_EFAULT;
	if (normalize_guest_path(impl, raw, guest, sizeof(guest)) != 0)
		return -L_ENAMETOOLONG;
	if (mutable_state_path(impl, guest, host, sizeof(host)) != 0)
		return -L_EROFS;
	char relative[ARM32_LINUX_PATH_MAX];
	if (mutable_state_relative(guest, relative, sizeof(relative)) != 0)
		return -L_EROFS;
	enum host_fs_origin origin = HOST_FS_NONE;
	if (guest_vfs_resolve_nofollow(
	        &impl->vfs, guest, host, sizeof(host), &metadata, &origin) != 0)
		return linux_host_error();
	if (metadata.is_directory)
		return -L_EISDIR;
	if (origin == HOST_FS_STATE) {
		if (guest_vfs_unlink_state(
		        &impl->vfs, guest, relative, 0) != 0)
			return linux_host_error();
	} else if (guest_vfs_set_whiteout(&impl->vfs, guest) != 0) {
		return linux_host_error();
	}
	if (fs_trace_enabled())
		fprintf(stderr,
		        "[arm32-fs] unlink raw=%s guest=%s host=%s -> 0\n",
		        raw, guest, host);
	return 0;
}

static int32_t sys_rename(
	arm32_linux_impl_t *impl, uint32_t source_address,
	uint32_t destination_address)
{
	char source_raw[ARM32_LINUX_PATH_MAX];
	char destination_raw[ARM32_LINUX_PATH_MAX];
	char source_guest[ARM32_LINUX_PATH_MAX];
	char destination_guest[ARM32_LINUX_PATH_MAX];
	char source_host[ARM32_LINUX_PATH_MAX];
	char destination_host[ARM32_LINUX_PATH_MAX];
	host_metadata_t source_metadata;
	host_metadata_t destination_metadata;
	if (guest_cstr(
	        impl, source_address,
	        source_raw, sizeof(source_raw)) != 0 ||
	    guest_cstr(
	        impl, destination_address,
	        destination_raw, sizeof(destination_raw)) != 0)
		return -L_EFAULT;
	if (normalize_guest_path(
	        impl, source_raw,
	        source_guest, sizeof(source_guest)) != 0 ||
	    normalize_guest_path(
	        impl, destination_raw,
	        destination_guest, sizeof(destination_guest)) != 0)
		return -L_ENAMETOOLONG;
	if (mutable_state_path(
	        impl, source_guest,
	        source_host, sizeof(source_host)) != 0 ||
	    mutable_state_path(
	        impl, destination_guest,
	        destination_host, sizeof(destination_host)) != 0)
		return -L_EROFS;
	char source_relative[ARM32_LINUX_PATH_MAX];
	char destination_relative[ARM32_LINUX_PATH_MAX];
	if (mutable_state_relative(
	        source_guest, source_relative, sizeof(source_relative)) != 0 ||
	    mutable_state_relative(
	        destination_guest, destination_relative,
	        sizeof(destination_relative)) != 0)
		return -L_EROFS;
	enum host_fs_origin source_origin = HOST_FS_NONE;
	enum host_fs_origin destination_origin = HOST_FS_NONE;
	if (guest_vfs_resolve_nofollow(
	        &impl->vfs, source_guest, source_host, sizeof(source_host),
	        &source_metadata, &source_origin) != 0)
		return linux_host_error();
	if (source_metadata.is_directory)
		return -L_EISDIR;
	int destination_exists = guest_vfs_resolve_nofollow(
	        &impl->vfs, destination_guest, destination_host,
	        sizeof(destination_host), &destination_metadata,
	        &destination_origin) == 0;
	if (destination_exists && destination_metadata.is_directory)
		return -L_EISDIR;
	if (strcmp(source_guest, destination_guest) == 0)
		return 0;
	if (source_origin != HOST_FS_STATE &&
	    guest_vfs_copy_up(&impl->vfs, source_guest, 0) != 0)
		return linux_host_error();
	if (rooted_metadata(
	        &impl->vfs.state_fs, source_relative, 0,
	        &source_metadata) != 0)
		return linux_host_error();
	if (guest_vfs_load_mutable_mode(
	        &impl->vfs, source_guest, source_metadata.mode,
	        &source_metadata.mode) != 0)
		return linux_host_error();
	if (guest_vfs_ensure_mutable_parents(
	        &impl->vfs, destination_guest) != 0)
		return linux_host_error();
	int renamed = guest_vfs_rename_state(
	        &impl->vfs, source_guest, destination_guest,
	        source_relative, destination_relative,
	        source_metadata.mode, 0, 1);
	if (renamed < 0)
		return linux_host_error();
	if (renamed)
		transfer_mutable_identity(
			impl, source_guest, destination_guest,
			source_metadata.mode);
	if (fs_trace_enabled())
		fprintf(stderr,
		        "[arm32-fs] rename raw=%s -> %s guest=%s -> %s "
		        "host=%s -> %s mode=0%o -> 0\n",
		        source_raw, destination_raw,
		        source_guest, destination_guest,
		        source_host, destination_host, source_metadata.mode);
	return 0;
}

static void summarize_open_failure(const open_failure_t *entry)
{
	if (entry->repeats)
		(void)kiki_run_log_printf("open_failures.log",
			"[open-failures] suppressed %llu repeats of %s (%d) guest=[%s] raw=[%s] flags=0x%x\n",
			(unsigned long long)entry->repeats, entry->reason, entry->result,
			entry->paths, entry->paths + strlen(entry->paths) + 1, entry->flags);
}

static int32_t log_open_failure(arm32_linux_impl_t *impl,
	const char *guest, const char *raw, uint32_t flags,
	const char *reason, int32_t result)
{
	if (!impl->debug_logs) return result;
	/* Under the guest lock. Only collapse exact repeats, never the open itself.
	 * Oversized paths bypass the cache rather than matching on a prefix. */
	size_t g = strlen(guest) + 1, r = strlen(raw) + 1;
	if (g + r <= sizeof(impl->open_failures[0].paths)) {
		const unsigned capacity = sizeof(impl->open_failures) / sizeof(impl->open_failures[0]);
		for (unsigned i = 0; i < capacity; ++i) {
			open_failure_t *prior = &impl->open_failures[i];
			if (!prior->reason) break;
			if (prior->flags == flags && prior->result == result &&
			    !strcmp(prior->reason, reason) && !strcmp(prior->paths, guest) &&
			    !strcmp(prior->paths + g, raw)) {
				prior->repeats++;
				return result;
			}
		}
		open_failure_t *entry = &impl->open_failures[impl->next_open_failure++ % capacity];
		summarize_open_failure(entry);
		entry->reason = reason;
		entry->flags = flags;
		entry->result = result;
		entry->repeats = 0;
		memcpy(entry->paths, guest, g);
		memcpy(entry->paths + g, raw, r);
	}
	(void)kiki_run_log_printf(
		"open_failures.log",
		"FAIL %s (%d) guest=[%s] raw=[%s] flags=0x%x\n",
		reason, result, guest, raw, flags);
	return result;
}

typedef struct {
	uint64_t io_start, lookup_done, open_done;
	kiki_host_fs_image_read_t image;
} read_open_times_t;

typedef struct {
	kiki_cpu_t *cpu;
	arm32_linux_thread_t *thread;
	uint64_t started;
	uint32_t kind;
} host_io_wait_t;

static host_io_wait_t begin_io_wait(arm32_linux_impl_t *impl, uint32_t kind)
{
	host_io_wait_t wait = {impl->dispatch_cpu, impl->dispatch_thread,
		boot_profile_wait_enter(impl, 0, 1), kind};
	arm32_boot_profile_t *bp = impl->boot_profile;
	if (bp && bp->start_ns && wait.started) {
		uint64_t us = (wait.started - bp->start_ns) / UINT64_C(1000);
		if (kind == ARM32_BOOT_WAIT_VIDEO && !bp->first_video_write_us)
			bp->first_video_write_us = us;
		if (kind == ARM32_BOOT_WAIT_GL && !bp->first_gl_submit_us)
			bp->first_gl_submit_us = us;
	}
	if (wait.thread) {
		thread_begin_explicit_wait(wait.thread, ARM32_LINUX_THREAD_WAIT_POLL);
		bql_unlock(impl);
	}
	return wait;
}

static void end_io_wait(arm32_linux_impl_t *impl, host_io_wait_t wait)
{
	int saved = errno;
	boot_profile_wait_exit(impl, wait.thread, wait.kind,
		wait.thread ? wait.thread->current_pc : 0u, wait.started, 0, 1, wait.thread != NULL);
	if (wait.thread)
		reacquire_guest_execution_after_explicit_wait(impl, wait.thread, wait.cpu);
	errno = saved;
}

/* The caller resolved aliases and writable overrides under the guest lock.
 * Use stable roots and private buffers while other guest threads run. */
static FILE *finish_read_open(const guest_vfs_t *vfs, const char *resolved,
	char *host, size_t capacity, host_metadata_t *metadata,
	enum host_fs_origin *origin, kiki_host_fs_extent_t *extent,
	read_open_times_t *times)
{
	if (*origin == HOST_FS_STATE) {
		if (times->image.now_ms) times->lookup_done = host_now_ms();
		return guest_vfs_open_state_read(vfs, resolved, metadata, extent);
	}
	const char *relative = guest_vfs_resolve_image_read(
		vfs, resolved, host, capacity, metadata, origin, &times->image);
	if (times->image.now_ms)
		times->lookup_done = times->image.started_ms ? times->image.started_ms : host_now_ms();
	if (times->image.opened) return times->image.file;
	if (!relative || metadata->is_directory)
		return NULL;
	const kiki_host_fs_root_t *root = *origin == HOST_FS_GAME
		? &vfs->game_fs : &vfs->sysroot_fs;
	return kiki_host_fs_open_extent(root, relative, 1, "rb", extent);
}

static int32_t open_guest_path(arm32_linux_impl_t *impl, const char *raw,
	const char *guest, uint32_t flags, uint32_t requested_mode,
	read_open_times_t *times)
{
	char host[ARM32_LINUX_PATH_MAX];
	host_metadata_t metadata;
	uint64_t bp_open_start = impl->boot_profile
		? monotonic_nanoseconds() : 0u;
	if (bp_open_start) {
		impl->boot_profile->open_calls++;
		if (!impl->boot_profile->first_open_us && impl->boot_profile->start_ns)
			impl->boot_profile->first_open_us =
				(bp_open_start - impl->boot_profile->start_ns) / UINT64_C(1000);
		if (!impl->boot_profile->first_so_open_us && impl->boot_profile->start_ns &&
		    strstr(guest, ".so") != NULL)
			impl->boot_profile->first_so_open_us =
				(bp_open_start - impl->boot_profile->start_ns) / UINT64_C(1000);
	}
	int fd = allocate_fd(impl);
	if (fd < 0)
		return -L_EMFILE;
	int type = synthetic_path_type(impl, guest);
	if (type != FD_UNUSED) {
		if (bp_open_start && type == FD_KIKI_GL &&
		    !impl->boot_profile->first_gl_open_us && impl->boot_profile->start_ns)
			impl->boot_profile->first_gl_open_us =
				(bp_open_start - impl->boot_profile->start_ns) / UINT64_C(1000);
		impl->fds[fd].type = type;
		impl->fds[fd].flags = flags & ~ARM32_O_CLOEXEC;
		impl->fds[fd].descriptor_flags =
			(flags & ARM32_O_CLOEXEC) ? 1u : 0u;
		impl->fds[fd].inode = inode_for_path(guest);
		impl->fds[fd].mode = 0020666u;
		copy_text(impl->fds[fd].guest_path, sizeof(impl->fds[fd].guest_path), guest);
		if (type == FD_SPIKE2_UART && uart_trace_enabled(impl))
			fprintf(stderr,
			        "[arm32-uart] open path=/dev/ttymxc1 flags=0x%x fd=%d\n",
			        flags, fd);
		if (fs_trace_enabled())
			fprintf(stderr, "[arm32-fs] open raw=%s guest=%s flags=0x%x -> fd=%d synthetic=%d\n",
			        raw, guest, flags, fd, type);
		return fd;
	}
	uint8_t *proc_buffer = NULL;
	size_t proc_length = 0;
	if (build_gpio_sysfs_text(guest, &proc_buffer, &proc_length)) {
		impl->fds[fd].type = FD_GPIO_SYSFS;
		impl->fds[fd].flags = flags & ~ARM32_O_CLOEXEC;
		impl->fds[fd].descriptor_flags =
			(flags & ARM32_O_CLOEXEC) ? 1u : 0u;
		impl->fds[fd].inode = inode_for_path(guest);
		impl->fds[fd].mode = 0100444u;
		impl->fds[fd].gl_response = proc_buffer;
		impl->fds[fd].gl_response_length = proc_length;
		impl->fds[fd].gl_response_offset = 0;
		copy_text(impl->fds[fd].guest_path,
		          sizeof(impl->fds[fd].guest_path), guest);
		return fd;
	}
	if (is_virtual_text_path(impl, guest)) {
		if (!build_virtual_text(impl, guest, &proc_buffer, &proc_length))
			return -L_ENOMEM;
		if (is_readonly_virtual_file(impl, guest) &&
		    ((flags & 3u) != 0 ||
		     (flags & (0100u | 01000u | 02000u)) != 0)) {
			free(proc_buffer);
			return log_open_failure(impl,
				guest, raw, flags, "EROFS(virtual-read-only)", -L_EROFS);
		}
		impl->fds[fd].type = FD_PROC_TEXT;
		impl->fds[fd].flags = flags & ~ARM32_O_CLOEXEC;
		impl->fds[fd].descriptor_flags =
			(flags & ARM32_O_CLOEXEC) ? 1u : 0u;
		impl->fds[fd].inode = inode_for_path(guest);
		impl->fds[fd].mode = 0100644u;
		impl->fds[fd].gl_response = proc_buffer;
		impl->fds[fd].gl_response_length = proc_length;
		impl->fds[fd].gl_response_offset = 0;
		copy_text(impl->fds[fd].guest_path,
		          sizeof(impl->fds[fd].guest_path), guest);
		return fd;
	}
	if (is_virtual_directory_path(guest)) {
		if ((flags & 3u) != 0 || (flags & (0100u | 01000u | 02000u)) != 0)
			return log_open_failure(impl,
				guest, raw, flags, "EISDIR(virtual-directory)", -L_EISDIR);
		arm32_directory_t *directory = NULL;
		int32_t result = guest_vfs_empty_directory(guest, &directory);
		if (result != 0)
			return result;
		impl->fds[fd].type = FD_HOST_DIRECTORY;
		impl->fds[fd].directory = directory;
		impl->fds[fd].flags = flags & ~ARM32_O_CLOEXEC;
		impl->fds[fd].descriptor_flags =
			(flags & ARM32_O_CLOEXEC) ? 1u : 0u;
		impl->fds[fd].inode = inode_for_path(guest);
		impl->fds[fd].mode = 0040555u;
		copy_text(impl->fds[fd].guest_path,
		          sizeof(impl->fds[fd].guest_path), guest);
		return fd;
	}
	uint32_t access_mode = flags & 3u;
	int writable = access_mode != 0 ||
	               (flags & (0100u | 01000u | 02000u)) != 0;
	int mutable_path = writable && mutable_state_path(
		impl, guest, host, sizeof(host)) == 0;
	char mutable_relative[ARM32_LINUX_PATH_MAX];
	int has_mutable_relative = writable && mutable_state_relative(
		guest, mutable_relative, sizeof(mutable_relative)) == 0;
	if (writable && !mutable_path) {
		if (!(flags & 0100u) &&
		    resolve_existing(
		        impl, guest, host, sizeof(host), &metadata, NULL) != 0) {
			host_mutex_lock(&impl->state_lock);
			(void)copy_text(
				impl->last_missing_open,
				sizeof(impl->last_missing_open), guest);
			host_mutex_unlock(&impl->state_lock);
			if (fs_trace_enabled())
				fprintf(stderr, "[arm32-fs] open raw=%s guest=%s flags=0x%x -> -ENOENT cwd=%s\n",
				        raw, guest, flags, impl->vfs.cwd);
			return log_open_failure(impl,
				guest, raw, flags, "ENOENT(writable-create)", -L_ENOENT);
		}
		if (fs_trace_enabled())
			fprintf(stderr, "[arm32-fs] open raw=%s guest=%s flags=0x%x -> -EROFS\n",
			        raw, guest, flags);
		return log_open_failure(impl,
			guest, raw, flags, "EROFS(read-only-fs)", -L_EROFS);
	}
	uint64_t bp_resolve_start = bp_open_start ? monotonic_nanoseconds() : 0u;
	int exists;
	enum host_fs_origin origin = HOST_FS_NONE;
	kiki_host_fs_extent_t extent = {0};
	FILE *file = NULL;
	if (writable) {
		exists = resolve_existing(
			impl, guest, host, sizeof(host), &metadata, &origin) == 0;
		if (exists && origin != HOST_FS_STATE) {
			if (guest_vfs_copy_up(&impl->vfs, guest, 1) != 0)
				return linux_host_error();
			if (resolve_existing(
			        impl, guest, host, sizeof(host),
			        &metadata, &origin) != 0 ||
			    origin != HOST_FS_STATE)
				return linux_host_error();
		}
		origin = HOST_FS_STATE;
	} else if (flags & ARM32_O_DIRECTORY) {
		exists = resolve_existing(
			impl, guest, host, sizeof(host), &metadata, &origin) == 0;
	} else {
		char resolved[GUEST_VFS_PATH_MAX];
		exists = guest_vfs_prepare_read(&impl->vfs, guest, host, sizeof(host),
			&metadata, &origin, resolved) >= 0;
		if (exists) {
			host_io_wait_t wait = begin_io_wait(impl, ARM32_BOOT_WAIT_IO_INDEF);
			if (impl->debug_logs) times->io_start = host_now_ms();
			file = finish_read_open(&impl->vfs, resolved, host, sizeof(host),
				&metadata, &origin, &extent, times);
			if (impl->debug_logs) times->open_done = host_now_ms();
			end_io_wait(impl, wait);
			exists = origin != HOST_FS_NONE;
			/* Another worker could have allocated our tentative slot. */
			if (exists && impl->fds[fd].type != FD_UNUSED) {
				fd = allocate_fd(impl);
				if (fd < 0) {
					if (file) fclose(file);
					return -L_EMFILE;
				}
			}
		}
	}
	uint64_t bp_resolve_end = bp_resolve_start ? monotonic_nanoseconds() : 0u;
	if (!exists) {
		if (!(flags & 0100u)) { /* O_CREAT */
			host_mutex_lock(&impl->state_lock);
			(void)copy_text(
				impl->last_missing_open, sizeof(impl->last_missing_open), guest);
			host_mutex_unlock(&impl->state_lock);
			if (fs_trace_enabled())
				fprintf(stderr, "[arm32-fs] open raw=%s guest=%s flags=0x%x -> -ENOENT cwd=%s\n",
				        raw, guest, flags, impl->vfs.cwd);
			int32_t rc = log_open_failure(impl,
				guest, raw, flags, "ENOENT(readonly)", -L_ENOENT);
			if (bp_open_start) {
				uint64_t now = monotonic_nanoseconds();
				impl->boot_profile->enoent_count++;
				impl->boot_profile->enoent_ns += now - bp_open_start;
				impl->boot_profile->open_ns += now - bp_open_start;
			}
			return rc;
		}
	} else if (metadata.is_directory) {
		if (writable)
			return log_open_failure(impl,
				guest, raw, flags, "EISDIR(writable-dir)", -L_EISDIR);
		arm32_directory_t *directory = NULL;
		int32_t result = open_directory(
			impl, guest, origin, &directory);
		if (result != 0)
			return result;
		impl->fds[fd].type = FD_HOST_DIRECTORY;
		impl->fds[fd].directory = directory;
		impl->fds[fd].flags = flags & ~ARM32_O_CLOEXEC;
		impl->fds[fd].descriptor_flags =
			(flags & ARM32_O_CLOEXEC) ? 1u : 0u;
		impl->fds[fd].inode = inode_for_path(guest);
		impl->fds[fd].mode = metadata.mode;
		copy_text(
			impl->fds[fd].guest_path,
			sizeof(impl->fds[fd].guest_path), guest);
		if (fs_trace_enabled())
			fprintf(stderr,
			        "[arm32-fs] open raw=%s guest=%s host=%s flags=0x%x "
			        "-> fd=%d directory entries=%llu\n",
			        raw, guest, host, flags, fd,
			        (unsigned long long)directory->count);
		return fd;
	}
	if (flags & ARM32_O_DIRECTORY) {
		if (!impl->debug_logs && !bp_open_start) return -L_ENOTDIR;
		uint64_t bp_log_start = bp_open_start ? monotonic_nanoseconds() : 0u;
		int32_t rc = -L_ENOTDIR;
		if (impl->suppressed_enotdir_opens < 8u) {
			rc = log_open_failure(impl,
				guest, raw, flags, "ENOTDIR(O_DIRECTORY)", -L_ENOTDIR);
		}
		impl->suppressed_enotdir_opens++;
		if (bp_open_start) {
			uint64_t now = monotonic_nanoseconds();
			impl->boot_profile->enotdir_count++;
			impl->boot_profile->enotdir_resolve_ns +=
				bp_resolve_end >= bp_resolve_start ? bp_resolve_end - bp_resolve_start : 0u;
			impl->boot_profile->enotdir_log_ns += now - bp_log_start;
			impl->boot_profile->open_ns += now - bp_open_start;
			if (impl->boot_profile->start_ns)
				impl->boot_profile->last_enotdir_us =
					(now - impl->boot_profile->start_ns) / UINT64_C(1000);
		}
		return rc;
	}
	int nv_regular = writable && is_nv_regular_path(guest);
	if (exists && nv_regular && (flags & 0100u) && access_mode != 0 &&
	    (metadata.mode & 0222u) == 0) {
		/* Stern SafeFile create calls do not reliably carry their variadic mode
		 * register. Real Spike2 runs as root and can rewrite the resulting 0000
		 * generation; normalize only that exact state-owned O_CREAT rewrite. */
		uint32_t repaired_mode = 0100644u;
		uint32_t previous_mode = metadata.mode;
		if (kiki_host_fs_chmod(
		        &impl->vfs.state_fs, mutable_relative,
		        repaired_mode, 0) != 0)
			return linux_host_error();
		if (guest_vfs_remember_mutable_mode_identity(
		        &impl->vfs, metadata.identity, repaired_mode) != 0) {
			int saved = errno;
			(void)kiki_host_fs_chmod(
				&impl->vfs.state_fs, mutable_relative,
				previous_mode, 0);
			errno = saved;
			return linux_host_error();
		}
		metadata.mode = repaired_mode;
		update_open_mutable_modes(impl, guest, repaired_mode);
	}
	const char *mode;
	if (access_mode == 0) {
		mode = "rb";
	} else if (!exists || (flags & 01000u)) { /* O_TRUNC */
		mode = access_mode == 1 ? "wb" : "w+b";
	} else {
		mode = "r+b";
	}
	if (writable && !exists && has_mutable_relative && (flags & 0100u) &&
	    guest_vfs_ensure_mutable_parents(&impl->vfs, guest) != 0)
		return linux_host_error();
	if (writable && !exists && has_mutable_relative && (flags & 0100u) &&
	    guest_vfs_prepare_new_mutable_path(
	        &impl->vfs, guest, 0) != 0)
		return linux_host_error();
	if (writable)
		file = kiki_host_fs_open(&impl->vfs.state_fs, mutable_relative, 0, mode);
	if (!file && !exists && (flags & 02000u))
		file = kiki_host_fs_open(
			&impl->vfs.state_fs, mutable_relative, 0,
			access_mode == 1 ? "ab" : "a+b");
	if (!file) {
		int32_t result = linux_host_error();
		if (fs_trace_enabled())
			fprintf(stderr, "[arm32-fs] open raw=%s guest=%s host=%s flags=0x%x -> %d\n",
			        raw, guest, host, flags, result);
		return log_open_failure(impl,
			guest, raw, flags, "host_open_failed", result);
	}
	uint32_t effective_mode = exists ? metadata.mode :
		(nv_regular ? 0100644u :
		 (0100000u | ((requested_mode & 0777u) & ~impl->creation_mask)));
	if (!exists && kiki_host_fs_chmod(
	        &impl->vfs.state_fs, mutable_relative,
	        effective_mode, 0) != 0) {
		int32_t result = linux_host_error();
		fclose(file);
		(void)kiki_host_fs_unlink(&impl->vfs.state_fs, mutable_relative);
		return result;
	}
	if (!exists && guest_vfs_remember_mutable_mode(
	        &impl->vfs, guest, effective_mode) != 0) {
		int32_t result = linux_host_error();
		fclose(file);
		(void)kiki_host_fs_unlink(
			&impl->vfs.state_fs, mutable_relative);
		return result;
	}
	if (!exists && guest_vfs_clear_whiteout(&impl->vfs, guest) != 0) {
		int32_t result = linux_host_error();
		fclose(file);
		(void)kiki_host_fs_unlink(&impl->vfs.state_fs, mutable_relative);
		forget_mutable_mode(impl, guest);
		return result;
	}
	impl->fds[fd].type = FD_HOST_FILE;
	impl->fds[fd].file = file;
	impl->fds[fd].file_id = ++impl->next_file_id;
	impl->fds[fd].file_extent = extent;
	if (extent.bounded)
		impl->fds[fd].file_metadata = metadata;
	if (flags & 02000u)
		(void)fd_stream_seek(&impl->fds[fd], 0, SEEK_END);
	impl->fds[fd].flags = flags & ~ARM32_O_CLOEXEC;
	impl->fds[fd].descriptor_flags =
		(flags & ARM32_O_CLOEXEC) ? 1u : 0u;
	impl->fds[fd].inode = inode_for_path(guest);
	impl->fds[fd].mode = effective_mode;
	copy_text(impl->fds[fd].guest_path, sizeof(impl->fds[fd].guest_path), guest);
	if (fs_trace_enabled()) {
		kiki_host_fs_metadata_t info;
		if (times->image.opened && !kiki_host_fs_stream_metadata(file, &info))
			metadata.size = info.size;
		fprintf(stderr, "[arm32-fs] open raw=%s guest=%s host=%s flags=0x%x -> fd=%d size=%llu\n",
		        raw, guest, host, flags, fd,
		        (unsigned long long)(exists ? metadata.size : 0));
	}
	if (bp_open_start)
		impl->boot_profile->open_ns += monotonic_nanoseconds() - bp_open_start;
	return fd;
}

static int32_t sys_open(arm32_linux_impl_t *impl, uint32_t path_address,
	uint32_t flags, uint32_t requested_mode)
{
	char raw[ARM32_LINUX_PATH_MAX], guest[ARM32_LINUX_PATH_MAX];
	if (guest_cstr(impl, path_address, raw, sizeof(raw)) != 0)
		return -L_EFAULT;
	if (normalize_guest_path(impl, raw, guest, sizeof(guest)) != 0)
		return -L_ENAMETOOLONG;

	/* Keep ordinary opens silent and only record the guest-side name. */
	read_open_times_t times = {0};
	if (!impl->debug_logs)
		return open_guest_path(impl, raw, guest, flags, requested_mode, &times);
	times.image.now_ms = host_now_ms;
	const uint64_t started = host_now_ms();
	int32_t result = open_guest_path(impl, raw, guest, flags, requested_mode, &times);
	const uint64_t finished = host_now_ms();
	const uint64_t elapsed = finished - started;
	if (elapsed >= 250) {
		int saved = errno;
		for (char *p = guest; *p; ++p)
			if ((unsigned char)*p < 0x20) *p = '?';
		(void)kiki_run_log_printf("runtime.log",
			"[arm32-open] slow elapsed_ms=%llu result=%d flags=0x%x guest=[%s] "
			"tid=%u unlocked=%d before_ms=%llu lookup_ms=%llu open_ms=%llu finish_ms=%llu "
			"nt_create_ms=%llu root_path_ms=%llu file_path_ms=%llu fallback_path_ms=%llu "
			"osfhandle_ms=%llu fdopen_ms=%llu\n",
			(unsigned long long)elapsed, result, flags, guest,
			impl->dispatch_thread ? impl->dispatch_thread->tid : 0u,
			times.io_start != 0 && impl->dispatch_thread != NULL,
			(unsigned long long)(times.io_start ? times.io_start - started : elapsed),
			(unsigned long long)(times.lookup_done - times.io_start),
			(unsigned long long)(times.open_done - times.lookup_done),
			(unsigned long long)(times.open_done ? finished - times.open_done : 0),
			(unsigned long long)times.image.create_ms, (unsigned long long)times.image.root_ms,
			(unsigned long long)times.image.path_ms, (unsigned long long)times.image.fallback_ms,
			(unsigned long long)times.image.descriptor_ms, (unsigned long long)times.image.stream_ms);
		errno = saved;
	}
	return result;
}

static int32_t sys_openat(
	arm32_linux_impl_t *impl, int directory_fd, uint32_t path_address,
	uint32_t flags, uint32_t requested_mode)
{
	char raw[ARM32_LINUX_PATH_MAX];
	if (guest_cstr(impl, path_address, raw, sizeof(raw)) != 0)
		return -L_EFAULT;
	/* Absolute paths ignore dirfd. Jessie glob uses AT_FDCWD for its absolute
	 * NVM directory. Relative traversal from an opened directory is deliberately
	 * outside this bounded phase and fails closed instead of escaping a VFS root. */
	if (raw[0] == '/' || directory_fd == ARM32_AT_FDCWD)
		return sys_open(impl, path_address, flags, requested_mode);
	if (directory_fd < 0 || directory_fd >= ARM32_LINUX_FD_MAX ||
	    impl->fds[directory_fd].type == FD_UNUSED)
		return -L_EBADF;
	if (impl->fds[directory_fd].type == FD_HOST_DIRECTORY)
		return -L_ENOSYS;
	return -L_ENOTDIR;
}

static void release_gl_response(arm32_fd_t *entry)
{
	if (!entry)
		return;
	free(entry->gl_response);
	entry->gl_response = NULL;
	entry->gl_response_length = 0;
	entry->gl_response_offset = 0;
}

static void release_http_stream(arm32_fd_t *entry);

/* read/pread own the stream until the last copy (and pread's rewind).
 * Only users of that descriptor wait. Waiting releases the BQL too. */
static int fd_ready(arm32_linux_impl_t *impl, int fd)
{
	if ((unsigned)fd >= ARM32_LINUX_FD_MAX) return 0;
	arm32_fd_t *entry = &impl->fds[fd];
	if (!entry->reading) return entry->type != FD_UNUSED;
	uint64_t id = entry->file_id;
	arm32_linux_thread_t *thread = impl->dispatch_thread;
	kiki_cpu_t *cpu = impl->dispatch_cpu;
	thread_begin_explicit_wait(thread, ARM32_LINUX_THREAD_WAIT_POLL);
	impl->read_waiters++;
	/* The condition wait releases the BQL. Exclude sleep from both intervals. */
	bql_operation_t owner = impl->bql_owner;
	if (impl->debug_logs) bql_record(impl, owner, host_now_ms(), 0);
	while (entry->reading && entry->file_id == id)
		host_cond_wait(&impl->read_done, &impl->bql);
	if (impl->debug_logs) {
		owner.started_ms = host_now_ms();
		impl->bql_owner = owner;
	}
	impl->read_waiters--;
	impl->dispatch_thread = thread;
	impl->dispatch_cpu = cpu;
	thread_end_explicit_wait(thread);
	return entry->type == FD_HOST_FILE && entry->file_id == id;
}

static int32_t sys_close(arm32_linux_impl_t *impl, int fd)
{
	if (!fd_ready(impl, fd))
		return -L_EBADF;
	if (fd < 3)
		return 0;
	if (impl->fds[fd].type == FD_SPIKE2_UART) {
		host_mutex_lock(&impl->uart_lock);
		signal_uart_ready_locked(impl);
		signal_node_request_space_locked(impl);
		host_mutex_unlock(&impl->uart_lock);
	}
	if (impl->fds[fd].type == FD_HOST_FILE && impl->fds[fd].file)
		fclose(impl->fds[fd].file);
	if (impl->fds[fd].type == FD_HOST_DIRECTORY)
		destroy_directory(impl->fds[fd].directory);
	if (impl->fds[fd].type == FD_EVENTFD)
		release_eventfd(impl->fds[fd].eventfd);
	if (impl->fds[fd].type == FD_HTTP_STREAM)
		release_http_stream(&impl->fds[fd]);
	if (impl->fds[fd].type == FD_LOCAL_STREAM)
		release_fd_local_stream(impl, impl->fds[fd].local_stream);
	if (impl->fds[fd].type == FD_LOCAL_SOCKET)
		release_listener_pending(impl, &impl->fds[fd]);
	if (impl->fds[fd].type == FD_KIKI_GL ||
	    impl->fds[fd].type == FD_KIKI_VIDEO ||
	    impl->fds[fd].type == FD_PROC_TEXT ||
	    impl->fds[fd].type == FD_GPIO_SYSFS ||
	    impl->fds[fd].type == FD_NETLINK_ROUTE)
		release_gl_response(&impl->fds[fd]);
	uint32_t closed_type = (uint32_t)impl->fds[fd].type;
	memset(&impl->fds[fd], 0, sizeof(impl->fds[fd]));
	uint32_t close_mask = ARM32_IO_MASK_BIT(closed_type);
	if (closed_type == FD_LOCAL_SOCKET)
		close_mask |= ARM32_IO_MASK_BIT(FD_LOCAL_STREAM);
	else if (closed_type == FD_LOCAL_STREAM)
		close_mask |= ARM32_IO_MASK_BIT(FD_LOCAL_SOCKET);
	signal_io_state_mask(impl, close_mask);
	return 0;
}

static int32_t sys_syncfs(arm32_linux_impl_t *impl, int fd)
{
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
	    impl->fds[fd].type == FD_UNUSED)
		return -L_EBADF;

	/* syncfs operates on the filesystem containing fd. The bounded VFS exposes
	 * one runtime-owned mutable overlay, so flush every writable open stream in
	 * that overlay. Canonical game/sysroot streams are deliberately excluded. */
	for (int candidate = 3; candidate < ARM32_LINUX_FD_MAX; candidate++) {
		arm32_fd_t *entry = &impl->fds[candidate];
		char mutable_host[ARM32_LINUX_PATH_MAX];
		if (entry->type != FD_HOST_FILE || !entry->file ||
		    (entry->flags & 3u) == 0 ||
		    mutable_state_path(impl, entry->guest_path,
		                       mutable_host, sizeof(mutable_host)) != 0)
			continue;
		uint64_t bp_fs_start = impl->boot_profile ? monotonic_nanoseconds() : 0u;
		int32_t result = durable_flush(entry->file);
		if (bp_fs_start) {
			impl->boot_profile->fsync_calls++;
			impl->boot_profile->fsync_ns += monotonic_nanoseconds() - bp_fs_start;
		}
		if (result != 0)
			return result;
	}

	/* EEPROM state is another runtime-owned persistence surface. save() is
	 * explicitly dirty-aware and therefore a safe bounded flush here. */
	if (impl->spike2_i2c &&
	    spike2_i2c_save(impl->spike2_i2c) != SPIKE2_I2C_OK)
		return -L_EIO;
	return 0;
}

static int32_t sys_fsync(arm32_linux_impl_t *impl, int fd)
{
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
	    impl->fds[fd].type == FD_UNUSED)
		return -L_EBADF;
	arm32_fd_t *entry = &impl->fds[fd];
	if (entry->type != FD_HOST_FILE || !entry->file)
		return -L_EINVAL;
	if ((entry->flags & 3u) == 0)
		return -L_EBADF;
	char mutable_host[ARM32_LINUX_PATH_MAX];
	if (mutable_state_path(
	        impl, entry->guest_path,
	        mutable_host, sizeof(mutable_host)) != 0)
		return -L_EROFS;
	uint64_t bp_fs_start = impl->boot_profile ? monotonic_nanoseconds() : 0u;
	int32_t result = durable_flush(entry->file);
	if (bp_fs_start) {
		impl->boot_profile->fsync_calls++;
		impl->boot_profile->fsync_ns += monotonic_nanoseconds() - bp_fs_start;
	}
	return result;
}

static int32_t sys_ftruncate(
	arm32_linux_impl_t *impl, int fd, int32_t length)
{
	if (fs_trace_enabled()) {
		if (fd >= 0 && fd < ARM32_LINUX_FD_MAX)
			fprintf(stderr,
			        "[arm32-fs] ftruncate request fd=%d type=%d "
			        "flags=0x%x guest=%s length=%d\n",
			        fd, impl->fds[fd].type, impl->fds[fd].flags,
			        impl->fds[fd].guest_path, length);
		else
			fprintf(stderr,
			        "[arm32-fs] ftruncate request fd=%d invalid length=%d\n",
			        fd, length);
	}
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
	    impl->fds[fd].type == FD_UNUSED)
		return -L_EBADF;
	if (length < 0)
		return -L_EINVAL;
	arm32_fd_t *entry = &impl->fds[fd];
	if (entry->type != FD_HOST_FILE || !entry->file)
		return -L_EINVAL;
	if ((entry->flags & 3u) == 0)
		return -L_EBADF;

	/* Writable descriptors are created only for the mutable overlay, but retain
	 * this check at the mutation boundary so a future fd source cannot turn a
	 * canonical game/sysroot stream into a write primitive. */
	char mutable_host[ARM32_LINUX_PATH_MAX];
	if (mutable_state_path(
	        impl, entry->guest_path,
	        mutable_host, sizeof(mutable_host)) != 0)
		return -L_EROFS;

	int64_t position = host_tell(entry->file);
	if (position < 0 || fflush(entry->file) != 0)
		return linux_host_error();
#if defined(_WIN32)
	int descriptor = _fileno(entry->file);
	if (descriptor < 0)
		return -L_EBADF;
	errno_t truncate_error = _chsize_s(descriptor, (int64_t)length);
	if (truncate_error != 0) {
		errno = (int)truncate_error;
		return linux_host_error();
	}
#else
	int descriptor = fileno(entry->file);
	if (descriptor < 0)
		return -L_EBADF;
	if (ftruncate(descriptor, (off_t)length) != 0)
		return linux_host_error();
#endif
	clearerr(entry->file);
	if (host_seek(entry->file, position, SEEK_SET) != 0)
		return linux_host_error();
	if (fs_trace_enabled())
		fprintf(stderr,
		        "[arm32-fs] ftruncate fd=%d guest=%s host=%s "
		        "length=%d offset=%lld -> 0\n",
		        fd, entry->guest_path, mutable_host, length,
		        (long long)position);
	return 0;
}

static int32_t sys_dup(arm32_linux_impl_t *impl, int old_fd)
{
	if (old_fd < 0 || old_fd >= ARM32_LINUX_FD_MAX ||
	    impl->fds[old_fd].type == FD_UNUSED)
		return -L_EBADF;
	/* A shallow owner copy would double-close/free and leave the surviving
	 * descriptor dangling. Fail closed for host streams and the GL response
	 * device; other synthetic devices have no descriptor-local host owner. */
	if (impl->fds[old_fd].type == FD_HOST_FILE ||
	    impl->fds[old_fd].type == FD_HOST_DIRECTORY ||
	    impl->fds[old_fd].type == FD_KIKI_GL ||
	    impl->fds[old_fd].type == FD_PROC_TEXT ||
	    impl->fds[old_fd].type == FD_GPIO_SYSFS ||
	    impl->fds[old_fd].type == FD_NETLINK_ROUTE ||
	    impl->fds[old_fd].type == FD_HTTP_STREAM ||
	    impl->fds[old_fd].type == FD_LOCAL_SOCKET)
		return -L_ENOSYS;
	int new_fd = allocate_fd(impl);
	if (new_fd < 0)
		return -L_EMFILE;
	impl->fds[new_fd] = impl->fds[old_fd];
	impl->fds[new_fd].descriptor_flags = 0;
	if (impl->fds[new_fd].type == FD_EVENTFD)
		impl->fds[new_fd].eventfd->references++;
	if (impl->fds[new_fd].type == FD_LOCAL_STREAM)
		impl->fds[new_fd].local_stream->references++;
	return new_fd;
}

static const spike2_uart_read_context_t *uart_read_context(
	arm32_linux_impl_t *impl,
	uint32_t requested_length,
	uint32_t destination_address,
	spike2_uart_read_context_t *context)
{
	memset(context, 0, sizeof(*context));
	context->requested_length = requested_length;
	context->destination_address = destination_address;
	if (!impl->dispatch_thread)
		return NULL;
	context->syscall_sequence =
		impl->dispatch_thread->current_syscall_sequence;
	context->tid = impl->dispatch_thread->tid;
	context->syscall_number = impl->dispatch_thread->last_syscall;
	context->pc = impl->dispatch_thread->current_pc;
	(void)kiki_cpu_read_register(
		impl->dispatch_thread->cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 14}, &context->link_register,
		sizeof(context->link_register));
	return context;
}

static void uart_discard_rx(arm32_linux_impl_t *impl)
{
	spike2_uart_read_context_t context;
	const spike2_uart_read_context_t *context_pointer = uart_read_context(
		impl, 0, 0, &context);
	(void)spike2_uart_discard_with_context(
		impl->spike2_uart, context_pointer);
}

static int32_t wait_for_uart_input(
	arm32_linux_impl_t *impl, int fd, uint32_t capacity)
{
	uint64_t deadline = 0;
	for (;;) {
		if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
		    impl->fds[fd].type != FD_SPIKE2_UART)
			return -L_EBADF;
		uint32_t flags = impl->fds[fd].flags;
		host_mutex_lock(&impl->uart_lock);
		size_t pending = spike2_uart_pending(impl->spike2_uart);
		uint8_t minimum = impl->uart_termios[ARM32_TERMIOS_VMIN_OFFSET];
		uint8_t deciseconds = impl->uart_termios[ARM32_TERMIOS_VTIME_OFFSET];
		size_t target = minimum < capacity ? minimum : capacity;
		if (pending != 0 && (target == 0 || pending >= target)) {
			host_mutex_unlock(&impl->uart_lock);
			return 1;
		}
		if (flags & ARM32_O_NONBLOCK) {
			host_mutex_unlock(&impl->uart_lock);
			return -L_EAGAIN;
		}
		if (minimum == 0 && deciseconds == 0) {
			host_mutex_unlock(&impl->uart_lock);
			return pending != 0 ? 1 : 0;
		}
		uint64_t now = guest_monotonic_ms(impl);
		if (deciseconds != 0 && deadline == 0)
			deadline = now + (uint64_t)deciseconds * 100u;
		if (deadline != 0 && now >= deadline) {
			host_mutex_unlock(&impl->uart_lock);
			return pending != 0 ? 1 : 0;
		}
		if (process_stopping(impl) || checkpoint_requested(impl)) {
			host_mutex_unlock(&impl->uart_lock);
			return -L_EINTR;
		}
		kiki_cpu_t *sleeping_cpu = impl->dispatch_cpu;
		arm32_linux_thread_t *sleeping_thread = impl->dispatch_thread;
		uint64_t deadline_clock_ns = deadline != 0
			? guest_monotonic_ns_to_clock_ns(
				impl, deadline > UINT64_MAX / UINT64_C(1000000)
					? UINT64_MAX : deadline * UINT64_C(1000000))
			: 0u;
		/* Preserve BQL -> uart_lock -> state_lock ordering. cond wait
		 * atomically releases the device lock, allowing another guest thread
		 * to enqueue a response. */
		arm32_boot_ff_wakes_t wakes = {0, 0};
		uint64_t bp_uart_start = 0u;
	int registered_timed = 0;
	host_mutex_lock(&impl->state_lock);
	if (impl->boot_profile) {
		bp_uart_start = monotonic_nanoseconds();
		boot_profile_account_locked(impl, bp_uart_start);
		if (deadline != 0)
			impl->boot_profile->finite_waiters++;
	}
	if (sleeping_thread) {
		set_thread_state_locked(
			sleeping_thread, ARM32_LINUX_THREAD_WAITING,
			ARM32_LINUX_THREAD_WAIT_UART);
		if (deadline != 0 &&
		    atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed)) {
			sleeping_thread->timed_wait_kind = ARM32_TIMED_WAIT_UART;
			sleeping_thread->timed_wait_deadline_ns = deadline_clock_ns;
			sleeping_thread->timed_wait_cond = NULL;
			registered_timed = 1;
		}
	}
	boot_clock_maybe_advance_locked(impl, sleeping_thread, &wakes);
	if (wakes.wake_futex && impl->futex_sync_initialized) {
		/* Dropping uart_lock below skips sleeping and retries under BQL;
		 * keep this thread marked waking so no clock jump runs before retry. */
		mark_thread_waking_locked(impl, sleeping_thread);
	}
	host_mutex_unlock(&impl->state_lock);
	bql_unlock(impl);
	if (wakes.wake_uart)
		signal_uart_ready_locked(impl);
	int skip_wait = 0;
	if (wakes.wake_futex && impl->futex_sync_initialized) {
		/* Dropping uart_lock lets a sibling change termios or O_NONBLOCK.
		 * Skip sleeping and re-evaluate full readiness under BQL. */
		host_mutex_unlock(&impl->uart_lock);
		host_mutex_lock(&impl->futex_lock);
		guest_futex_broadcast_timed_locked(&impl->futex_table);
		host_mutex_unlock(&impl->futex_lock);
		host_mutex_lock(&impl->uart_lock);
		skip_wait = 1;
	}
	impl->uart_waiters++;
	if (!skip_wait && !process_stopping(impl) && !checkpoint_requested(impl)) {
		if (deadline == 0) {
			host_cond_wait(&impl->uart_ready, &impl->uart_lock);
		} else {
			uint64_t wait_now = guest_monotonic_ms(impl);
			if (wait_now < deadline) {
				uint64_t remaining = deadline - wait_now;
				unsigned wait_ms = remaining > 60000u ? 60000u : (unsigned)remaining;
				if (wait_ms == 0)
					wait_ms = 1u;
				(void)host_cond_timedwait(&impl->uart_ready, &impl->uart_lock, wait_ms);
			}
		}
	}
	impl->uart_waiters--;
	host_mutex_unlock(&impl->uart_lock);
	if (registered_timed ||
	    atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed)) {
		host_mutex_lock(&impl->state_lock);
		if (sleeping_thread && registered_timed) {
			sleeping_thread->timed_wait_kind = ARM32_TIMED_WAIT_NONE;
			sleeping_thread->timed_wait_deadline_ns = 0u;
			sleeping_thread->timed_wait_cond = NULL;
		}
		if (atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed) ||
		    impl->boot_profile)
			mark_thread_waking_locked(impl, sleeping_thread);
		host_mutex_unlock(&impl->state_lock);
	}
		if (bp_uart_start)
			boot_profile_wait_exit(impl, sleeping_thread, ARM32_BOOT_WAIT_UART,
				sleeping_thread ? sleeping_thread->current_pc : 0u,
				bp_uart_start, deadline != 0, 0, 1);
		reacquire_guest_execution_after_explicit_wait(
			impl, sleeping_thread, sleeping_cpu);
		if (process_stopping(impl) || checkpoint_requested(impl))
			return -L_EINTR;
	}
}

static int32_t sys_uart_read(
	arm32_linux_impl_t *impl, int fd,
	uint32_t address, uint32_t length)
{
	if (length == 0)
		return 0;
	int32_t ready = wait_for_uart_input(impl, fd, length);
	if (ready <= 0) {
		trace_uart_transfer(impl, "read", fd, length, ready, NULL, 0);
		return ready;
	}
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
	    impl->fds[fd].type != FD_SPIKE2_UART)
		return -L_EBADF;
	host_mutex_lock(&impl->uart_lock);
	size_t count = spike2_uart_pending(impl->spike2_uart);
	if (count > length)
		count = length;
	uint8_t *buffer = count ? (uint8_t *)malloc(count) : NULL;
	if (count && !buffer) {
		host_mutex_unlock(&impl->uart_lock);
		return -L_ENOMEM;
	}
	spike2_uart_read_context_t context;
	const spike2_uart_read_context_t *context_pointer = uart_read_context(
		impl, length, address, &context);
	count = spike2_uart_read_with_context(
		impl->spike2_uart, buffer, count, context_pointer);
	host_mutex_unlock(&impl->uart_lock);
	int32_t result = guest_write(impl, address, buffer, count) == 0
		? (int32_t)count : -L_EFAULT;
	trace_uart_transfer(impl, "read", fd, length, result, buffer, count);
	free(buffer);
	return result;
}

static int32_t uart_write_bytes(
	arm32_linux_impl_t *impl, int fd, const uint8_t *buffer, uint32_t length)
{
	if (length == 0) {
		trace_uart_transfer(impl, "write", fd, 0, 0, NULL, 0);
		return 0;
	}
	spike2_uart_write_context_t context;
	memset(&context, 0, sizeof(context));
	const spike2_uart_write_context_t *context_pointer = NULL;
	if (impl->dispatch_thread) {
		context.syscall_sequence =
			impl->dispatch_thread->current_syscall_sequence;
		context.tid = impl->dispatch_thread->tid;
		context.syscall_number = impl->dispatch_thread->last_syscall;
		context.pc = impl->dispatch_thread->current_pc;
		(void)kiki_cpu_read_register(
			impl->dispatch_thread->cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 14}, &context.link_register,
			sizeof(context.link_register));
		context_pointer = &context;
	}
	host_mutex_lock(&impl->state_lock);
	if (checkpoint_requested(impl)) {
		host_mutex_unlock(&impl->state_lock);
		return -L_EINTR;
	}
	++impl->uart_write_preflight_users;
	signal_execution_state_locked(impl);
	host_mutex_unlock(&impl->state_lock);
	uint64_t blocked_started_ns = 0;
	size_t accepted = 0;
	int uart_has_pending = 0;
	int32_t result;
	for (;;) {
		host_mutex_lock(&impl->uart_lock);
		int external_wait = spike2_uart_preflight_write(
			impl->spike2_uart, buffer, length) == SPIKE2_UART_NODE_REQUEST_WOULD_BLOCK;
		if (!external_wait) {
			accepted = spike2_uart_write_with_context(
				impl->spike2_uart, buffer, length, context_pointer);
			if (accepted) break;
		}
		if (blocked_started_ns == 0)
			blocked_started_ns = monotonic_nanoseconds();
		kiki_cpu_t *sleeping_cpu = impl->dispatch_cpu;
		arm32_linux_thread_t *sleeping_thread = impl->dispatch_thread;
		/* Keep the native bytes unaccepted while releasing guest execution.
		 * Lighting has no external wakeup; retry its bounded chunk promptly. */
		uint64_t bp_uw_start = boot_profile_wait_enter(impl, !external_wait, external_wait);
		thread_begin_explicit_wait(sleeping_thread, ARM32_LINUX_THREAD_WAIT_UART);
		bql_unlock(impl);
		impl->node_request_space_waiters++;
		(void)host_cond_timedwait(&impl->node_request_space, &impl->uart_lock,
			external_wait ? 50u : 1u);
		impl->node_request_space_waiters--;
		host_mutex_unlock(&impl->uart_lock);
		if (bp_uw_start)
			boot_profile_wait_exit(impl, sleeping_thread, ARM32_BOOT_WAIT_UART,
				sleeping_thread ? sleeping_thread->current_pc : 0u,
				bp_uw_start, !external_wait, external_wait, 1);
		resume_guest_execution(impl, sleeping_thread, __func__);
		impl->dispatch_cpu = sleeping_cpu;
		impl->dispatch_thread = sleeping_thread;
		thread_end_explicit_wait(sleeping_thread);
		/* Checkpoints refuse while this native handler is active. Returning
		 * a byte count here for checkpoint interruption would lose the write. */
		if (process_stopping(impl)) {
			result = external_wait ? (int32_t)length : -L_EINTR;
			goto finished;
		}
	}
	uart_has_pending = spike2_uart_pending(impl->spike2_uart) != 0;
	if (uart_has_pending)
		signal_uart_ready_locked(impl);
	host_mutex_unlock(&impl->uart_lock);
	result = accepted == length ? (int32_t)length : -L_EIO;
finished:
	if (blocked_started_ns != 0)
		spike2_uart_note_node_request_blocked(impl->spike2_uart,
			monotonic_nanoseconds() - blocked_started_ns);
	host_mutex_lock(&impl->state_lock);
	--impl->uart_write_preflight_users;
	signal_execution_state_locked(impl);
	if (uart_has_pending)
		signal_io_state_mask_locked(impl, ARM32_IO_MASK_BIT(FD_SPIKE2_UART));
	host_mutex_unlock(&impl->state_lock);
	trace_uart_transfer(impl, "write", fd, length, result, buffer, length);
	return result;
}

static int32_t sys_uart_write(
	arm32_linux_impl_t *impl, int fd, uint32_t address, uint32_t length)
{
	if (length == 0)
		return 0;
	if (length > SPIKE2_UART_REQUEST_CAPACITY)
		return -L_EINVAL;
	uint8_t buffer[SPIKE2_UART_REQUEST_CAPACITY];
	if (guest_read(impl, address, buffer, length) != 0)
		return -L_EFAULT;
	return uart_write_bytes(impl, fd, buffer, length);
}

static int32_t i2c_status_to_linux(int result)
{
	if (result >= 0)
		return result;
	switch (result) {
	case SPIKE2_I2C_UNSUPPORTED_REQUEST:
		return -L_ENOTTY;
	case SPIKE2_I2C_GUEST_MEMORY_ERROR:
		return -L_EFAULT;
	case SPIKE2_I2C_PERSISTENCE_ERROR:
		return -L_EIO;
	case SPIKE2_I2C_INVALID_ARGUMENT:
	case SPIKE2_I2C_LIMIT_EXCEEDED:
	default:
		return -L_EINVAL;
	}
}

static int32_t sys_i2c_read(
	arm32_linux_impl_t *impl, uint32_t address, uint32_t length)
{
	if (length == 0)
		return 0;
	if (length > SPIKE2_I2C_MAX_TRANSFER_SIZE)
		return -L_EINVAL;
	uint8_t buffer[SPIKE2_I2C_MAX_TRANSFER_SIZE];
	int result = spike2_i2c_read(impl->spike2_i2c, buffer, length);
	if (result < 0)
		return i2c_status_to_linux(result);
	if (guest_write(impl, address, buffer, (size_t)result) != 0)
		return -L_EFAULT;
	return result;
}

static int32_t sys_i2c_write(
	arm32_linux_impl_t *impl, uint32_t address, uint32_t length)
{
	if (length == 0)
		return 0;
	if (length > SPIKE2_I2C_MAX_TRANSFER_SIZE)
		return -L_EINVAL;
	uint8_t buffer[SPIKE2_I2C_MAX_TRANSFER_SIZE];
	if (guest_read(impl, address, buffer, length) != 0)
		return -L_EFAULT;
	int result = spike2_i2c_write(impl->spike2_i2c, buffer, length);
	if (result < 0)
		return i2c_status_to_linux(result);
	if (impl->spike2_i2c->persistence.flush_on_write)
		return result;
	spike2_i2c_status_t saved = spike2_i2c_save(impl->spike2_i2c);
	return saved == SPIKE2_I2C_OK ? result : -L_EIO;
}

static int32_t sys_eventfd_create(
	arm32_linux_impl_t *impl, uint32_t initial_value, uint32_t flags)
{
	const uint32_t accepted = ARM32_EFD_SEMAPHORE |
		ARM32_EFD_NONBLOCK | ARM32_EFD_CLOEXEC;
	if (flags & ~accepted)
		return -L_EINVAL;
	int fd = allocate_fd(impl);
	if (fd < 0)
		return -L_EMFILE;
	arm32_eventfd_t *event = allocate_eventfd(impl);
	if (!event)
		return -L_ENFILE;
	event->counter = initial_value;
	event->status_flags = 2u | (flags & ARM32_EFD_NONBLOCK);
	event->semaphore = (flags & ARM32_EFD_SEMAPHORE) != 0;
	arm32_fd_t *descriptor = &impl->fds[fd];
	descriptor->type = FD_EVENTFD;
	/* eventfd is an O_RDWR anonymous inode. CLOEXEC belongs to the descriptor,
	 * while NONBLOCK is an open-file status flag shared by dup(). */
	descriptor->flags = event->status_flags;
	descriptor->descriptor_flags =
		(flags & ARM32_EFD_CLOEXEC) ? 1u : 0u;
	descriptor->inode = inode_for_path("anon_inode:[eventfd]");
	descriptor->eventfd = event;
	copy_text(descriptor->guest_path, sizeof(descriptor->guest_path),
	          "anon_inode:[eventfd]");
	return fd;
}

static int32_t wait_for_eventfd(
	arm32_linux_impl_t *impl, int fd, int writing, uint64_t value)
{
	for (;;) {
		arm32_io_snapshot_t observed_io = snapshot_io_generations(impl);
		if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
		    impl->fds[fd].type != FD_EVENTFD ||
		    !impl->fds[fd].eventfd || !impl->fds[fd].eventfd->active)
			return -L_EBADF;
		arm32_eventfd_t *event = impl->fds[fd].eventfd;
		int ready = writing
			? event->counter <= (UINT64_MAX - UINT64_C(1)) - value
			: event->counter != 0;
		if (ready)
			return 0;
		if (event->status_flags & ARM32_O_NONBLOCK)
			return -L_EAGAIN;
		if (wait_for_io_event(
		        impl, ARM32_LINUX_THREAD_WAIT_EVENTFD,
		        ARM32_IO_MASK_BIT(FD_EVENTFD), &observed_io, 0, 0, 0))
			return -L_EINTR;
	}
}

static int32_t sys_eventfd_read(
	arm32_linux_impl_t *impl, int fd, uint32_t address, uint32_t length)
{
	if (length < sizeof(uint64_t))
		return -L_EINVAL;
	int32_t result = wait_for_eventfd(impl, fd, 0, 0);
	if (result != 0)
		return result;
	arm32_eventfd_t *event = impl->fds[fd].eventfd;
	uint64_t value = event->semaphore ? UINT64_C(1) : event->counter;
	if (guest_write(impl, address, &value, sizeof(value)) != 0)
		return -L_EFAULT;
	if (event->semaphore)
		event->counter--;
	else
		event->counter = 0;
	signal_io_state_mask(impl, ARM32_IO_MASK_BIT(FD_EVENTFD));
	return (int32_t)sizeof(value);
}

static int32_t sys_eventfd_write(
	arm32_linux_impl_t *impl, int fd, uint32_t address, uint32_t length)
{
	if (length < sizeof(uint64_t))
		return -L_EINVAL;
	uint64_t value;
	if (guest_read(impl, address, &value, sizeof(value)) != 0)
		return -L_EFAULT;
	if (value == UINT64_MAX)
		return -L_EINVAL;
	int32_t result = wait_for_eventfd(impl, fd, 1, value);
	if (result != 0)
		return result;
	impl->fds[fd].eventfd->counter += value;
	if (value)
		signal_io_state_mask(impl, ARM32_IO_MASK_BIT(FD_EVENTFD));
	return (int32_t)sizeof(value);
}

static int32_t sys_getdents(
	arm32_linux_impl_t *impl, int fd, uint32_t address, uint32_t length)
{
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
	    impl->fds[fd].type == FD_UNUSED)
		return -L_EBADF;
	if (impl->fds[fd].type != FD_HOST_DIRECTORY ||
	    !impl->fds[fd].directory)
		return -L_ENOTDIR;
	if (length < 12u || length > INT32_MAX)
		return -L_EINVAL;
	arm32_directory_t *directory = impl->fds[fd].directory;
	uint32_t total = 0;
	for (;;) {
		if (directory->position >= directory->count) {
			int32_t materialized =
				guest_vfs_directory_materialize_next(directory);
			if (materialized == 0)
				break;
			if (materialized < 0)
				return total ? (int32_t)total : materialized;
		}
		arm32_directory_entry_t *entry =
			&directory->entries[directory->position];
		size_t name_length = strlen(entry->name);
		uint32_t record_length =
			(uint32_t)((10u + name_length + 2u + 3u) & ~3u);
		if (record_length > length - total) {
			if (total == 0)
				return -L_EINVAL;
			break;
		}
		uint8_t record[272];
		if (record_length > sizeof(record))
			return total ? (int32_t)total : -L_ENAMETOOLONG;
		memset(record, 0, record_length);
		uint32_t inode = (uint32_t)entry->inode;
		uint32_t next = (uint32_t)directory->position + 1u;
		uint16_t reclen = (uint16_t)record_length;
		memcpy(record + 0, &inode, sizeof(inode));
		memcpy(record + 4, &next, sizeof(next));
		memcpy(record + 8, &reclen, sizeof(reclen));
		memcpy(record + 10, entry->name, name_length + 1u);
		record[record_length - 1u] = entry->type;
		if (guest_write(impl, address + total, record, record_length) != 0)
			return total ? (int32_t)total : -L_EFAULT;
		total += record_length;
		directory->position++;
	}
	if (fs_trace_enabled())
		fprintf(stderr,
		        "[arm32-fs] getdents fd=%d path=%s length=%u -> %u "
		        "position=%llu/%llu\n",
		        fd, impl->fds[fd].guest_path, length, total,
		        (unsigned long long)directory->position,
		        (unsigned long long)directory->count);
	return (int32_t)total;
}

static int32_t sys_getdents64(
	arm32_linux_impl_t *impl, int fd, uint32_t address, uint32_t length)
{
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
	    impl->fds[fd].type == FD_UNUSED)
		return -L_EBADF;
	if (impl->fds[fd].type != FD_HOST_DIRECTORY ||
	    !impl->fds[fd].directory)
		return -L_ENOTDIR;
	if (length < 24u || length > INT32_MAX)
		return -L_EINVAL;
	arm32_directory_t *directory = impl->fds[fd].directory;
	uint32_t total = 0;
	for (;;) {
		if (directory->position >= directory->count) {
			int32_t materialized =
				guest_vfs_directory_materialize_next(directory);
			if (materialized == 0)
				break;
			if (materialized < 0)
				return total ? (int32_t)total : materialized;
		}
		arm32_directory_entry_t *entry =
			&directory->entries[directory->position];
		size_t name_length = strlen(entry->name);
		uint32_t record_length =
			(uint32_t)((19u + name_length + 1u + 7u) & ~7u);
		if (record_length > length - total) {
			if (total == 0)
				return -L_EINVAL;
			break;
		}
		uint8_t record[280];
		if (record_length > sizeof(record))
			return total ? (int32_t)total : -L_ENAMETOOLONG;
		memset(record, 0, record_length);
		uint64_t inode = entry->inode;
		int64_t next = (int64_t)directory->position + 1;
		uint16_t reclen = (uint16_t)record_length;
		memcpy(record + 0, &inode, sizeof(inode));
		memcpy(record + 8, &next, sizeof(next));
		memcpy(record + 16, &reclen, sizeof(reclen));
		record[18] = entry->type;
		memcpy(record + 19, entry->name, name_length + 1u);
		if (guest_write(impl, address + total, record, record_length) != 0)
			return total ? (int32_t)total : -L_EFAULT;
		total += record_length;
		directory->position++;
	}
	if (fs_trace_enabled())
		fprintf(stderr,
		        "[arm32-fs] getdents64 fd=%d path=%s length=%u -> %u "
		        "position=%llu/%llu\n",
		        fd, impl->fds[fd].guest_path, length, total,
		        (unsigned long long)directory->position,
		        (unsigned long long)directory->count);
	return (int32_t)total;
}

static int32_t sys_kiki_gl_read(
	arm32_linux_impl_t *impl, int fd, uint32_t address, uint32_t length)
{
	arm32_fd_t *entry = &impl->fds[fd];
	if (!length)
		return 0;
	if (!entry->gl_response ||
	    entry->gl_response_offset >= entry->gl_response_length) {
		int had_response = entry->gl_response != NULL;
		release_gl_response(entry);
		if (had_response)
			signal_io_state_mask(impl, ARM32_IO_MASK_BIT(entry->type));
		return 0;
	}
	size_t remaining =
		entry->gl_response_length - entry->gl_response_offset;
	size_t count = length < remaining ? length : remaining;
	if (guest_write(
	        impl, address, entry->gl_response + entry->gl_response_offset,
	        count) != 0)
		return -L_EFAULT;
	entry->gl_response_offset += count;
	if (entry->gl_response_offset == entry->gl_response_length) {
		release_gl_response(entry);
		signal_io_state_mask(impl, ARM32_IO_MASK_BIT(entry->type));
	}
	return (int32_t)count;
}

/* Unlike a GL reply, proc text remains readable after lseek(0, SEEK_SET).
 * Its buffer is released only when the descriptor closes. */
static int32_t sys_proc_text_read(
	arm32_linux_impl_t *impl, int fd, uint32_t address, uint32_t length)
{
	arm32_fd_t *entry = &impl->fds[fd];
	if (entry->type == FD_PROC_TEXT && (entry->flags & 3u) == 1u)
		return -L_EBADF;
	if (!length || !entry->gl_response ||
	    entry->gl_response_offset >= entry->gl_response_length)
		return 0;
	size_t remaining = entry->gl_response_length - entry->gl_response_offset;
	size_t count = length < remaining ? length : remaining;
	if (guest_write(
	        impl, address, entry->gl_response + entry->gl_response_offset,
	        count) != 0)
		return -L_EFAULT;
	entry->gl_response_offset += count;
	return (int32_t)count;
}

static int32_t sys_proc_text_write(
	arm32_linux_impl_t *impl, int fd, uint32_t address, uint32_t length)
{
	arm32_fd_t *entry = &impl->fds[fd];
	if ((entry->flags & 3u) == 0)
		return -L_EBADF;
	if (is_readonly_virtual_file(impl, entry->guest_path))
		return -L_EROFS;
	uint8_t buffer[256];
	uint32_t consumed = 0;
	while (consumed < length) {
		size_t chunk = length - consumed;
		if (chunk > sizeof(buffer))
			chunk = sizeof(buffer);
		if (guest_read(impl, address + consumed, buffer, chunk) != 0)
			return consumed ? (int32_t)consumed : -L_EFAULT;
		consumed += (uint32_t)chunk;
	}
	return (int32_t)length;
}

/* Frame acquire/release and the stream reset/close operations answer the
 * guest; every other message is an asynchronous submission as before. The
 * synchronous exchange runs with the guest execution lock released: the
 * decoder worker may be decoding, and sibling guest threads stay runnable. */
static int video_message_expects_response(
	const uint8_t *request, uint32_t length)
{
	kiki_video_message_header_t header;
	if (length < sizeof(header))
		return 0;
	memcpy(&header, request, sizeof(header));
	if (header.magic != KIKI_VIDEO_PROTOCOL_MAGIC)
		return 0;
	return (header.op >= KIKI_MEDIA_BEGIN && header.op <= KIKI_MEDIA_OPEN_FD) ||
	       header.op == KIKI_VIDEO_OP_ACQUIRE_FRAME ||
	       header.op == KIKI_VIDEO_OP_PACKET_ACQUIRE ||
	       header.op == KIKI_VIDEO_OP_RELEASE_FRAME ||
	       header.op == KIKI_VIDEO_OP_RESET ||
	       header.op == KIKI_VIDEO_OP_CLOSE_STREAM;
}

static uint64_t begin_device_exchange(arm32_linux_impl_t *impl, arm32_fd_t *entry)
{
	if (++impl->next_gl_exchange == 0) ++impl->next_gl_exchange;
	entry->gl_exchange = impl->next_gl_exchange;
	return entry->gl_exchange;
}

/* A sibling may close and reuse the channel while the host is working. */
static int32_t finish_device_exchange(arm32_linux_impl_t *impl,
	arm32_fd_t *entry, int type, uint64_t exchange, int error,
	uint8_t *response, size_t bytes, uint32_t length)
{
	if (entry->type != type || entry->gl_exchange != exchange) {
		free(response);
		return -L_EBADF;
	}
	entry->gl_exchange = 0;
	if (!error && bytes > ARM32_LINUX_GL_RESPONSE_MAX)
		error = type == FD_KIKI_GL ? -L_EFBIG : -L_EIO;
	if (!error && bytes && !response) error = -L_EIO;
	if (error || !bytes) {
		free(response);
	} else {
		entry->gl_response = response;
		entry->gl_response_length = bytes;
		entry->gl_response_offset = 0;
	}
	if (type == FD_KIKI_GL || (!error && bytes))
		signal_io_state_mask(impl, ARM32_IO_MASK_BIT(type));
	return error ? error : (int32_t)length;
}

/* Pin the authorized file before dropping the guest lock. The guest may
 * close or reuse its descriptor while the player opens the stream. */
static FILE *media_reader(int pin, kiki_host_fs_extent_t *extent)
{
#ifdef _WIN32
	(void)extent;
	/* _dup alone shares the original file position. ReOpenFile gets a
	 * separate cursor without resolving the guest or host path again. */
	HANDLE handle = ReOpenFile((HANDLE)_get_osfhandle(pin), GENERIC_READ,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0);
	_close(pin);
	if (handle == INVALID_HANDLE_VALUE) return NULL;
	int reader = _open_osfhandle((intptr_t)handle, _O_RDONLY | _O_BINARY);
	if (reader < 0) { CloseHandle(handle); return NULL; }
	FILE *file = _fdopen(reader, "rb");
	if (!file) _close(reader);
#else
	/* The media reader uses pread for bounded streams, leaving the
	 * original descriptor position untouched even for a whole file. */
	if (!extent->bounded) {
		struct stat st;
		if (fstat(pin, &st) != 0 || st.st_size <= 0 || !S_ISREG(st.st_mode)) {
			close(pin);
			return NULL;
		}
		extent->offset = 0;
		extent->length = (uint64_t)st.st_size;
		extent->bounded = 1;
	}
	FILE *file = fdopen(pin, "rb");
	if (!file) close(pin);
#endif
	return file;
}

static int32_t sys_kiki_video_write(
	arm32_linux_impl_t *impl, int fd, uint32_t address, uint32_t length)
{
	arm32_fd_t *entry = &impl->fds[fd];
	if (!length || length > ARM32_LINUX_VIDEO_SUBMISSION_MAX)
		return -L_EINVAL;
	uint8_t *request = (uint8_t *)malloc(length);
	if (!request)
		return -L_ENOMEM;
	if (guest_read(impl, address, request, length) != 0) {
		free(request);
		return -L_EFAULT;
	}
	if (!impl->video_exchange ||
	    !video_message_expects_response(request, length)) {
		if (!impl->video_submit) {
			free(request);
			return -L_EIO;
		}
		int result = impl->video_submit(
			impl->video_user, request, length);
		free(request);
		return result == 0 ? (int32_t)length : -L_EAGAIN;
	}
	if (entry->gl_exchange || (entry->gl_response &&
	    entry->gl_response_offset < entry->gl_response_length)) {
		free(request);
		return -L_EBUSY;
	}
	release_gl_response(entry);
	int media_pin = -1;
	kiki_host_fs_extent_t extent = {0};
	uint32_t media_cookie = 0;
	kiki_video_message_header_t media_header;
	memcpy(&media_header, request, sizeof(media_header));
	int open_media = media_header.op == KIKI_MEDIA_OPEN_FD;
	if (open_media) {
		kiki_media_request_t media_request;
		if (length != sizeof(media_header) + sizeof(media_request) ||
		    media_header.version != KIKI_VIDEO_PROTOCOL_VERSION ||
		    media_header.payload_bytes != sizeof(media_request) || !impl->video_open_file) {
			free(request); return -L_EINVAL;
		}
		memcpy(&media_request, request + sizeof(media_header), sizeof(media_request));
		int64_t source = media_request.value;
		if (!media_request.cookie || media_request.reserved || source < 0 ||
		    source >= ARM32_LINUX_FD_MAX || impl->fds[source].type != FD_HOST_FILE ||
		    (impl->fds[source].flags & 3u) != 0) {
			free(request); return -L_EBADF;
		}
		const arm32_fd_t *src = &impl->fds[source];
		if (!src->file || (src->mode & 0170000u) != 0100000u) {
			free(request); return -L_EBADF;
		}
		extent = src->file_extent;
#ifdef _WIN32
		media_pin = _dup(_fileno(src->file));
#else
		media_pin = dup(fileno(src->file));
#endif
		if (media_pin < 0) { free(request); return -L_EIO; }
		media_cookie = media_request.cookie;
	}
	uint8_t *response = NULL;
	size_t response_bytes = 0;
	uint64_t exchange = begin_device_exchange(impl, entry);
	host_io_wait_t wait = begin_io_wait(impl, ARM32_BOOT_WAIT_VIDEO);
	uint64_t started = impl->debug_logs ? host_now_ms() : 0;
	int error = 0;
	if (open_media) {
		FILE *file = media_reader(media_pin, &extent);
		if (!file) {
			error = -L_EIO;
		} else if (impl->video_open_file(impl->video_user, media_cookie, file,
		               &extent, &response, &response_bytes) != 0) {
			error = -L_EAGAIN;
		}
	} else if (impl->video_exchange(impl->video_user, request, length,
	               &response, &response_bytes) != 0) {
		error = -L_EAGAIN;
	}
	free(request);
	/* Only record outliers, while the guest execution lock is released. */
	uint64_t elapsed = impl->debug_logs ? host_now_ms() - started : 0;
	if (elapsed >= 100) {
		const char *operation = "exchange";
		switch (media_header.op) {
		case KIKI_MEDIA_BEGIN: operation = "begin"; break;
		case KIKI_MEDIA_APPEND: operation = "append"; break;
		case KIKI_MEDIA_OPEN: operation = "open-memory"; break;
		case KIKI_MEDIA_OPEN_FD: operation = "open-file"; break;
		case KIKI_MEDIA_NEXT: operation = "decode"; break;
		case KIKI_MEDIA_SEEK: operation = "seek"; break;
		case KIKI_MEDIA_CLOSE: operation = "close"; break;
		}
		(void)kiki_run_log_printf("runtime.log",
			"[arm32-video] slow op=%s elapsed_ms=%llu result=%d\n",
			operation, (unsigned long long)elapsed, error);
	}
	end_io_wait(impl, wait);
	return finish_device_exchange(impl, entry, FD_KIKI_VIDEO, exchange,
		error, response, response_bytes, length);
}

static int32_t sys_kiki_gl_write(
	arm32_linux_impl_t *impl, int fd, uint32_t address, uint32_t length)
{
	arm32_fd_t *entry = &impl->fds[fd];
	if (!length)
		return 0;
	if (length > ARM32_LINUX_GL_SUBMISSION_MAX)
		return -L_EFBIG;
	if (entry->gl_exchange)
		return -L_EBUSY;
	if (entry->gl_response &&
	    entry->gl_response_offset < entry->gl_response_length)
		return -L_EBUSY;
	release_gl_response(entry);

	uint8_t *commands = (uint8_t *)malloc(length);
	if (!commands)
		return -L_ENOMEM;
	if (guest_read(impl, address, commands, length) != 0) {
		free(commands);
		return -L_EFAULT;
	}

	uint8_t *response = NULL;
	size_t response_bytes = 0;
	uint32_t traced_presents = impl->dependency_trace.events
		? dependency_trace_present_count(commands, length) : 0;
	arm32_dependency_event_t present_event;
	if (traced_presents) {
		memset(&present_event, 0, sizeof(present_event));
		present_event.kind = ARM32_DEPENDENCY_PRESENT_BEGIN;
		present_event.detail.present.presents = traced_presents;
		present_event.detail.present.bytes = length;
		dependency_trace_record(impl, impl->dispatch_thread, &present_event);
	}
	/* Renderer admission and synchronous GL replies may wait for GPU work.
	 * Keep that wait off the process lock, as for native video decoding, so
	 * frame timers and sibling input/audio/video threads can still run. The
	 * owned command copy survives guest writes and descriptor close/reuse. */
	uint64_t exchange = begin_device_exchange(impl, entry);
	host_io_wait_t wait = begin_io_wait(impl, ARM32_BOOT_WAIT_GL);
	int result = impl->gl_submit(
		impl->gl_user, commands, length, &response, &response_bytes);
	end_io_wait(impl, wait);
	if (traced_presents) {
		present_event.kind = ARM32_DEPENDENCY_PRESENT_END;
		present_event.detail.present.result = result;
		dependency_trace_record(impl, impl->dispatch_thread, &present_event);
	}
	return finish_device_exchange(impl, entry, FD_KIKI_GL, exchange,
		result ? -L_EIO : 0, response, response_bytes, length);
}

/* Host service I/O waits on this guest's host thread, without holding the
 * execution lock. Sibling gameplay/audio threads remain runnable. Callers own
 * their input bytes and retain any socket across the unlocked interval. */
typedef struct {
	kiki_cpu_t *cpu;
	arm32_linux_thread_t *thread;
	uint64_t bp_start;
} host_service_call_t;

static host_service_call_t begin_host_service(arm32_linux_impl_t *impl)
{
	host_service_call_t call = {impl->dispatch_cpu, impl->dispatch_thread, 0u};
	uint64_t ticket = impl->service_next_ticket++;
	impl->service_calls++;
	call.bp_start = boot_profile_wait_enter(impl, 0, 1);
	if (call.thread) {
		thread_begin_explicit_wait(call.thread, ARM32_LINUX_THREAD_WAIT_POLL);
		bql_unlock(impl);
	}
	host_mutex_lock(&impl->service_lock);
	if (ticket != impl->service_serving_ticket) {
		impl->service_waiters++;
		while (ticket != impl->service_serving_ticket)
			host_cond_wait(&impl->service_cond, &impl->service_lock);
		impl->service_waiters--;
	}
	return call;
}

static void end_host_service(arm32_linux_impl_t *impl, host_service_call_t call)
{
	if (call.bp_start)
		boot_profile_wait_exit(impl, call.thread, ARM32_BOOT_WAIT_HOST_SVC,
			call.thread ? call.thread->current_pc : 0u,
			call.bp_start, 0, 1, call.thread != NULL);
	if (call.thread) {
		resume_guest_execution(impl, call.thread, __func__);
		impl->dispatch_cpu = call.cpu;
		impl->dispatch_thread = call.thread;
		thread_end_explicit_wait(call.thread);
	}
	impl->service_calls--;
	int idle = impl->service_calls == 0;
	impl->service_serving_ticket++;
	if (impl->service_waiters)
		host_cond_broadcast(&impl->service_cond);
	host_mutex_unlock(&impl->service_lock);
	if (idle)
		signal_io_state_mask(impl, ARM32_IO_MASK_BIT(FD_LOCAL_SOCKET));
}

static int ascii_equal_header(
	const uint8_t *bytes, size_t length, const char *expected)
{
	if (!bytes || !expected || strlen(expected) != length)
		return 0;
	for (size_t index = 0; index < length; index++) {
		unsigned char left = bytes[index];
		unsigned char right = (unsigned char)expected[index];
		if (left >= 'A' && left <= 'Z')
			left = (unsigned char)(left + ('a' - 'A'));
		if (right >= 'A' && right <= 'Z')
			right = (unsigned char)(right + ('a' - 'A'));
		if (left != right)
			return 0;
	}
	return 1;
}

static const uint8_t *find_http_crlf(
	const uint8_t *start, const uint8_t *end)
{
	for (const uint8_t *cursor = start; cursor + 1u < end; cursor++)
		if (cursor[0] == '\r' && cursor[1] == '\n')
			return cursor;
	return NULL;
}

static int http_prepare_response(
	arm32_linux_impl_t *impl, arm32_fd_t *entry)
{
	const uint8_t *request = entry->http_request;
	const uint8_t *end = request + entry->http_request_length;
	const uint8_t *header_end = NULL;
	for (const uint8_t *cursor = request; cursor + 3u < end; cursor++)
		if (cursor[0] == '\r' && cursor[1] == '\n' &&
		    cursor[2] == '\r' && cursor[3] == '\n') {
			header_end = cursor + 4u;
			break;
		}
	if (!header_end)
		return 0;
	const uint8_t *request_line_end = find_http_crlf(request, end);
	if (!request_line_end)
		return -1;
	const uint8_t *first_space =
		(const uint8_t *)memchr(
			request, ' ', (size_t)(request_line_end - request));
	if (!first_space)
		return -1;
	const uint8_t *second_space =
		(const uint8_t *)memchr(
			first_space + 1u, ' ',
			(size_t)(request_line_end - first_space - 1u));
	if (!second_space)
		return -1;
	size_t method_length = (size_t)(first_space - request);
	size_t target_length = (size_t)(second_space - first_space - 1u);
	if (!method_length || method_length >= 16u ||
	    !target_length || target_length >= 8192u)
		return -1;
	char method[16];
	char target[8192];
	memcpy(method, request, method_length);
	method[method_length] = '\0';
	memcpy(target, first_space + 1u, target_length);
	target[target_length] = '\0';

	char host[256] = "127.0.0.1:8345";
	size_t content_length = 0;
	const uint8_t *line = request_line_end + 2u;
	while (line + 1u < header_end) {
		const uint8_t *line_end = find_http_crlf(line, header_end);
		if (!line_end || line_end == line)
			break;
		const uint8_t *colon =
			(const uint8_t *)memchr(line, ':', (size_t)(line_end - line));
		if (colon) {
			const uint8_t *value = colon + 1u;
			while (value < line_end && (*value == ' ' || *value == '\t'))
				value++;
			size_t name_length = (size_t)(colon - line);
			size_t value_length = (size_t)(line_end - value);
			if (ascii_equal_header(line, name_length, "Host")) {
				if (!value_length || value_length >= sizeof(host))
					return -1;
				memcpy(host, value, value_length);
				host[value_length] = '\0';
			} else if (ascii_equal_header(
			               line, name_length, "Content-Length")) {
				size_t parsed = 0;
				if (!value_length)
					return -1;
				for (size_t index = 0; index < value_length; index++) {
					if (value[index] < '0' || value[index] > '9' ||
					    parsed > (ARM32_HTTP_REQUEST_CAPACITY -
					              (size_t)(value[index] - '0')) / 10u)
						return -1;
					parsed = parsed * 10u +
					         (size_t)(value[index] - '0');
				}
				content_length = parsed;
			}
		}
		line = line_end + 2u;
	}
	size_t header_bytes = (size_t)(header_end - request);
	if (content_length > ARM32_HTTP_REQUEST_CAPACITY - header_bytes)
		return -1;
	size_t complete_length = header_bytes + content_length;
	if (entry->http_request_length < complete_length)
		return 0;
	if (entry->http_request_length != complete_length)
		return -1;
	if (!impl->http_exchange)
		return -1;

	char url[8448];
	int url_length;
	if (!strncmp(target, "http://", 7) ||
	    !strncmp(target, "https://", 8))
		url_length = snprintf(url, sizeof(url), "%s", target);
	else
		url_length = snprintf(url, sizeof(url), "http://%s%s", host, target);
	if (url_length < 0 || (size_t)url_length >= sizeof(url))
		return -1;
	int32_t status = 0;
	char content_type[128] = {0};
	uint8_t *body = NULL;
	size_t body_length = 0;
	/* The descriptor can close or be reused while host I/O is pending. */
	uint8_t *upload = (uint8_t *)malloc(content_length ? content_length : 1u);
	if (!upload) return -1;
	if (content_length) memcpy(upload, header_end, content_length);
	entry->http_exchange_token = upload;
	host_service_call_t call = begin_host_service(impl);
	int exchange_result = impl->http_exchange(
	        impl->http_user, method, url, upload, content_length,
	        &status, content_type, &body, &body_length);
	end_host_service(impl, call);
	int same_stream = entry->http_exchange_token == upload;
	free(upload);
	if (!same_stream) {
		free(body);
		return -1;
	}
	entry->http_exchange_token = NULL;
	if (exchange_result != 0 ||
	    status <= 0 || body_length > ARM32_HTTP_RESPONSE_CAPACITY ||
	    (body_length && !body)) {
		free(body);
		signal_io_state_mask(impl, ARM32_IO_MASK_BIT(FD_HTTP_STREAM));
		return -1;
	}
	if (entry->socket_shutdown & 1u) {
		/* A receive shutdown may happen while the host callback is running.
		 * Never publish new bytes after that reader has observed EOF. */
		free(body);
		entry->http_response_ready = 1;
		signal_io_state_mask(impl, ARM32_IO_MASK_BIT(FD_HTTP_STREAM));
		return 1;
	}
	if (!content_type[0])
		snprintf(content_type, sizeof(content_type), "application/octet-stream");
	const char *reason =
		status == 200 ? "OK" :
		status == 404 ? "Not Found" : "Response";
	char response_header[512];
	int response_header_length = snprintf(
		response_header, sizeof(response_header),
		"HTTP/1.1 %d %s\r\n"
		"Content-Type: %s\r\n"
		"Content-Length: %zu\r\n"
		"Connection: close\r\n\r\n",
		status, reason, content_type, body_length);
	if (response_header_length < 0 ||
	    (size_t)response_header_length >= sizeof(response_header) ||
	    body_length > ARM32_HTTP_RESPONSE_CAPACITY -
	                  (size_t)response_header_length) {
		free(body);
		signal_io_state_mask(impl, ARM32_IO_MASK_BIT(FD_HTTP_STREAM));
		return -1;
	}
	size_t total = (size_t)response_header_length + body_length;
	entry->http_response = (uint8_t *)malloc(total ? total : 1u);
	if (!entry->http_response) {
		free(body);
		signal_io_state_mask(impl, ARM32_IO_MASK_BIT(FD_HTTP_STREAM));
		return -1;
	}
	memcpy(
		entry->http_response, response_header,
		(size_t)response_header_length);
	if (body_length)
		memcpy(
			entry->http_response + response_header_length,
			body, body_length);
	free(body);
	entry->http_response_length = total;
	entry->http_response_offset = 0;
	entry->http_response_ready = 1;
	signal_io_state_mask(impl, ARM32_IO_MASK_BIT(FD_HTTP_STREAM));
	return 1;
}

static int32_t sys_http_stream_write(
	arm32_linux_impl_t *impl, int fd, uint32_t address, uint32_t length)
{
	arm32_fd_t *entry = &impl->fds[fd];
	if (!length)
		return 0;
	if (entry->http_exchange_token)
		return -L_EAGAIN;
	if (entry->http_response_ready || (entry->socket_shutdown & 2u))
		return -L_EPIPE;
	if (length > ARM32_HTTP_REQUEST_CAPACITY - entry->http_request_length)
		return -L_EINVAL;
	size_t new_length = entry->http_request_length + length;
	uint8_t *request =
		(uint8_t *)realloc(entry->http_request, new_length);
	if (!request)
		return -L_ENOMEM;
	entry->http_request = request;
	if (guest_read(
	        impl, address, request + entry->http_request_length,
	        length) != 0)
		return -L_EFAULT;
	entry->http_request_length = new_length;
	int prepare_result = http_prepare_response(impl, entry);
	if (prepare_result < 0) {
		fprintf(
			stderr,
			"[arm32-net] Spike 2 loopback HTTP request failed\n");
		return -L_EINVAL;
	}
	return (int32_t)length;
}

static int32_t sys_http_stream_read(
	arm32_linux_impl_t *impl, int fd, uint32_t address, uint32_t length,
	uint32_t flags)
{
	arm32_fd_t *entry = &impl->fds[fd];
	if (!length)
		return 0;
	if (!entry->http_response_ready)
		return (entry->socket_shutdown & 1u) ||
		       ((entry->socket_shutdown & 2u) && !entry->http_exchange_token)
			? 0 : -L_EAGAIN;
	if (entry->http_response_offset >= entry->http_response_length)
		return 0;
	size_t remaining =
		entry->http_response_length - entry->http_response_offset;
	size_t count = length < remaining ? length : remaining;
	if (guest_write(
	        impl, address,
	        entry->http_response + entry->http_response_offset,
	        count) != 0)
		return -L_EFAULT;
	if (!(flags & ARM32_MSG_PEEK)) {
		entry->http_response_offset += count;
		if (entry->http_response_offset >= entry->http_response_length)
			signal_io_state_mask(impl, ARM32_IO_MASK_BIT(FD_HTTP_STREAM));
	}
	return (int32_t)count;
}

static void release_http_stream(arm32_fd_t *entry)
{
	if (!entry)
		return;
	entry->http_exchange_token = NULL;
	free(entry->http_request);
	free(entry->http_response);
	entry->http_request = NULL;
	entry->http_response = NULL;
	entry->http_request_length = 0;
	entry->http_response_length = 0;
	entry->http_response_offset = 0;
	entry->http_response_ready = 0;
}

static int32_t wait_for_local_stream(
	arm32_linux_impl_t *impl, int fd, int writing, uint32_t flags)
{
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
	    impl->fds[fd].type != FD_LOCAL_STREAM)
		return -L_EBADF;
	arm32_local_stream_endpoint_t *expected =
		impl->fds[fd].local_stream;
	for (;;) {
		arm32_io_snapshot_t observed_io = snapshot_io_generations(impl);
		if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
		    impl->fds[fd].type != FD_LOCAL_STREAM ||
		    impl->fds[fd].local_stream != expected || !expected ||
		    !expected->pair || !expected->references)
			return -L_EBADF;
		arm32_local_stream_pair_t *pair = expected->pair;
		uint8_t side = expected->side;
		arm32_local_stream_endpoint_t *peer = &pair->endpoints[1u - side];
		arm32_local_stream_buffer_t *buffer = writing
			? &pair->incoming[1u - side] : &pair->incoming[side];
		if (writing && (!peer->references ||
		                (expected->shutdown & 2u) || (peer->shutdown & 1u)))
			return -L_EPIPE;
		if ((writing && peer == impl->agent_service_endpoint &&
		     local_stream_buffer_capacity(&pair->incoming[side]) -
		             pair->incoming[side].size >=
		         impl->local_service_response_capacity) ||
		    (writing && peer != impl->agent_service_endpoint &&
		     buffer->size < local_stream_buffer_capacity(buffer)) ||
		    (!writing && (buffer->size || !peer->references ||
		                  (expected->shutdown & 1u) || (peer->shutdown & 2u))))
			return 0;
		if ((expected->status_flags & ARM32_O_NONBLOCK) ||
		    (flags & ARM32_MSG_DONTWAIT))
			return -L_EAGAIN;
		if (wait_for_io_event(
		        impl, ARM32_LINUX_THREAD_WAIT_POLL,
		        ARM32_IO_MASK_BIT(FD_LOCAL_STREAM), &observed_io, 0, 0, 0))
			return -L_EINTR;
	}
}

static int32_t sys_local_stream_read(
	arm32_linux_impl_t *impl, int fd, uint32_t address, uint32_t length,
	uint32_t flags)
{
	if (!length)
		return 0;
	if ((impl->fds[fd].local_stream->status_flags & 3u) == 1u)
		return -L_EBADF;
	int32_t ready = wait_for_local_stream(impl, fd, 0, flags);
	if (ready != 0)
		return ready;
	arm32_local_stream_endpoint_t *endpoint = impl->fds[fd].local_stream;
	arm32_local_stream_buffer_t *buffer =
		&endpoint->pair->incoming[endpoint->side];
	if (!buffer->size)
		return 0;
	size_t count = length;
	if (count > buffer->size)
		count = buffer->size;
	if (count > ARM32_SOCKET_BUFFER_CAPACITY)
		count = ARM32_SOCKET_BUFFER_CAPACITY;
	uint8_t bytes[ARM32_SOCKET_BUFFER_CAPACITY];
	(void)local_stream_buffer_peek(buffer, bytes, count);
	if (guest_write(impl, address, bytes, count) != 0)
		return -L_EFAULT;
	if (!(flags & ARM32_MSG_PEEK)) {
		local_stream_buffer_consume(buffer, count);
		if (count)
			signal_io_state_mask(impl, ARM32_IO_MASK_BIT(FD_LOCAL_STREAM));
	}
	return (int32_t)count;
}

static int32_t sys_local_stream_write(
	arm32_linux_impl_t *impl, int fd, uint32_t address, uint32_t length,
	uint32_t flags)
{
	if (!length)
		return 0;
	if ((impl->fds[fd].local_stream->status_flags & 3u) == 0u)
		return -L_EBADF;
	int32_t ready = wait_for_local_stream(impl, fd, 1, flags);
	if (ready != 0)
		return ready;
	arm32_local_stream_endpoint_t *endpoint = impl->fds[fd].local_stream;
	arm32_local_stream_endpoint_t *peer =
		&endpoint->pair->endpoints[1u - endpoint->side];
	if (peer == impl->agent_service_endpoint) {
		arm32_local_stream_buffer_t *incoming =
			&endpoint->pair->incoming[endpoint->side];
		if (local_stream_buffer_capacity(incoming) - incoming->size <
		    impl->local_service_response_capacity)
			return -L_EAGAIN;
		size_t count = length;
		if (count > ARM32_SOCKET_BUFFER_CAPACITY)
			count = ARM32_SOCKET_BUFFER_CAPACITY;
		uint8_t bytes[ARM32_SOCKET_BUFFER_CAPACITY];
		if (guest_read(impl, address, bytes, count) != 0)
			return -L_EFAULT;
		uint8_t *response = NULL;
		size_t response_bytes = 0;
		endpoint->references++;
		endpoint->service_calls++;
		host_service_call_t call = begin_host_service(impl);
		int result = impl->local_service_exchange(
			impl->local_service_user, bytes, count,
			&response, &response_bytes);
		end_host_service(impl, call);
		endpoint->service_calls--;
		if (peer != impl->agent_service_endpoint || (endpoint->shutdown & 1u)) {
			free(response);
			release_local_stream(endpoint);
			return (int32_t)count;
		}
		if (result != 0 ||
		    response_bytes > impl->local_service_response_capacity ||
		    response_bytes >
		        local_stream_buffer_capacity(incoming) - incoming->size ||
		    (response_bytes && !response)) {
			free(response);
			fprintf(
				stderr,
				"[arm32-net] Spike 2 conagent exchange failed or overflowed\n");
			release_local_stream(endpoint);
			return -L_EIO;
		}
		(void)local_stream_buffer_write(
			incoming, response, response_bytes);
		free(response);
		release_local_stream(endpoint);
		if (response_bytes)
			signal_io_state_mask(impl, ARM32_IO_MASK_BIT(FD_LOCAL_STREAM));
		return (int32_t)count;
	}
	arm32_local_stream_buffer_t *buffer =
		&endpoint->pair->incoming[1u - endpoint->side];
	size_t count = local_stream_buffer_capacity(buffer) - buffer->size;
	if (count > length)
		count = length;
	uint8_t bytes[ARM32_SOCKET_BUFFER_CAPACITY];
	if (guest_read(impl, address, bytes, count) != 0)
		return -L_EFAULT;
	size_t written = local_stream_buffer_write(buffer, bytes, count);
	if (written)
		signal_io_state_mask(impl, ARM32_IO_MASK_BIT(FD_LOCAL_STREAM));
	return (int32_t)written;
}

/* Guest memory and the descriptor table stay under the BQL. The host
 * stream reads into a private buffer, never directly into guest memory. */
static int32_t read_file(arm32_linux_impl_t *impl, arm32_fd_t *entry,
	uint32_t address, uint32_t length, int64_t offset)
{
	uint8_t local[16384];
	uint8_t *buffer = local;
	size_t capacity = sizeof(local);
	arm32_linux_thread_t *thread = impl->dispatch_thread;
	if (length > capacity && thread) {
		if (!thread->read_scratch)
			thread->read_scratch = (uint8_t *)malloc(131072u);
		if (thread->read_scratch) {
			buffer = thread->read_scratch;
			capacity = 131072u;
		}
	}
	int64_t saved = -1;
	if (offset >= 0) {
		saved = fd_stream_tell(entry);
		if (saved < 0) return -L_ESPIPE;
		if (fd_stream_seek(entry, offset, SEEK_SET) != 0) {
			(void)fd_stream_seek(entry, saved, SEEK_SET);
			return -L_EINVAL;
		}
	}
	uint64_t started = impl->boot_profile ? monotonic_nanoseconds() : 0;
	uint32_t total = 0;
	int error = 0;
	entry->reading = thread && (entry->flags & 3u) == 0;
	while (total < length) {
		size_t chunk = length - total;
		if (chunk > capacity) chunk = capacity;
		if (chunk > sizeof(local) &&
		    (!impl->dispatch_cpu ||
		     kiki_cpu_check_memory(impl->dispatch_cpu, (uint64_t)address + total,
		         chunk, KIKI_CPU_WRITE) != KIKI_CPU_OK))
			chunk = sizeof(local);
		int failed = 0;
		host_io_wait_t wait = {0};
		if (entry->reading) wait = begin_io_wait(impl, ARM32_BOOT_WAIT_IO_INDEF);
		size_t count = fd_stream_read(entry, buffer, chunk, &failed);
		if (entry->reading) end_io_wait(impl, wait);
		if (count && guest_write(impl, address + total, buffer, count) != 0) {
			error = -L_EFAULT;
			break;
		}
		total += (uint32_t)count;
		if (failed) error = -L_EIO;
		if (count < chunk) break;
	}
	int32_t result = total ? (int32_t)total : error;
	if (saved >= 0 && fd_stream_seek(entry, saved, SEEK_SET) != 0 && result >= 0)
		result = -L_EIO;
	entry->reading = 0;
	if (impl->read_waiters) host_cond_broadcast(&impl->read_done);
	if (started) {
		impl->boot_profile->read_calls++;
		impl->boot_profile->read_bytes += total;
		impl->boot_profile->read_ns += monotonic_nanoseconds() - started;
	}
	return result;
}

static int32_t sys_read(arm32_linux_impl_t *impl, int fd, uint32_t address,
                        uint32_t length)
{
	if (!fd_ready(impl, fd))
		return -L_EBADF;
	if (length > INT32_MAX)
		return -L_EINVAL;
	if (impl->fds[fd].type == FD_SPIKE2_UART)
		return sys_uart_read(impl, fd, address, length);
	if (impl->fds[fd].type == FD_SPIKE2_SPI)
		return -L_EINVAL;
	if (impl->fds[fd].type == FD_SPIKE2_I2C)
		return sys_i2c_read(impl, address, length);
	if (impl->fds[fd].type == FD_KIKI_GL ||
	    impl->fds[fd].type == FD_KIKI_VIDEO)
		return sys_kiki_gl_read(impl, fd, address, length);
	if (impl->fds[fd].type == FD_PROC_TEXT ||
	    impl->fds[fd].type == FD_GPIO_SYSFS)
		return sys_proc_text_read(impl, fd, address, length);
	if (impl->fds[fd].type == FD_EVENTFD)
		return sys_eventfd_read(impl, fd, address, length);
	if (impl->fds[fd].type == FD_HTTP_STREAM)
		return sys_http_stream_read(impl, fd, address, length, 0);
	if (impl->fds[fd].type == FD_LOCAL_STREAM)
		return sys_local_stream_read(impl, fd, address, length, 0);
	if (impl->fds[fd].type == FD_HOST_DIRECTORY)
		return -L_EISDIR;
	if (impl->fds[fd].type == FD_HOST_FILE)
		return read_file(impl, &impl->fds[fd], address, length, -1);
	if (impl->fds[fd].type == FD_STDIN || impl->fds[fd].type == FD_NULL)
		return 0;
	uint8_t buffer[16384];
	uint32_t total = 0;
	while (total < length) {
		size_t chunk = length - total;
		if (chunk > sizeof(buffer)) chunk = sizeof(buffer);
		switch (impl->fds[fd].type) {
		case FD_ZERO:
			memset(buffer, 0, chunk); break;
		case FD_RANDOM:
			for (size_t index = 0; index < chunk; index++) {
				if ((index & 3u) == 0) next_random(impl);
				buffer[index] = (uint8_t)(impl->random_state >> ((index & 3u) * 8u));
			}
			break;
		default:
			return -L_EBADF;
		}
		if (guest_write(impl, address + total, buffer, chunk) != 0)
			return total ? (int32_t)total : -L_EFAULT;
		total += (uint32_t)chunk;
	}
	return (int32_t)total;
}

static int32_t sys_write(arm32_linux_impl_t *impl, int fd, uint32_t address,
	                     uint32_t length)
{
	if (!fd_ready(impl, fd))
		return -L_EBADF;
	if (length > INT32_MAX)
		return -L_EINVAL;
	if (impl->fds[fd].type == FD_SPIKE2_UART)
		return sys_uart_write(impl, fd, address, length);
	if (impl->fds[fd].type == FD_SPIKE2_SPI)
		return -L_EINVAL;
	if (impl->fds[fd].type == FD_SPIKE2_I2C)
		return sys_i2c_write(impl, address, length);
	if (impl->fds[fd].type == FD_KIKI_PCM ||
	    impl->fds[fd].type == FD_KIKI_PCM_CABINET) {
		/* Spike 2's second SGTL5000 ("sgtl5000center") drives the cabinet
		 * speaker; its stream has its own sink so the host can mix it. */
		arm32_linux_pcm_write_t sink =
			impl->fds[fd].type == FD_KIKI_PCM_CABINET
				? impl->cabinet_pcm_write : impl->pcm_write;
		if ((length & 3u) != 0)
			return -L_EINVAL;
		int16_t samples[4096u * 2u];
		uint32_t total = 0;
		while (total < length) {
			uint32_t chunk = length - total;
			if (chunk > sizeof(samples))
				chunk = sizeof(samples);
			if (guest_read(impl, address + total, samples, chunk) != 0)
				return total ? (int32_t)total : -L_EFAULT;
			size_t frames = chunk / 4u;
			int ff_armed = atomic_load_explicit(
				&impl->boot_ff_armed, memory_order_relaxed) != 0;
			int nz = 0;
			if (ff_armed || impl->boot_profile) {
				for (size_t si = 0; si < frames * 2u; si++) {
					if (samples[si] != 0) { nz = 1; break; }
				}
			}
			size_t accepted;
			if (ff_armed && !nz) {
				/* During boot fast-forwarding, silent PCM writes are absorbed
				 * without filling the host audio ring. The first non-zero
				 * sample disarms fast-forwarding immediately below. */
				accepted = frames;
			} else {
				if (ff_armed && nz) {
					host_mutex_lock(&impl->state_lock);
					boot_ff_disarm_locked(impl, "audio_nonzero");
					host_mutex_unlock(&impl->state_lock);
				}
				accepted = sink(impl->pcm_user, samples, frames);
				if (accepted > frames)
					accepted = frames;
			}
			if (impl->boot_profile && accepted > 0) {
				arm32_boot_profile_t *bp = impl->boot_profile;
				if (!bp->audio_pcm_started) {
					host_mutex_lock(&impl->state_lock);
					uint64_t now = monotonic_nanoseconds();
					boot_profile_account_locked(impl, now);
					bp->audio_pcm_started = 1;
					if (bp->start_ns)
						bp->first_audio_pcm_us =
							(now - bp->start_ns) / UINT64_C(1000);
					host_mutex_unlock(&impl->state_lock);
				}
				bp->audio_pcm_writes++;
				if (nz) {
					bp->audio_pcm_nonzero_writes++;
					if (!bp->first_nonzero_audio_pcm_us && bp->start_ns)
						bp->first_nonzero_audio_pcm_us =
							(monotonic_nanoseconds() - bp->start_ns) / UINT64_C(1000);
				}
			}
			total += (uint32_t)accepted * 4u;
			if (accepted < frames)
				break;
		}
		return (int32_t)total;
	}
	if (impl->fds[fd].type == FD_KIKI_VIDEO)
		return sys_kiki_video_write(impl, fd, address, length);
	if (impl->fds[fd].type == FD_KIKI_GL)
		return sys_kiki_gl_write(impl, fd, address, length);
	if (impl->fds[fd].type == FD_GPIO_SYSFS)
		return (int32_t)length;
	if (impl->fds[fd].type == FD_PROC_TEXT)
		return sys_proc_text_write(impl, fd, address, length);
	if (impl->fds[fd].type == FD_EVENTFD)
		return sys_eventfd_write(impl, fd, address, length);
	if (impl->fds[fd].type == FD_HTTP_STREAM)
		return sys_http_stream_write(impl, fd, address, length);
	if (impl->fds[fd].type == FD_LOCAL_STREAM)
		return sys_local_stream_write(impl, fd, address, length, 0);
	if (impl->fds[fd].type == FD_HOST_DIRECTORY)
		return -L_EISDIR;
	if (impl->fds[fd].type == FD_STDOUT ||
	    impl->fds[fd].type == FD_STDERR) {
		int stream = impl->fds[fd].type == FD_STDERR;
		if (!impl->stdio_tap_calls[stream])
			(void)kiki_run_log_printf(
				"fd_evidence.log",
				"[fd-evidence] first guest write fd=%d length=%u\n",
				stream + 1, length);
		impl->stdio_tap_calls[stream]++;
		impl->stdio_tap_bytes[stream] += length;
	}
	uint8_t buffer[16384];
	uint32_t total = 0;
	while (total < length) {
		size_t chunk = length - total;
		if (chunk > sizeof(buffer)) chunk = sizeof(buffer);
		if (guest_read(impl, address + total, buffer, chunk) != 0)
			return total ? (int32_t)total : -L_EFAULT;
		size_t count;
		switch (impl->fds[fd].type) {
		case FD_HOST_FILE: count = fwrite(buffer, 1, chunk, impl->fds[fd].file); break;
		case FD_STDOUT:
		case FD_STDERR: {
			/* The guest shim's video trace ([gst-trace] lines) always runs;
			 * it stays in the evidence ring unless KIKI_VIDEO_TIMING=1 asks
			 * for it in game.log and on the console. */
			static int trace_to_log = -1;
			if (trace_to_log < 0) {
				const char *timing = kiki_diagnostic_getenv("KIKI_VIDEO_TIMING");
				trace_to_log = timing && timing[0] == '1' && timing[1] == '\0';
			}
			if (!trace_to_log && chunk >= 11u &&
			    !memcmp(buffer, "[gst-trace]", 11u)) {
				kiki_run_log_evidence_write("game.log", buffer, chunk);
				count = chunk;
				break;
			}
			(void)kiki_run_log_write("game.log", buffer, chunk);
			count = chunk;
			if (kiki_run_log_console_enabled()) {
				FILE *sink = impl->fds[fd].type == FD_STDERR ? stderr : stdout;
				count = fwrite(buffer, 1, chunk, sink);
				fflush(sink);
			}
			break;
		}
		case FD_NULL: case FD_ZERO: case FD_RANDOM: count = chunk; break;
		default: return -L_EBADF;
		}
		total += (uint32_t)count;
		if (count < chunk) return total ? (int32_t)total : -L_EIO;
	}
	return (int32_t)total;
}

static int is_live_text_path(const char *guest)
{
	return !strcmp(
		guest, "/sys/bus/iio/devices/iio:device0/in_power_input");
}

/* The guest polls this sysfs value by rewinding its boot-time descriptor. */
static void refresh_live_virtual_text(arm32_linux_impl_t *impl, int fd)
{
	if (impl->fds[fd].type != FD_PROC_TEXT ||
	    !is_live_text_path(impl->fds[fd].guest_path))
		return;
	uint8_t *text = NULL;
	size_t length = 0;
	if (!build_virtual_text(
	        impl, impl->fds[fd].guest_path, &text, &length))
		return;
	free(impl->fds[fd].gl_response);
	impl->fds[fd].gl_response = text;
	impl->fds[fd].gl_response_length = length;
}

static int32_t sys_send(arm32_linux_impl_t *impl, int fd, uint32_t address,
	                    uint32_t length, uint32_t flags)
{
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX || impl->fds[fd].type == FD_UNUSED)
		return -L_EBADF;
	if ((impl->fds[fd].mode & 0170000u) != 0140000u) return -L_ENOTSOCK;
	if (flags & ~(ARM32_MSG_NOSIGNAL | ARM32_MSG_DONTWAIT))
		return -L_EOPNOTSUPP;
	if (length > INT32_MAX) return -L_EINVAL;
	if (impl->fds[fd].type == FD_HTTP_STREAM)
		return sys_write(impl, fd, address, length);
	if (impl->fds[fd].type != FD_LOCAL_STREAM)
		return -L_ENOTSOCK;
	return sys_local_stream_write(impl, fd, address, length, flags);
}

static int32_t sys_recv(arm32_linux_impl_t *impl, int fd, uint32_t address,
	                    uint32_t length, uint32_t flags)
{
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX || impl->fds[fd].type == FD_UNUSED)
		return -L_EBADF;
	if ((impl->fds[fd].mode & 0170000u) != 0140000u) return -L_ENOTSOCK;
	if (flags & ~(ARM32_MSG_PEEK | ARM32_MSG_DONTWAIT))
		return -L_EOPNOTSUPP;
	if (length > INT32_MAX) return -L_EINVAL;
	if (impl->fds[fd].type == FD_HTTP_STREAM)
		return sys_http_stream_read(impl, fd, address, length, flags);
	if (impl->fds[fd].type != FD_LOCAL_STREAM)
		return -L_ENOTSOCK;
	return sys_local_stream_read(impl, fd, address, length, flags);
}

/* These calls operate only on runtime-owned sockets. They never create a
 * host socket or turn sendto's address into a new connection. */
static int32_t socket_transfer_error(arm32_linux_impl_t *impl, int fd)
{
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX || impl->fds[fd].type == FD_UNUSED)
		return -L_EBADF;
	arm32_fd_t *entry = &impl->fds[fd];
	if ((entry->mode & 0170000u) != 0140000u)
		return -L_ENOTSOCK;
	if (entry->type == FD_LOCAL_SOCKET)
		return -L_ENOTCONN;
	if (entry->type != FD_LOCAL_STREAM && entry->type != FD_HTTP_STREAM)
		return -L_EOPNOTSUPP;
	return 0;
}

static int32_t sys_shutdown(arm32_linux_impl_t *impl, int fd, uint32_t how)
{
	int32_t error = socket_transfer_error(impl, fd);
	if (error) return error;
	if (how > 2u) return -L_EINVAL;
	uint8_t mask = (uint8_t)(how + 1u);
	arm32_fd_t *entry = &impl->fds[fd];
	if (entry->type == FD_LOCAL_STREAM)
		entry->local_stream->shutdown |= mask;
	else
		entry->socket_shutdown |= mask;
	signal_io_state_mask(impl, ARM32_IO_MASK_BIT(entry->type));
	/* Keep descriptors and queued bytes alive. Reads drain queued data before
	 * EOF, and dup aliases observe the same local-stream shutdown state. */
	return 0;
}

static int32_t sys_sendto(
	arm32_linux_impl_t *impl, int fd, uint32_t address, uint32_t length,
	uint32_t flags, uint32_t destination, uint32_t destination_length)
{
	int32_t error = socket_transfer_error(impl, fd);
	if (error) return error;
	/* MSG_NOSIGNAL is safe: this bounded layer reports EPIPE directly. */
	if (flags & ~(ARM32_MSG_NOSIGNAL | ARM32_MSG_DONTWAIT))
		return -L_EOPNOTSUPP;
	if (destination && destination_length) {
		uint8_t sockaddr[128];
		if (destination_length > sizeof(sockaddr)) return -L_EINVAL;
		if (guest_read(impl, destination, sockaddr, destination_length) != 0)
			return -L_EFAULT;
		if (impl->fds[fd].type == FD_LOCAL_STREAM) return -L_EISCONN;
		/* Connected INET streams ignore the supplied destination. */
	}
	return sys_send(impl, fd, address, length, flags);
}

static int32_t sys_recvfrom(
	arm32_linux_impl_t *impl, int fd, uint32_t address, uint32_t length,
	uint32_t flags, uint32_t source, uint32_t source_length)
{
	int32_t error = socket_transfer_error(impl, fd);
	if (error) return error;
	if (flags & ~(ARM32_MSG_PEEK | ARM32_MSG_DONTWAIT))
		return -L_EOPNOTSUPP;
	uint32_t capacity = 0;
	uint8_t peer[28] = {0};
	uint32_t total = 0;
	if (impl->fds[fd].type == FD_HTTP_STREAM) {
		total = impl->fds[fd].socket_peer_address_length;
		memcpy(peer, impl->fds[fd].socket_peer_address, total);
	}
	if (source) {
		if (guest_read(impl, source_length, &capacity, sizeof(capacity)) != 0)
			return -L_EFAULT;
		if ((int32_t)capacity < 0) return -L_EINVAL;
		/* Probe output mappings before consuming queued bytes. Local stream
		 * peers currently expose no source address (length zero). */
		uint32_t copied = capacity < total ? capacity : total;
		uint8_t original[28];
		if ((copied && (guest_read(impl, source, original, copied) != 0 ||
		                guest_write(impl, source, original, copied) != 0)) ||
		    guest_write(impl, source_length, &capacity, sizeof(capacity)) != 0)
			return -L_EFAULT;
	}
	int32_t result = sys_recv(impl, fd, address, length, flags);
	if (result < 0 || !source) return result;
	uint32_t copied = capacity < total ? capacity : total;
	if ((copied && guest_write(impl, source, peer, copied) != 0) ||
	    guest_write(impl, source_length, &total, sizeof(total)) != 0)
		return -L_EFAULT;
	return result;
}

static int32_t sys_lseek(arm32_linux_impl_t *impl, int fd, int32_t offset, int whence)
{
	if (!fd_ready(impl, fd))
		return -L_EBADF;
	if (impl->fds[fd].type == FD_HOST_DIRECTORY) {
		arm32_directory_t *directory = impl->fds[fd].directory;
		if (!directory || whence != SEEK_SET || offset < 0 ||
		    (uint32_t)offset > directory->count)
			return -L_EINVAL;
		directory->position = (size_t)offset;
		return offset;
	}
	if (impl->fds[fd].type == FD_PROC_TEXT ||
	    impl->fds[fd].type == FD_GPIO_SYSFS) {
		int64_t base;
		if (whence == SEEK_SET)
			base = 0;
		else if (whence == SEEK_CUR)
			base = (int64_t)impl->fds[fd].gl_response_offset;
		else if (whence == SEEK_END)
			base = (int64_t)impl->fds[fd].gl_response_length;
		else
			return -L_EINVAL;
		int64_t position = base + offset;
		if (position < 0)
			return -L_EINVAL;
		if (position == 0)
			refresh_live_virtual_text(impl, fd);
		if ((uint64_t)position > impl->fds[fd].gl_response_length)
			position = (int64_t)impl->fds[fd].gl_response_length;
		impl->fds[fd].gl_response_offset = (size_t)position;
		signal_io_state_mask(impl, ARM32_IO_MASK_BIT(impl->fds[fd].type));
		return (int32_t)position;
	}
	if (impl->fds[fd].type != FD_HOST_FILE)
		return -L_ESPIPE;
	if (whence < SEEK_SET || whence > SEEK_END ||
	    fd_stream_seek(&impl->fds[fd], offset, whence) != 0)
		return -L_EINVAL;
	int64_t result = fd_stream_tell(&impl->fds[fd]);
	return result < 0 || result > INT32_MAX ? -L_EOVERFLOW : (int32_t)result;
}

static int32_t sys_llseek(
	arm32_linux_impl_t *impl, int fd, uint32_t offset_high,
	uint32_t offset_low, uint32_t result_address, int whence)
{
	if (!fd_ready(impl, fd))
		return -L_EBADF;
	if (impl->fds[fd].type == FD_HOST_DIRECTORY) {
		arm32_directory_t *directory = impl->fds[fd].directory;
		uint64_t offset = ((uint64_t)offset_high << 32) | offset_low;
		if (!directory || whence != SEEK_SET || offset > directory->count)
			return -L_EINVAL;
		directory->position = (size_t)offset;
		return guest_write(
			impl, result_address, &offset, sizeof(offset)) == 0
			? 0 : -L_EFAULT;
	}
	if (impl->fds[fd].type == FD_PROC_TEXT ||
	    impl->fds[fd].type == FD_GPIO_SYSFS) {
		uint64_t encoded = ((uint64_t)offset_high << 32) | offset_low;
		int64_t offset = (int64_t)encoded;
		int64_t base;
		if (whence == SEEK_SET)
			base = 0;
		else if (whence == SEEK_CUR)
			base = (int64_t)impl->fds[fd].gl_response_offset;
		else if (whence == SEEK_END)
			base = (int64_t)impl->fds[fd].gl_response_length;
		else
			return -L_EINVAL;
		if ((offset > 0 && base > INT64_MAX - offset) ||
		    (offset < 0 && base < INT64_MIN - offset))
			return -L_EINVAL;
		int64_t position = base + offset;
		if (position < 0)
			return -L_EINVAL;
		if (position == 0)
			refresh_live_virtual_text(impl, fd);
		if ((uint64_t)position > impl->fds[fd].gl_response_length)
			position = (int64_t)impl->fds[fd].gl_response_length;
		impl->fds[fd].gl_response_offset = (size_t)position;
		signal_io_state_mask(impl, ARM32_IO_MASK_BIT(impl->fds[fd].type));
		uint64_t result = (uint64_t)position;
		return guest_write(
			impl, result_address, &result, sizeof(result)) == 0
			? 0 : -L_EFAULT;
	}
	if (impl->fds[fd].type != FD_HOST_FILE)
		return -L_ESPIPE;
	if (whence < SEEK_SET || whence > SEEK_END)
		return -L_EINVAL;
	uint64_t encoded = ((uint64_t)offset_high << 32) | offset_low;
	int64_t offset = (int64_t)encoded;
	if (fd_stream_seek(&impl->fds[fd], offset, whence) != 0)
		return -L_EINVAL;
	int64_t position = fd_stream_tell(&impl->fds[fd]);
	if (position < 0)
		return -L_EIO;
	uint64_t result = (uint64_t)position;
	return guest_write(
		impl, result_address, &result, sizeof(result)) == 0
		? 0 : -L_EFAULT;
}

static int32_t sys_pread64(
	arm32_linux_impl_t *impl, int fd, uint32_t address, uint32_t length,
	uint32_t offset_low, uint32_t offset_high)
{
	if (!fd_ready(impl, fd))
		return -L_EBADF;
	if (impl->fds[fd].type == FD_PROC_TEXT ||
	    impl->fds[fd].type == FD_GPIO_SYSFS) {
		if (impl->fds[fd].type == FD_PROC_TEXT &&
		    (impl->fds[fd].flags & 3u) == 1u)
			return -L_EBADF;
		if (length > INT32_MAX)
			return -L_EINVAL;
		uint64_t offset = ((uint64_t)offset_high << 32) | offset_low;
		if (offset >= impl->fds[fd].gl_response_length)
			return 0;
		size_t remaining = impl->fds[fd].gl_response_length - (size_t)offset;
		size_t count = length < remaining ? length : remaining;
		return guest_write(
			impl, address, impl->fds[fd].gl_response + offset, count) == 0
			? (int32_t)count : -L_EFAULT;
	}
	if (impl->fds[fd].type != FD_HOST_FILE)
		return -L_ESPIPE;
	if (length > INT32_MAX)
		return -L_EINVAL;
	if ((uint64_t)address + length > (uint64_t)UINT32_MAX + 1u)
		return -L_EFAULT;
	uint64_t encoded_offset =
		((uint64_t)offset_high << 32) | offset_low;
	if (encoded_offset > INT64_MAX)
		return -L_EINVAL;

	return read_file(impl, &impl->fds[fd], address, length, (int64_t)encoded_offset);
}

static int32_t sys_pwrite64(
	arm32_linux_impl_t *impl, int fd, uint32_t length)
{
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
	    impl->fds[fd].type == FD_UNUSED)
		return -L_EBADF;
	/* The reference GPIO shim accepts and discards positional writes without
	 * consulting the guest buffer or offset. Other descriptors retain the
	 * fail-closed behavior ARM32 had before pwrite64 was needed here. */
	if (impl->fds[fd].type == FD_GPIO_SYSFS)
		return length > INT32_MAX ? -L_EINVAL : (int32_t)length;
	return -L_ESPIPE;
}

static int32_t uart_write_u32(
	arm32_linux_impl_t *impl, uint32_t address, uint32_t value)
{
	return guest_write(impl, address, &value, sizeof(value)) == 0
		? 0 : -L_EFAULT;
}

static int32_t sys_uart_ioctl(
	arm32_linux_impl_t *impl, uint32_t request, uint32_t argument)
{
	switch (request) {
	case ARM32_TCGETS: {
		uint8_t termios[ARM32_TERMIOS_SIZE];
		host_mutex_lock(&impl->uart_lock);
		memcpy(termios, impl->uart_termios, sizeof(termios));
		host_mutex_unlock(&impl->uart_lock);
		return guest_write(impl, argument, termios, sizeof(termios)) == 0
			? 0 : -L_EFAULT;
	}
	case ARM32_TCSETS:
	case ARM32_TCSETSW:
	case ARM32_TCSETSF: {
		uint8_t termios[ARM32_TERMIOS_SIZE];
		if (guest_read(impl, argument, termios, sizeof(termios)) != 0)
			return -L_EFAULT;
		host_mutex_lock(&impl->uart_lock);
		memcpy(impl->uart_termios, termios, sizeof(termios));
		if (request == ARM32_TCSETSF)
			uart_discard_rx(impl);
		signal_uart_ready_locked(impl);
		host_mutex_unlock(&impl->uart_lock);
		return 0;
	}
	case ARM32_TCXONC:
		return argument <= 3u ? 0 : -L_EINVAL;
	case ARM32_TCSBRK:
		return 0;
	case ARM32_TCFLSH:
		if (argument > 2u)
			return -L_EINVAL;
		if (argument == 0u || argument == 2u) {
			host_mutex_lock(&impl->uart_lock);
			uart_discard_rx(impl);
			host_mutex_unlock(&impl->uart_lock);
		}
		return 0;
	case ARM32_TIOCOUTQ:
		return uart_write_u32(impl, argument, 0);
	case ARM32_FIONREAD: {
		host_mutex_lock(&impl->uart_lock);
		uint32_t pending = (uint32_t)spike2_uart_pending(impl->spike2_uart);
		host_mutex_unlock(&impl->uart_lock);
		return uart_write_u32(impl, argument, pending);
	}
	case ARM32_TIOCMGET: {
		host_mutex_lock(&impl->uart_lock);
		uint32_t bits = impl->uart_modem_bits;
		host_mutex_unlock(&impl->uart_lock);
		return uart_write_u32(impl, argument, bits);
	}
	case ARM32_TIOCMBIS:
	case ARM32_TIOCMBIC:
	case ARM32_TIOCMSET: {
		uint32_t bits = 0;
		if (guest_read(impl, argument, &bits, sizeof(bits)) != 0)
			return -L_EFAULT;
		host_mutex_lock(&impl->uart_lock);
		if (request == ARM32_TIOCMBIS)
			impl->uart_modem_bits |= bits;
		else if (request == ARM32_TIOCMBIC)
			impl->uart_modem_bits &= ~bits;
		else
			impl->uart_modem_bits = bits;
		host_mutex_unlock(&impl->uart_lock);
		return 0;
	}
	case ARM32_TIOCGSERIAL: {
		uint8_t serial[ARM32_SERIAL_STRUCT_SIZE];
		host_mutex_lock(&impl->uart_lock);
		memcpy(serial, impl->uart_serial, sizeof(serial));
		host_mutex_unlock(&impl->uart_lock);
		return guest_write(impl, argument, serial, sizeof(serial)) == 0
			? 0 : -L_EFAULT;
	}
	case ARM32_TIOCSSERIAL: {
		uint8_t serial[ARM32_SERIAL_STRUCT_SIZE];
		if (guest_read(impl, argument, serial, sizeof(serial)) != 0)
			return -L_EFAULT;
		host_mutex_lock(&impl->uart_lock);
		memcpy(impl->uart_serial, serial, sizeof(serial));
		host_mutex_unlock(&impl->uart_lock);
		return 0;
	}
	default:
		return -L_ENOTTY;
	}
}

static int spike2_spi_guest_read(
	void *user, uint64_t address, void *destination, size_t length)
{
	arm32_linux_impl_t *impl = (arm32_linux_impl_t *)user;
	if (address > UINT32_MAX ||
	    length > (uint64_t)UINT32_MAX + 1u - address)
		return -1;
	return guest_read(impl, (uint32_t)address, destination, length);
}

static int spike2_spi_guest_write(
	void *user, uint64_t address, const void *source, size_t length)
{
	arm32_linux_impl_t *impl = (arm32_linux_impl_t *)user;
	if (address > UINT32_MAX ||
	    length > (uint64_t)UINT32_MAX + 1u - address)
		return -1;
	return guest_write(impl, (uint32_t)address, source, length);
}

static int32_t sys_spi_ioctl(
	arm32_linux_impl_t *impl, uint32_t request, uint32_t argument)
{
	spike2_spi_guest_memory_t memory = {
		.user = impl,
		.read = spike2_spi_guest_read,
		.write = spike2_spi_guest_write,
	};
	int result = spike2_spi_ioctl(
		impl->spike2_spi, request, argument, &memory);
	if (result >= 0)
		return result;
	switch (result) {
	case SPIKE2_SPI_UNSUPPORTED_REQUEST:
		return -L_ENOTTY;
	case SPIKE2_SPI_GUEST_MEMORY_ERROR:
	case SPIKE2_SPI_INVALID_TRANSFER_POINTER:
		return -L_EFAULT;
	case SPIKE2_SPI_INVALID_ARGUMENT:
	case SPIKE2_SPI_INVALID_TRANSFER_LENGTH:
	default:
		return -L_EINVAL;
	}
}

static void handoff_after_spi_poll(arm32_linux_impl_t *impl)
{
	kiki_cpu_t *polling_cpu = impl->dispatch_cpu;
	arm32_linux_thread_t *polling_thread = impl->dispatch_thread;
	/* The CPU-board SPI worker polls without blocking. Give sibling guest
	 * threads a bounded opportunity to acquire the cooperative execution lock
	 * instead of letting this worker immediately win it again. During boot
	 * fast-forwarding, park on a wakeable guest-time deadline so idle virtual
	 * time advances without burning 1 ms of wall time per poll. */
	if (atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed)) {
		/* Synthetic host throttle for the SPI poller: use a 5 ms virtual
		 * cadence while boot fast-forwarding is armed so it does not
		 * force 10,000+ 1 ms virtual jumps before startup completes. */
		uint64_t delay_ns = UINT64_C(5000000);
		uint64_t deadline_ns = guest_monotonic_nanoseconds(impl);
		deadline_ns = delay_ns > UINT64_MAX - deadline_ns
			? UINT64_MAX : deadline_ns + delay_ns;
		uint64_t deadline_clock_ns =
			guest_monotonic_ns_to_clock_ns(impl, deadline_ns);
		host_cond_t *wait_cond =
			(polling_thread && polling_thread->io_cond_initialized)
				? &polling_thread->io_cond : &impl->io_ready_cond;
		arm32_boot_ff_wakes_t wakes = {0, 0};
		uint64_t bp_spi_start = 0u;
		host_mutex_lock(&impl->state_lock);
		if (impl->boot_profile) {
			bp_spi_start = monotonic_nanoseconds();
			boot_profile_account_locked(impl, bp_spi_start);
			impl->boot_profile->finite_waiters++;
		}
		if (polling_thread) {
			set_thread_state_locked(
				polling_thread, ARM32_LINUX_THREAD_WAITING,
				ARM32_LINUX_THREAD_WAIT_POLL);
			polling_thread->timed_wait_kind = ARM32_TIMED_WAIT_STATE_COND;
			polling_thread->timed_wait_deadline_ns = deadline_clock_ns;
			polling_thread->timed_wait_cond = wait_cond;
		}
		bql_unlock(impl);
		boot_clock_maybe_advance_locked(impl, polling_thread, &wakes);
		if (wakes.wake_futex || wakes.wake_uart) {
			host_mutex_unlock(&impl->state_lock);
			boot_clock_flush_external_wakes(impl, &wakes);
			host_mutex_lock(&impl->state_lock);
		}
		while (!impl->stop_requested && !checkpoint_requested(impl)) {
			uint64_t now_ns = guest_monotonic_nanoseconds(impl);
			if (now_ns >= deadline_ns)
				break;
			if (atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed)) {
				uint64_t rem_ms = (deadline_ns - now_ns + UINT64_C(999999)) / UINT64_C(1000000);
				unsigned wait_ms = rem_ms > 50u ? 50u : (unsigned)(rem_ms ? rem_ms : 1u);
				(void)host_cond_timedwait(wait_cond, &impl->state_lock, wait_ms);
			} else {
				uint64_t wait_us = (deadline_ns - now_ns + UINT64_C(999)) / UINT64_C(1000);
				if (!wait_us) wait_us = 1u;
				if (wait_us > ARM32_SPI_POLL_HANDOFF_US)
					wait_us = ARM32_SPI_POLL_HANDOFF_US;
				(void)host_cond_timedwait_us(wait_cond, &impl->state_lock, wait_us);
			}
		}
		if (polling_thread) {
			polling_thread->timed_wait_kind = ARM32_TIMED_WAIT_NONE;
			polling_thread->timed_wait_deadline_ns = 0u;
			polling_thread->timed_wait_cond = NULL;
		}
		if (atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed) ||
		    impl->boot_profile)
			mark_thread_waking_locked(impl, polling_thread);
		host_mutex_unlock(&impl->state_lock);
		if (bp_spi_start)
			boot_profile_wait_exit(impl, polling_thread, ARM32_BOOT_WAIT_SPI,
				polling_thread ? polling_thread->current_pc : 0u,
				bp_spi_start, 1, 0, 1);
	} else {
		uint64_t bp_spi_start = boot_profile_wait_enter(impl, 1, 0);
		thread_begin_explicit_wait(
			polling_thread, ARM32_LINUX_THREAD_WAIT_POLL);
		bql_unlock(impl);
		host_sleep_us(ARM32_SPI_POLL_HANDOFF_US);
		if (bp_spi_start)
			boot_profile_wait_exit(impl, polling_thread, ARM32_BOOT_WAIT_SPI,
				polling_thread ? polling_thread->current_pc : 0u,
				bp_spi_start, 1, 0, 1);
	}
	/* Keep the poller classified as WAIT_POLL so it does not participate in
	 * the BQL fairness handoff, but retain the lock-contention duration in the
	 * scheduler diagnostics. */
	uint64_t bql_wait_started_ns = monotonic_nanoseconds();
	resume_guest_execution(impl, polling_thread, __func__);
	thread_account_bql_wait(polling_thread, bql_wait_started_ns);
	impl->dispatch_cpu = polling_cpu;
	impl->dispatch_thread = polling_thread;
	thread_end_explicit_wait(polling_thread);
}

static int spike2_i2c_guest_read(
	void *user, uint64_t address, void *destination, size_t length)
{
	arm32_linux_impl_t *impl = (arm32_linux_impl_t *)user;
	if (address > UINT32_MAX ||
	    length > (uint64_t)UINT32_MAX + 1u - address)
		return -1;
	return guest_read(impl, (uint32_t)address, destination, length);
}

static int spike2_i2c_guest_write(
	void *user, uint64_t address, const void *source, size_t length)
{
	arm32_linux_impl_t *impl = (arm32_linux_impl_t *)user;
	if (address > UINT32_MAX ||
	    length > (uint64_t)UINT32_MAX + 1u - address)
		return -1;
	return guest_write(impl, (uint32_t)address, source, length);
}

static int32_t sys_i2c_ioctl(
	arm32_linux_impl_t *impl, uint32_t request, uint32_t argument)
{
	spike2_i2c_guest_memory_t memory = {
		.user = impl,
		.read = spike2_i2c_guest_read,
		.write = spike2_i2c_guest_write,
	};
	int result = spike2_i2c_ioctl(
		impl->spike2_i2c, request, argument, &memory);
	if (result < 0)
		return i2c_status_to_linux(result);
	return result;
}

static int32_t sys_ioctl(
	arm32_linux_impl_t *impl, int fd, uint32_t request, uint32_t argument)
{
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX || impl->fds[fd].type == FD_UNUSED)
		return -L_EBADF;
	if (impl->fds[fd].type == FD_KIKI_PCM) {
		if (request != KIKI_AUDIO_MIXER_SET || !impl->mixer_write)
			return -L_ENOTTY;
		uint8_t bytes[12];
		if (!argument || guest_read(impl, argument, bytes, sizeof(bytes)) != 0)
			return -L_EFAULT;
		kiki_audio_mixer_command_t command;
		uint32_t words[3];
		for (unsigned i = 0; i < 3; ++i) {
			const uint8_t *p = bytes + i * 4;
			words[i] = (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
				((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
		}
		command.card = words[0];
		command.control = words[1];
		command.value = (int32_t)words[2];
		return impl->mixer_write(impl->pcm_user, &command);
	}
	if (impl->fds[fd].type == FD_SPIKE2_UART) {
		int32_t result = sys_uart_ioctl(impl, request, argument);
		if (uart_trace_enabled(impl))
			fprintf(stderr,
			        "[arm32-uart] ioctl fd=%d request=0x%08x "
			        "argument=0x%08x result=%d\n",
			        fd, request, argument, result);
		return result;
	}
	if (impl->fds[fd].type == FD_SPIKE2_SPI) {
		int32_t result = sys_spi_ioctl(impl, request, argument);
		if (result >= 0 && request == SPIKE2_SPI_IOC_MESSAGE_1)
			handoff_after_spi_poll(impl);
		return result;
	}
	if (impl->fds[fd].type == FD_SPIKE2_I2C)
		return sys_i2c_ioctl(impl, request, argument);
	if (impl->fds[fd].type == FD_LOCAL_STREAM &&
	    request == ARM32_FIONREAD) {
		arm32_local_stream_endpoint_t *endpoint =
			impl->fds[fd].local_stream;
		uint32_t pending = (uint32_t)
			endpoint->pair->incoming[endpoint->side].size;
		return uart_write_u32(impl, argument, pending);
	}
	if (impl->fds[fd].type == FD_HTTP_STREAM &&
	    request == ARM32_FIONREAD) {
		size_t remaining = impl->fds[fd].http_response_ready &&
			impl->fds[fd].http_response_offset <
				impl->fds[fd].http_response_length
			? impl->fds[fd].http_response_length -
				impl->fds[fd].http_response_offset
			: 0u;
		if (remaining > UINT32_MAX)
			remaining = UINT32_MAX;
		return uart_write_u32(impl, argument, (uint32_t)remaining);
	}
	if (impl->fds[fd].type == FD_INET_DGRAM) {
		uint8_t interface_request[32];
		static const uint8_t mac_address[6] = {
			0x02, 0x4b, 0x49, 0x4b, 0x49, 0x32,
		};
		if (guest_read(
		        impl, argument, interface_request,
		        sizeof(interface_request)) != 0)
			return -L_EFAULT;
		int32_t result = 0;
		if (request == ARM32_SIOCGIFNAME) {
			uint32_t interface_index = 0;
			memcpy(
				&interface_index, interface_request + 16,
				sizeof(interface_index));
			if (interface_index != ARM32_SYNTHETIC_INTERFACE_INDEX)
				result = -L_ENOENT;
			else {
				memset(interface_request, 0, 16u);
				memcpy(interface_request, "eth0", 5u);
			}
		} else if (request == ARM32_SIOCGIFINDEX) {
			if (memcmp(interface_request, "eth0", 5u) != 0)
				result = -L_ENOENT;
			else {
				const uint32_t interface_index =
					ARM32_SYNTHETIC_INTERFACE_INDEX;
				memcpy(
					interface_request + 16, &interface_index,
					sizeof(interface_index));
			}
		} else if (request == ARM32_SIOCGIFHWADDR) {
			if (memcmp(interface_request, "eth0", 5u) != 0)
				result = -L_ENOENT;
			else {
				const uint16_t hardware_family = ARM32_ARPHRD_ETHER;
				memcpy(
					interface_request + 16, &hardware_family,
					sizeof(hardware_family));
				memcpy(
					interface_request + 18, mac_address,
					sizeof(mac_address));
			}
		} else {
			result = -L_ENOTTY;
		}
		if (conagent_trace_enabled(impl))
			fprintf(
				stderr,
				"[arm32-net] interface ioctl fd=%d request=0x%x result=%d\n",
				fd, request, result);
		if (result != 0)
			return result;
		return guest_write(
			impl, argument, interface_request,
			sizeof(interface_request)) == 0 ? 0 : -L_EFAULT;
	}
	if (impl->fds[fd].type == FD_STDOUT ||
	    impl->fds[fd].type == FD_STDERR)
		(void)kiki_run_log_printf(
			"fd_evidence.log",
			"[fd-evidence] ioctl fd=%d request=0x%x -> ENOTTY\n",
			fd, request);
	return -L_ENOTTY;
}

static void put_u32(uint8_t *buffer, size_t offset, uint32_t value)
{
	memcpy(buffer + offset, &value, 4);
}

static void put_u64(uint8_t *buffer, size_t offset, uint64_t value)
{
	memcpy(buffer + offset, &value, 8);
}

typedef struct {
	uint64_t block_size;
	uint64_t fragment_size;
	uint64_t blocks;
	uint64_t blocks_free;
	uint64_t blocks_available;
	uint64_t files;
	uint64_t files_free;
	uint32_t name_max;
	uint32_t flags;
} arm32_filesystem_geometry_t;

static int host_filesystem_geometry(
	arm32_linux_impl_t *impl, const char *guest,
	enum host_fs_origin origin, arm32_filesystem_geometry_t *geometry)
{
	if (!impl || !guest || !geometry)
		return -1;
	char relative[ARM32_LINUX_PATH_MAX];
	const kiki_host_fs_root_t *root;
	int follow_links;
	if (resolved_root(
	        impl, guest, origin, &root, relative, sizeof(relative),
	        &follow_links) != 0)
		return -1;
	kiki_host_fs_space_t space;
	if (kiki_host_fs_space(root, relative, follow_links, &space) != 0)
		return -1;
	memset(geometry, 0, sizeof(*geometry));
	geometry->block_size = space.block_size;
	geometry->fragment_size = space.fragment_size;
	geometry->blocks = space.blocks;
	geometry->blocks_free = space.blocks_free;
	geometry->blocks_available = space.blocks_available;
	geometry->files = space.files;
	geometry->files_free = space.files_free;
	geometry->name_max = space.name_max
		? space.name_max : ARM32_STATFS_NAME_MAX;
	if (space.read_only) geometry->flags |= 1u;
	return geometry->block_size && geometry->fragment_size ? 0 : -1;
}

static int32_t write_statfs(
	arm32_linux_impl_t *impl, uint32_t address,
	const arm32_filesystem_geometry_t *geometry, uint32_t filesystem_type)
{
	if (!geometry)
		return -L_EINVAL;
	if (geometry->block_size > UINT32_MAX ||
	    geometry->fragment_size > UINT32_MAX ||
	    geometry->blocks > UINT32_MAX ||
	    geometry->blocks_free > UINT32_MAX ||
	    geometry->blocks_available > UINT32_MAX ||
	    geometry->files > UINT32_MAX ||
	    geometry->files_free > UINT32_MAX)
		return -L_EOVERFLOW;
	/* Linux arch/arm's EABI syscall 99 writes the 64-byte uapi struct statfs:
	 * seven 32-bit words, an 8-byte fsid, three more words, then four spares. */
	uint8_t status[ARM32_STATFS_SIZE];
	memset(status, 0, sizeof(status));
	put_u32(status, 0, filesystem_type);
	put_u32(status, 4, (uint32_t)geometry->block_size);
	put_u32(status, 8, (uint32_t)geometry->blocks);
	put_u32(status, 12, (uint32_t)geometry->blocks_free);
	put_u32(status, 16, (uint32_t)geometry->blocks_available);
	put_u32(status, 20, (uint32_t)geometry->files);
	put_u32(status, 24, (uint32_t)geometry->files_free);
	put_u32(status, 28, 0x4b494b49u); /* stable Kiki virtual-filesystem fsid */
	put_u32(status, 32, 0x53503246u);
	put_u32(status, 36, geometry->name_max);
	put_u32(status, 40, (uint32_t)geometry->fragment_size);
	put_u32(status, 44, geometry->flags);
	return guest_write(impl, address, status, sizeof(status)) == 0
		? 0 : -L_EFAULT;
}

static int32_t sys_statfs(
	arm32_linux_impl_t *impl, uint32_t path_address,
	uint32_t status_address)
{
	char raw[ARM32_LINUX_PATH_MAX], guest[ARM32_LINUX_PATH_MAX];
	char host[ARM32_LINUX_PATH_MAX];
	host_metadata_t metadata;
	enum host_fs_origin origin = HOST_FS_NONE;
	if (guest_cstr(impl, path_address, raw, sizeof(raw)) != 0)
		return -L_EFAULT;
	if (normalize_guest_path(impl, raw, guest, sizeof(guest)) != 0)
		return -L_ENAMETOOLONG;
	if (resolve_existing(
	        impl, guest, host, sizeof(host), &metadata, &origin) != 0) {
		if (fs_trace_enabled())
			fprintf(stderr,
			        "[arm32-fs] statfs raw=%s guest=%s -> -ENOENT cwd=%s\n",
			        raw, guest, impl->vfs.cwd);
		return -L_ENOENT;
	}
	arm32_filesystem_geometry_t geometry;
	if (host_filesystem_geometry(impl, guest, origin, &geometry) != 0)
		return -L_EIO;
	uint32_t filesystem_type = guest_vfs_path_has_prefix_component(
		guest, "/dev/shm")
		? ARM32_STATFS_TMPFS_MAGIC
		: ARM32_STATFS_EXT2_MAGIC;
	int32_t result = write_statfs(
		impl, status_address, &geometry, filesystem_type);
	if (fs_trace_enabled())
		fprintf(stderr,
		        "[arm32-fs] statfs raw=%s guest=%s host=%s "
		        "bsize=%llu blocks=%llu free=%llu avail=%llu -> %d\n",
		        raw, guest, host,
		        (unsigned long long)geometry.block_size,
		        (unsigned long long)geometry.blocks,
		        (unsigned long long)geometry.blocks_free,
		        (unsigned long long)geometry.blocks_available, result);
	return result;
}

static int write_stat64(
	arm32_linux_impl_t *impl, uint32_t address,
	const host_metadata_t *metadata)
{
	/* Linux arch/arm uapi stat64: 104 bytes, including the historical dev_t
	 * padding and both the broken 32-bit inode and final 64-bit inode. */
	uint8_t status[104];
	memset(status, 0, sizeof(status));
	put_u64(status, 0, 1);
	put_u32(status, 12, (uint32_t)metadata->identity);
	put_u32(status, 16, metadata->mode);
	put_u32(status, 20, (uint32_t)metadata->link_count);
	put_u64(status, 32, 1);
	put_u64(status, 48, metadata->size);
	put_u32(status, 56, metadata->block_size);
	put_u64(status, 64, metadata->blocks);
	put_u32(status, 72, (uint32_t)metadata->access_seconds);
	put_u32(status, 76, metadata->access_nanoseconds);
	put_u32(status, 80, (uint32_t)metadata->modification_seconds);
	put_u32(status, 84, metadata->modification_nanoseconds);
	put_u32(status, 88, (uint32_t)metadata->change_seconds);
	put_u32(status, 92, metadata->change_nanoseconds);
	put_u64(status, 96, metadata->identity);
	return guest_write(impl, address, status, sizeof(status));
}

static void normalize_stat64_metadata(
	host_metadata_t *metadata, uint64_t identity)
{
	metadata->identity = identity;
	metadata->link_count = 1u;
	metadata->block_size = 4096u;
	metadata->blocks = (metadata->size + 511u) / 512u;
	metadata->access_seconds = 0;
	metadata->access_nanoseconds = 0;
	metadata->modification_seconds = 0;
	metadata->modification_nanoseconds = 0;
	metadata->change_seconds = 0;
	metadata->change_nanoseconds = 0;
}

static int write_synthetic_stat64(
	arm32_linux_impl_t *impl, uint32_t address,
	uint64_t inode, uint32_t mode, uint64_t size)
{
	host_metadata_t metadata;
	memset(&metadata, 0, sizeof(metadata));
	metadata.identity = inode;
	metadata.mode = mode;
	metadata.size = size;
	metadata.is_directory = (mode & 0170000u) == 0040000u;
	normalize_stat64_metadata(&metadata, inode);
	return write_stat64(impl, address, &metadata);
}

static void copy_kiki_metadata(
	host_metadata_t *destination, const kiki_host_fs_metadata_t *source)
{
	destination->size = source->size;
	destination->identity = source->identity;
	destination->link_count = source->link_count;
	destination->blocks = source->blocks;
	destination->block_size = source->block_size;
	destination->mode = source->mode;
	destination->is_directory = source->is_directory;
	destination->access_seconds = source->access_seconds;
	destination->access_nanoseconds = source->access_nanoseconds;
	destination->modification_seconds = source->modification_seconds;
	destination->modification_nanoseconds = source->modification_nanoseconds;
	destination->change_seconds = source->change_seconds;
	destination->change_nanoseconds = source->change_nanoseconds;
	destination->birth_seconds = source->birth_seconds;
	destination->birth_nanoseconds = source->birth_nanoseconds;
	destination->has_timestamps = source->has_timestamps;
	destination->has_birth_time = source->has_birth_time;
}

static int32_t sys_stat64(arm32_linux_impl_t *impl, uint32_t path_address,
	                      uint32_t status_address)
{
	char raw[ARM32_LINUX_PATH_MAX], guest[ARM32_LINUX_PATH_MAX];
	char host[ARM32_LINUX_PATH_MAX];
	host_metadata_t metadata;
	if (guest_cstr(impl, path_address, raw, sizeof(raw)) != 0)
		return -L_EFAULT;
	if (normalize_guest_path(impl, raw, guest, sizeof(guest)) != 0)
		return -L_ENAMETOOLONG;
	if (is_gpio_sysfs_path(guest))
		return -L_ENOENT;
	int type = synthetic_path_type(impl, guest);
	if (type != FD_UNUSED) {
		int32_t result = write_synthetic_stat64(
			impl, status_address, inode_for_path(guest), 0020666u, 0) == 0
			? 0 : -L_EFAULT;
		if (fs_trace_enabled())
			fprintf(stderr, "[arm32-fs] stat64 raw=%s guest=%s synthetic=%d -> %d\n",
			        raw, guest, type, result);
		return result;
	}
	if (is_virtual_text_path(impl, guest)) {
		uint8_t *proc_buffer = NULL;
		size_t proc_length = 0;
		if (!build_virtual_text(impl, guest, &proc_buffer, &proc_length))
			return -L_ENOMEM;
		int32_t result = write_synthetic_stat64(
			impl, status_address, inode_for_path(guest), 0100644u,
			proc_length) == 0 ? 0 : -L_EFAULT;
		free(proc_buffer);
		return result;
	}
	if (is_virtual_directory_path(guest))
		return write_synthetic_stat64(
			impl, status_address, inode_for_path(guest), 0040555u, 0) == 0
			? 0 : -L_EFAULT;
	if (resolve_existing(
	        impl, guest, host, sizeof(host), &metadata, NULL) != 0) {
		if (fs_trace_enabled())
			fprintf(stderr, "[arm32-fs] stat64 raw=%s guest=%s -> -ENOENT cwd=%s\n",
			        raw, guest, impl->vfs.cwd);
		return -L_ENOENT;
	}
	normalize_stat64_metadata(&metadata, inode_for_path(guest));
	int32_t result = write_stat64(
		impl, status_address, &metadata) == 0 ? 0 : -L_EFAULT;
	if (fs_trace_enabled())
		fprintf(stderr, "[arm32-fs] stat64 raw=%s guest=%s host=%s mode=0%o size=%llu -> %d\n",
		        raw, guest, host, metadata.mode,
		        (unsigned long long)metadata.size, result);
	return result;
}

static int32_t sys_fstat64(arm32_linux_impl_t *impl, int fd, uint32_t status_address)
{
	if (!fd_ready(impl, fd))
		return -L_EBADF;
	host_metadata_t metadata;
	memset(&metadata, 0, sizeof(metadata));
	metadata.identity = impl->fds[fd].inode;
	metadata.link_count = 1u;
	metadata.block_size = 4096u;
	metadata.mode = 0020666u;
	if (impl->fds[fd].type == FD_HOST_FILE && impl->fds[fd].file_extent.bounded) {
		metadata = impl->fds[fd].file_metadata;
		metadata.mode = impl->fds[fd].mode
			? impl->fds[fd].mode : metadata.mode;
	} else if (impl->fds[fd].type == FD_HOST_FILE) {
		kiki_host_fs_metadata_t host_metadata;
		if (kiki_host_fs_stream_metadata(
		        impl->fds[fd].file, &host_metadata) != 0)
			return linux_host_error();
		copy_kiki_metadata(&metadata, &host_metadata);
		metadata.mode = impl->fds[fd].mode
			? impl->fds[fd].mode : metadata.mode;
	} else if (impl->fds[fd].type == FD_HOST_DIRECTORY) {
		int32_t result = guest_vfs_directory_metadata(
			impl->fds[fd].directory, &metadata);
		if (result != 0)
			return result;
		metadata.mode = impl->fds[fd].mode
			? impl->fds[fd].mode : metadata.mode;
	} else if (impl->fds[fd].type == FD_PROC_TEXT ||
	           impl->fds[fd].type == FD_GPIO_SYSFS) {
		metadata.mode = impl->fds[fd].type == FD_GPIO_SYSFS
			? 0100444u : 0100644u;
		metadata.size = impl->fds[fd].gl_response_length;
		metadata.blocks = (metadata.size + 511u) / 512u;
	} else if (impl->fds[fd].type == FD_LOCAL_STREAM ||
	           impl->fds[fd].type == FD_HTTP_STREAM ||
	           impl->fds[fd].type == FD_LOCAL_SOCKET ||
	           impl->fds[fd].type == FD_NETLINK_ROUTE ||
	           impl->fds[fd].type == FD_INET_DGRAM) {
		metadata.mode = 0140666u;
	}
	normalize_stat64_metadata(&metadata, impl->fds[fd].inode);
	int32_t result = write_stat64(
		impl, status_address, &metadata) == 0
		? 0 : -L_EFAULT;
	if (fs_trace_enabled())
		fprintf(stderr, "[arm32-fs] fstat64 fd=%d type=%d path=%s size=%llu status=0x%08x -> %d\n",
		        fd, impl->fds[fd].type, impl->fds[fd].guest_path,
		        (unsigned long long)metadata.size, status_address, result);
	return result;
}

static uint32_t guest_cpu_protection(uint32_t protection)
{
	uint32_t result = 0;
	if (protection & 1u) result |= KIKI_CPU_READ;
	if (protection & 2u) result |= KIKI_CPU_WRITE;
	if (protection & 4u) result |= KIKI_CPU_EXEC;
	return result;
}

static uint8_t *create_page_protections(uint32_t size, uint32_t protection)
{
	if (!size || (size & (ARM32_PAGE_SIZE - 1u)))
		return NULL;
	size_t page_count = size / ARM32_PAGE_SIZE;
	uint8_t *pages = (uint8_t *)malloc(page_count);
	if (pages) memset(pages, (int)protection, page_count);
	return pages;
}

static void update_page_protections(
	uint8_t *pages, uint32_t region_base, uint32_t region_size,
	uint32_t address, uint32_t size, uint32_t protection)
{
	if (!pages || !size) return;
	uint64_t start = address > region_base ? address : region_base;
	uint64_t requested_end = (uint64_t)address + size;
	uint64_t region_end = (uint64_t)region_base + region_size;
	uint64_t end = requested_end < region_end ? requested_end : region_end;
	if (start >= end) return;
	size_t first_page = (size_t)((start - region_base) / ARM32_PAGE_SIZE);
	size_t page_count = (size_t)((end - start) / ARM32_PAGE_SIZE);
	memset(pages + first_page, (int)protection, page_count);
}

static uint8_t *create_page_presence(uint32_t size)
{
	if (!size || (size & (ARM32_PAGE_SIZE - 1u)))
		return NULL;
	size_t page_count = size / ARM32_PAGE_SIZE;
	uint8_t *pages = (uint8_t *)malloc(page_count);
	if (pages) memset(pages, 1, page_count);
	return pages;
}

static int mapping_range_is_present(
	const arm32_mapping_t *mapping, uint32_t address, uint32_t size)
{
	if (!mapping || !mapping->active || !mapping->page_present || !size ||
	    address < mapping->base ||
	    (uint64_t)address + size > (uint64_t)mapping->base + mapping->size)
		return 0;
	uint32_t first = (address - mapping->base) / ARM32_PAGE_SIZE;
	uint32_t count = size / ARM32_PAGE_SIZE;
	for (uint32_t index = 0; index < count; index++)
		if (!mapping->page_present[first + index])
			return 0;
	return 1;
}

static uint32_t page_protection_at(
	const uint8_t *pages, uint32_t region_base, uint32_t region_size,
	uint32_t address)
{
	if (!pages || address < region_base ||
	    address >= (uint64_t)region_base + region_size)
		return 0;
	return pages[(address - region_base) / ARM32_PAGE_SIZE];
}

static int guest_cpu_region_count(kiki_cpu_t *cpu, uint32_t *count)
{
	/* Permission runs share physical regions and do not consume topology slots. */
	if (!cpu || !count || kiki_cpu_mapping_count(cpu, count) != KIKI_CPU_OK)
		return -1;
	return 0;
}

static int guest_cpu_has_region_headroom(kiki_cpu_t *cpu, uint32_t additional)
{
	uint32_t count = 0;
	return guest_cpu_region_count(cpu, &count) == 0 &&
	       count <= ARM32_LINUX_CPU_REGION_BUDGET &&
	       additional <= ARM32_LINUX_CPU_REGION_BUDGET - count;
}

static uint32_t page_protection_run_count(
	uint32_t size, const uint8_t *pages)
{
	if (!pages || !size)
		return 0;
	uint32_t page_count = size / ARM32_PAGE_SIZE;
	uint32_t runs = page_count ? 1u : 0u;
	for (uint32_t index = 1; index < page_count; index++)
		if (pages[index] != pages[index - 1u])
			runs++;
	return runs;
}

static int apply_page_protections(
	kiki_cpu_t *cpu, uint32_t base, uint32_t size, const uint8_t *pages)
{
	if (!pages || !size) return -1;
	/* Protecting a strict subrange can turn one mapping into three.
	 * Reserve two extra slots per run before changing any peer. */
	uint32_t runs = page_protection_run_count(size, pages);
	if (runs > UINT32_MAX / 2u ||
	    !guest_cpu_has_region_headroom(cpu, runs * 2u))
		return -1;
	uint32_t page_count = size / ARM32_PAGE_SIZE;
	for (uint32_t first = 0; first < page_count;) {
		uint32_t protection = pages[first];
		uint32_t end = first + 1u;
		while (end < page_count && pages[end] == protection) end++;
		if (kiki_cpu_protect(
		        cpu, base + first * ARM32_PAGE_SIZE, (end - first) * ARM32_PAGE_SIZE,
		        protection) != KIKI_CPU_OK)
			return -1;
		first = end;
	}
	return 0;
}

/* Preserve known RAM identity through permission splits and child mappings.
 * File/shared views with distinct host addresses retain conservative mapping. */
static kiki_cpu_status_t map_process_memory(kiki_cpu_t *cpu, uint64_t address,
	size_t size, uint32_t protection, void *host, int host_ram)
{
	if (host_ram)
		return kiki_cpu_map_host_ram(cpu, address, size, protection, host);
	return kiki_cpu_map(cpu, address, size, protection, host);
}

static int attach_memory_with_page_protections(
	kiki_cpu_t *cpu, const guest_mem_t *memory, const uint8_t *pages)
{
	if (!cpu || !memory || !memory->host || !pages || !memory->size ||
	    memory->size > UINT32_MAX)
		return -1;
	/* A child engine starts with an empty address space. Map each existing
	 * permission run directly instead of mapping RWX and repeatedly rebuilding
	 * the CPU's mapping topology with kiki_cpu_protect(). */
	uint32_t size = (uint32_t)memory->size;
	uint32_t page_count = size / ARM32_PAGE_SIZE;
	for (uint32_t first = 0; first < page_count;) {
		uint32_t protection = pages[first];
		uint32_t end = first + 1u;
		while (end < page_count && pages[end] == protection) end++;
		size_t offset = (size_t)first * ARM32_PAGE_SIZE;
		if (map_process_memory(
		        cpu, memory->base + offset, (size_t)(end - first) * ARM32_PAGE_SIZE, protection,
		        (uint8_t *)memory->host + offset, memory->host_ram) != KIKI_CPU_OK)
			return -1;
		first = end;
	}
	return 0;
}

static int snapshot_page_protections(
	kiki_cpu_t *cpu, uint32_t base, uint32_t size, uint8_t *pages)
{
	kiki_cpu_region_t *regions = NULL;
	uint32_t count = 0;
	if (!pages || kiki_cpu_regions(cpu, &regions, &count) != KIKI_CPU_OK)
		return -1;
	uint64_t requested_end = (uint64_t)base + size;
	for (uint32_t index = 0; index < count; index++) {
		uint64_t start = regions[index].begin > base ? regions[index].begin : base;
		uint64_t region_end = regions[index].end + 1u;
		uint64_t end = region_end < requested_end ? region_end : requested_end;
		if (start >= end) continue;
		update_page_protections(
			pages, base, size, (uint32_t)start, (uint32_t)(end - start),
			regions[index].permissions);
	}
	(void)kiki_cpu_regions_free(regions);
	return 0;
}

static void track_page_protections(
	arm32_linux_impl_t *impl, uint32_t address, uint32_t size,
	uint32_t protection)
{
	for (size_t index = 0; index < impl->fixed_region_count; index++) {
		arm32_fixed_region_t *fixed = &impl->fixed_regions[index];
		update_page_protections(
			fixed->page_protections, fixed->region.memory->base,
			(uint32_t)fixed->region.memory->size, address, size, protection);
	}
	if (impl->heap_committed_size)
		update_page_protections(
			impl->heap_page_protections, impl->heap.base,
			(uint32_t)impl->heap_committed_size,
			address, size, protection);
	for (int index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
		arm32_mapping_t *mapping = &impl->mappings[index];
		if (!mapping->active) continue;
		update_page_protections(
			mapping->page_protections, mapping->base, mapping->size,
			address, size, protection);
	}
}

static arm32_mapping_t *mapping_containing(arm32_linux_impl_t *impl,
	                                       uint32_t base, uint32_t size)
{
	for (int index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
		arm32_mapping_t *mapping = &impl->mappings[index];
		if (mapping->active && base >= mapping->base &&
		    (uint64_t)base + size <= (uint64_t)mapping->base + mapping->size)
			return mapping;
	}
	return NULL;
}

static int mapping_overlaps(arm32_linux_impl_t *impl, uint32_t base, uint32_t size)
{
	uint64_t end = (uint64_t)base + size;
	for (int index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
		arm32_mapping_t *mapping = &impl->mappings[index];
		if (mapping->active && base < (uint64_t)mapping->base + mapping->size &&
		    mapping->base < end)
			return 1;
	}
	return 0;
}

static int find_unmapped_range(
	arm32_linux_impl_t *impl, uint32_t start, uint32_t limit,
	uint32_t size, uint32_t *destination)
{
	if (!destination || start < impl->mmap_base || start >= limit ||
	    limit > impl->mmap_limit)
		return -1;
	uint64_t candidate = start;
	while (candidate + size <= limit) {
		uint64_t next = candidate;
		for (int index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
			const arm32_mapping_t *mapping = &impl->mappings[index];
			if (!mapping->active ||
			    candidate >= (uint64_t)mapping->base + mapping->size ||
			    mapping->base >= candidate + size)
				continue;
			uint64_t mapping_end = (uint64_t)mapping->base + mapping->size;
			if (mapping_end > next) next = mapping_end;
		}
		if (next == candidate) {
			*destination = (uint32_t)candidate;
			return 0;
		}
		candidate = (next + ARM32_PAGE_SIZE - 1u) &
		            ~((uint64_t)ARM32_PAGE_SIZE - 1u);
	}
	return -1;
}

static int find_unmapped_range_top_down(
	arm32_linux_impl_t *impl, uint32_t start, uint32_t limit,
	uint32_t size, uint32_t *destination)
{
	if (!destination || start < impl->mmap_base || start >= limit ||
	    limit > impl->mmap_limit || size > limit - start)
		return -1;
	uint64_t candidate = (uint64_t)limit - size;
	while (candidate >= start) {
		uint64_t next = candidate;
		int overlap = 0;
		for (int index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
			const arm32_mapping_t *mapping = &impl->mappings[index];
			if (!mapping->active ||
			    candidate >= (uint64_t)mapping->base + mapping->size ||
			    mapping->base >= candidate + size)
				continue;
			if (mapping->base < size)
				return -1;
			uint64_t below = (uint64_t)mapping->base - size;
			if (!overlap || below < next) next = below;
			overlap = 1;
		}
		if (!overlap) {
			*destination = (uint32_t)candidate;
			return 0;
		}
		candidate = next & ~((uint64_t)ARM32_PAGE_SIZE - 1u);
	}
	return -1;
}

static int mapping_overlaps_except(
	arm32_linux_impl_t *impl, uint32_t base, uint32_t size,
	const arm32_mapping_t *excluded)
{
	uint64_t end = (uint64_t)base + size;
	for (int index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
		arm32_mapping_t *mapping = &impl->mappings[index];
		if (!mapping->active || mapping == excluded) continue;
		if (base < (uint64_t)mapping->base + mapping->size &&
		    mapping->base < end)
			return 1;
	}
	return 0;
}

static arm32_mapping_t *free_mapping(arm32_linux_impl_t *impl)
{
	for (int index = 0; index < ARM32_LINUX_MAP_MAX; index++)
		if (!impl->mappings[index].active)
			return &impl->mappings[index];
	return NULL;
}

static arm32_mapping_backing_t *create_mapping_backing(void)
{
	arm32_mapping_backing_t *backing =
		(arm32_mapping_backing_t *)calloc(1, sizeof(*backing));
	if (backing)
		backing->references = 1u;
	return backing;
}

static int mapping_is_file_backed(const arm32_mapping_t *mapping)
{
	return mapping && mapping->backing && mapping->backing->file_backed;
}

static int set_mapping_view(
	arm32_mapping_t *mapping, arm32_mapping_backing_t *backing,
	uint32_t base, uint32_t size)
{
	if (!mapping || !backing || !backing->origin.host || !size ||
	    base < backing->origin.base ||
	    (uint64_t)base + size >
	        (uint64_t)backing->origin.base + backing->origin.size)
		return -1;
	mapping->base = base;
	mapping->size = size;
	mapping->memory.base = base;
	mapping->memory.size = size;
	mapping->memory.host =
		(uint8_t *)backing->origin.host + (base - backing->origin.base);
	/* A view never owns or retains the origin. Keeping these flags clear makes
	 * an accidental guest_mem_destroy(view) harmless on every host. */
	mapping->memory.identity = 0;
	mapping->memory.mmapped = 0;
	mapping->memory.host_ram = backing->origin.host_ram;
	mapping->backing = backing;
	return 0;
}

static void retain_mapping_backing(arm32_mapping_backing_t *backing)
{
	if (backing && backing->references < UINT32_MAX)
		backing->references++;
}

static void release_mapping_backing(arm32_mapping_t *mapping)
{
	if (!mapping || !mapping->backing)
		return;
	arm32_mapping_backing_t *backing = mapping->backing;
	mapping->backing = NULL;
	memset(&mapping->memory, 0, sizeof(mapping->memory));
	if (!backing->references || --backing->references)
		return;
	if (!backing->file_backed) {
		guest_mem_destroy(&backing->origin);
		free(backing);
		return;
	}
#if defined(_WIN32)
	(void)UnmapViewOfFile(
		backing->file_view_base ? backing->file_view_base
		                        : backing->origin.host);
	if (backing->file_mapping_object)
		(void)CloseHandle((HANDLE)backing->file_mapping_object);
#else
	(void)munmap(
		backing->file_view_base ? backing->file_view_base
		                        : backing->origin.host,
		backing->file_view_size ? backing->file_view_size
		                        : backing->origin.size);
#endif
	free(backing);
}

static int is_shared_file_mapping_request(
	const arm32_linux_impl_t *impl, int fd, uint32_t flags)
{
	return impl && (flags & 0x01u) && fd >= 0 &&
	       fd < ARM32_LINUX_FD_MAX && impl->fds[fd].type == FD_HOST_FILE;
}

static int reserve_shared_file_mapping(
	arm32_linux_impl_t *impl, arm32_mapping_t *mapping, int fd,
	uint64_t offset, uint32_t length, uint32_t size, uint32_t flags,
	uint32_t protection)
{
	if (!mapping || !mapping->backing)
		return -1;
	if (!is_shared_file_mapping_request(impl, fd, flags))
		return 1;
	uint32_t access = impl->fds[fd].flags & 3u;
	if (access == 1u)
		return -2;
	char mutable_host[ARM32_LINUX_PATH_MAX];
	int writable_view = access == 2u &&
		mutable_state_path(
			impl, impl->fds[fd].guest_path,
			mutable_host, sizeof(mutable_host)) == 0;
	if ((protection & 2u) && !writable_view)
		return -2;
	const arm32_fd_t *entry = &impl->fds[fd];
	FILE *file = entry->file;
	int64_t file_size = fd_stream_size(entry);
	if (file_size < 0 || offset > (uint64_t)file_size ||
	    length > (uint64_t)file_size - offset)
		return -1;
	if (size > (uint64_t)file_size - offset)
		return writable_view ? -1 : 1;
	uint64_t host_offset = 0;
	if (fd_stream_host_offset(entry, offset, &host_offset) != 0)
		return -1;

#if defined(_WIN32)
	SYSTEM_INFO info;
	GetSystemInfo(&info);
	if (!info.dwAllocationGranularity)
		return -1;
	uint64_t map_offset = host_offset - host_offset % info.dwAllocationGranularity;
	uint64_t delta = host_offset - map_offset;
	if (size > UINT64_MAX - delta || size + delta > SIZE_MAX)
		return -1;
	uint64_t view_size = size + delta;
	intptr_t descriptor = _get_osfhandle(_fileno(file));
	if (descriptor == -1)
		return -1;
	HANDLE object = CreateFileMappingW(
		(HANDLE)descriptor, NULL,
		writable_view ? PAGE_READWRITE : PAGE_READONLY, 0, 0, NULL);
	if (!object)
		return -1;
	void *view = MapViewOfFile(
		object, FILE_MAP_READ | (writable_view ? FILE_MAP_WRITE : 0),
		(DWORD)(map_offset >> 32), (DWORD)map_offset,
		(SIZE_T)view_size);
	if (!view) {
		CloseHandle(object);
		return -1;
	}
	mapping->backing->file_mapping_object = object;
	mapping->backing->file_view_base = view;
	mapping->backing->file_view_size = (size_t)view_size;
	void *guest_view = (uint8_t *)view + delta;
#else
	long page_size = sysconf(_SC_PAGESIZE);
	if (page_size <= 0)
		return -1;
	uint64_t map_offset = host_offset - host_offset % (uint64_t)page_size;
	uint64_t delta = host_offset - map_offset;
	if (size > SIZE_MAX - delta)
		return -1;
	void *view = mmap(
		NULL, size + delta, PROT_READ | (writable_view ? PROT_WRITE : 0),
		MAP_SHARED, fileno(file), (off_t)map_offset);
	if (view == MAP_FAILED)
		return -1;
	mapping->backing->file_view_base = view;
	mapping->backing->file_view_size = size + delta;
	void *guest_view = (uint8_t *)view + delta;
#endif
	mapping->backing->file_backed = 1;
	mapping->backing->file_writable = writable_view;
	mapping->backing->origin.base = mapping->base;
	mapping->backing->origin.size = size;
	mapping->backing->origin.host = guest_view;
	mapping->backing->origin.identity = 0;
	mapping->backing->origin.mmapped = 0;
	mapping->backing->origin.host_ram = 0;
	return set_mapping_view(
		mapping, mapping->backing, mapping->base, size);
}

/* Large immutable game assets must not be copied into a 1.65 GB committed
 * buffer. Map the canonical host file read-only instead, keeping untouched
 * pages lazy and preventing any mutation of the extracted source file.
 * A ROM-set archive member is mapped where it lies: the view starts at the
 * host's mapping boundary below the member offset and the guest sees it from
 * the member's byte, so its host address is generally not page-aligned (both
 * CPU backends accept that). Only the final host pages are privately dirtied
 * when a member ends before the guest's page-rounded mapping does. The rest
 * remains lazy, and neither adjacent ZIP members nor host data are modified.
 * Returns 1 when the ordinary anonymous backing path
 * should be used, 0 on success, and -1 for an eligible mapping that failed. */
static int reserve_large_file_mapping(
	arm32_linux_impl_t *impl, arm32_mapping_t *mapping, int fd,
	uint64_t offset, uint32_t length, uint32_t size, uint32_t protection)
{
	if (!mapping || !mapping->backing)
		return -1;
	if (fd < 0 || length < ARM32_LARGE_FILE_MAP_THRESHOLD)
		return 1;
	if (fd >= ARM32_LINUX_FD_MAX || impl->fds[fd].type != FD_HOST_FILE)
		return 1;
	const arm32_fd_t *entry = &impl->fds[fd];
	FILE *file = entry->file;
	int64_t file_size = fd_stream_size(entry);
	if (file_size < 0 || offset > (uint64_t)file_size ||
	    length > (uint64_t)file_size - offset)
		return 1;
	/* The direct host view is deliberately read-only. Granting
	 * guest write access would turn an ordinary store into a host protection
	 * fault. A future writable large-file path must use private copy-on-write
	 * views on both platforms. */
	if (protection & 2u)
		return -2;
	uint64_t host_offset = 0;
	if (fd_stream_host_offset(entry, offset, &host_offset) != 0)
		return -1;

	kiki_readonly_file_view_t view;
	int status = kiki_readonly_file_view(file, host_offset, (uint64_t)file_size - offset,
	                                     size, entry->file_extent.bounded, &view);
	if (status != 0)
		return status;
	mapping->backing->file_mapping_object = view.object;
	mapping->backing->file_view_base = view.base;
	mapping->backing->file_view_size = view.bytes;
	mapping->backing->file_backed = 1;
	mapping->backing->origin.base = mapping->base;
	mapping->backing->origin.size = size;
	mapping->backing->origin.host = view.data;
	mapping->backing->origin.identity = 0;
	mapping->backing->origin.mmapped = 0;
	mapping->backing->origin.host_ram = 0;
	return set_mapping_view(
		mapping, mapping->backing, mapping->base, size);
}

static int attach_mapping_to_process(
	arm32_linux_impl_t *impl, arm32_mapping_t *mapping, uint32_t protection)
{
	kiki_cpu_t *attached[ARM32_LINUX_THREAD_MAX];
	size_t count = 0;
	for (arm32_linux_thread_t *thread = impl->threads; thread; thread = thread->next) {
		if (!guest_cpu_has_region_headroom(thread->cpu, 1u)) {
			while (count)
				(void)kiki_cpu_unmap(attached[--count], mapping->base, mapping->size);
			return -1;
		}
		if (map_process_memory(
		        thread->cpu, mapping->memory.base, mapping->memory.size, protection,
		        mapping->memory.host, mapping->memory.host_ram) != KIKI_CPU_OK) {
			while (count)
				(void)kiki_cpu_unmap(attached[--count], mapping->base, mapping->size);
			return -1;
		}
		attached[count++] = thread->cpu;
		if (impl->shared_address_space)
			break;
	}
	return 0;
}

static int apply_mapping_protections_to_process(
	arm32_linux_impl_t *impl, const arm32_mapping_t *mapping)
{
	for (arm32_linux_thread_t *thread = impl->threads; thread; thread = thread->next) {
		if (apply_page_protections(
		        thread->cpu, mapping->base, mapping->size,
		        mapping->page_protections) != 0)
			return -1;
		if (impl->shared_address_space)
			break;
	}
	return 0;
}

static int process_has_region_headroom(
	arm32_linux_impl_t *impl, uint32_t additional)
{
	for (arm32_linux_thread_t *thread = impl->threads; thread;
	     thread = thread->next) {
		if (!guest_cpu_has_region_headroom(thread->cpu, additional))
			return 0;
		if (impl->shared_address_space)
			break;
	}
	return 1;
}

static int mapping_can_be_compacted(
	kiki_cpu_t *cpu, const arm32_mapping_t *mapping, uint32_t protection_runs)
{
	kiki_cpu_region_t *regions = NULL;
	uint32_t count = 0;
	if (!cpu || !mapping ||
	    kiki_cpu_regions(cpu, &regions, &count) != KIKI_CPU_OK)
		return 0;
	uint64_t mapping_end = (uint64_t)mapping->base + mapping->size;
	uint64_t covered = 0;
	uint32_t fragments = 0;
	for (uint32_t index = 0; index < count; index++) {
		uint64_t region_begin = regions[index].begin;
		uint64_t region_end = regions[index].end + 1u;
		if (region_begin >= mapping_end || region_end <= mapping->base)
			continue;
		/* A region crossing this mapping's boundary belongs to another
		 * backing and must never be removed by a topology rebuild. */
		if (region_begin < mapping->base || region_end > mapping_end) {
			(void)kiki_cpu_regions_free(regions);
			return 0;
		}
		covered += region_end - region_begin;
		fragments++;
	}
	(void)kiki_cpu_regions_free(regions);
	if (!fragments || covered != mapping->size || count < fragments)
		return 0;
	uint32_t rebuilt_count = count - fragments + 1u;
	if (protection_runs > UINT32_MAX / 2u ||
	    rebuilt_count > ARM32_LINUX_CPU_REGION_BUDGET)
		return 0;
	return protection_runs * 2u <=
	       ARM32_LINUX_CPU_REGION_BUDGET - rebuilt_count;
}

static int restore_compacted_mapping(
	kiki_cpu_t *cpu, const arm32_mapping_t *mapping)
{
	(void)kiki_cpu_unmap(cpu, mapping->base, mapping->size);
	return guest_mem_attach_cpu(&mapping->memory, cpu) == KIKI_CPU_OK &&
	       apply_page_protections(
		       cpu, mapping->base, mapping->size,
		       mapping->page_protections) == 0
		? 0 : -1;
}

typedef enum {
	ARM32_MAPPING_COMPACTED = 0,
	ARM32_MAPPING_COMPACTION_UNAVAILABLE = -1,
	ARM32_MAPPING_COMPACTION_FATAL = -2,
} arm32_mapping_compaction_result_t;

static arm32_mapping_compaction_result_t compact_mapping_in_process(
	arm32_linux_impl_t *impl, arm32_mapping_t *mapping)
{
	if (!mapping || !mapping->active ||
	    mapping->present_page_count != mapping->size / ARM32_PAGE_SIZE)
		return ARM32_MAPPING_COMPACTION_UNAVAILABLE;
	uint32_t protection_runs = page_protection_run_count(
		mapping->size, mapping->page_protections);
	for (arm32_linux_thread_t *thread = impl->threads; thread;
	     thread = thread->next) {
		if (!mapping_can_be_compacted(
		        thread->cpu, mapping, protection_runs))
			return ARM32_MAPPING_COMPACTION_UNAVAILABLE;
		if (impl->shared_address_space)
			break;
	}
	for (arm32_linux_thread_t *thread = impl->threads; thread;
	     thread = thread->next) {
		if (kiki_cpu_unmap(thread->cpu, mapping->base, mapping->size) != KIKI_CPU_OK ||
		    guest_mem_attach_cpu(&mapping->memory, thread->cpu) != KIKI_CPU_OK ||
		    apply_page_protections(
		        thread->cpu, mapping->base, mapping->size,
		        mapping->page_protections) != 0) {
			/* Engines rebuilt before this one are semantically unchanged.
			 * Restore the current engine before returning a recoverable
			 * ENOMEM; failure to restore is process-fatal because its memory
			 * can no longer agree with the other guest threads. */
			if (restore_compacted_mapping(thread->cpu, mapping) != 0) {
				host_mutex_lock(&impl->state_lock);
				if (impl->fault_error == KIKI_CPU_OK) {
					impl->fault_tid = impl->dispatch_thread
						? impl->dispatch_thread->tid : 0;
					impl->fault_pc = impl->dispatch_thread
						? impl->dispatch_thread->current_pc : 0;
					impl->fault_error = KIKI_CPU_BACKEND_ERROR;
				}
				request_process_stop_locked(impl);
				host_mutex_unlock(&impl->state_lock);
				wake_device_waiters_for_stop(impl, 1);
				return ARM32_MAPPING_COMPACTION_FATAL;
			}
			return ARM32_MAPPING_COMPACTION_UNAVAILABLE;
		}
		if (impl->shared_address_space)
			break;
	}
	mapping->protection_edits_since_compaction = 0;
	return ARM32_MAPPING_COMPACTED;
}

static void detach_mapping_from_process(
	arm32_linux_impl_t *impl, const arm32_mapping_t *mapping)
{
	for (arm32_linux_thread_t *thread = impl->threads; thread; thread = thread->next) {
		(void)kiki_cpu_unmap(thread->cpu, mapping->base, mapping->size);
		if (impl->shared_address_space)
			break;
	}
}

static int unmap_mapping_from_process(
	arm32_linux_impl_t *impl, const arm32_mapping_t *mapping)
{
	kiki_cpu_t *unmapped[ARM32_LINUX_THREAD_MAX];
	size_t count = 0;
	for (arm32_linux_thread_t *thread = impl->threads; thread; thread = thread->next) {
		if (kiki_cpu_unmap(thread->cpu, mapping->base, mapping->size) != KIKI_CPU_OK) {
			while (count) {
				kiki_cpu_t *cpu = unmapped[--count];
				if (guest_mem_attach_cpu(&mapping->memory, cpu) == KIKI_CPU_OK)
					(void)apply_page_protections(
						cpu, mapping->base, mapping->size,
						mapping->page_protections);
			}
			return -1;
		}
		unmapped[count++] = thread->cpu;
		if (impl->shared_address_space)
			break;
	}
	return 0;
}

static int protect_process_raw(
	arm32_linux_impl_t *impl, uint32_t address, uint32_t size,
	uint32_t protection)
{
	for (arm32_linux_thread_t *thread = impl->threads; thread; thread = thread->next) {
		if (!guest_cpu_has_region_headroom(thread->cpu, 2u))
			return -1;
		if (impl->shared_address_space)
			break;
	}
	for (arm32_linux_thread_t *thread = impl->threads; thread; thread = thread->next) {
		if (kiki_cpu_protect(thread->cpu, address, size, protection) != KIKI_CPU_OK)
			return -1;
		if (impl->shared_address_space)
			break;
	}
	return 0;
}

static uint32_t tracked_page_protection(
	arm32_linux_impl_t *impl, uint32_t address)
{
	for (size_t index = 0; index < impl->fixed_region_count; index++) {
		arm32_fixed_region_t *fixed = &impl->fixed_regions[index];
		uint32_t protection = page_protection_at(
			fixed->page_protections, fixed->region.memory->base,
			(uint32_t)fixed->region.memory->size, address);
		if (protection) return protection;
	}
	if (impl->heap_committed_size) {
		uint32_t protection = page_protection_at(
			impl->heap_page_protections, impl->heap.base,
			(uint32_t)impl->heap_committed_size, address);
		if (protection) return protection;
	}
	for (int index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
		arm32_mapping_t *mapping = &impl->mappings[index];
		if (!mapping->active) continue;
		uint32_t protection = page_protection_at(
			mapping->page_protections, mapping->base, mapping->size, address);
		if (protection || mapping_containing(impl, address, ARM32_PAGE_SIZE) == mapping)
			return protection;
	}
	return 0;
}

static void restore_process_protections(
	arm32_linux_impl_t *impl, uint32_t address, uint32_t size)
{
	for (arm32_linux_thread_t *thread = impl->threads; thread; thread = thread->next) {
		uint64_t end = (uint64_t)address + size;
		for (uint64_t page = address; page < end; page += ARM32_PAGE_SIZE)
			(void)kiki_cpu_protect(thread->cpu, page, ARM32_PAGE_SIZE, tracked_page_protection(impl, (uint32_t)page));
		if (impl->shared_address_space)
			break;
	}
}

static int protect_process(
	arm32_linux_impl_t *impl, uint32_t address, uint32_t size,
	uint32_t protection)
{
	if (protect_process_raw(impl, address, size, protection) == 0)
		return 0;
	restore_process_protections(impl, address, size);
	return -1;
}

static int range_overlaps_readonly_file_mapping(
	arm32_linux_impl_t *impl, uint32_t address, uint32_t size)
{
	uint64_t end = (uint64_t)address + size;
	for (int index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
		arm32_mapping_t *mapping = &impl->mappings[index];
		if (!mapping->active || !mapping_is_file_backed(mapping) ||
		    mapping->backing->file_writable ||
		    address >= (uint64_t)mapping->base + mapping->size ||
		    mapping->base >= end)
			continue;
		uint64_t start = address > mapping->base ? address : mapping->base;
		uint64_t overlap_end = end < (uint64_t)mapping->base + mapping->size
			? end : (uint64_t)mapping->base + mapping->size;
		uint32_t first = (uint32_t)(start - mapping->base) / ARM32_PAGE_SIZE;
		uint32_t count = (uint32_t)(overlap_end - start) / ARM32_PAGE_SIZE;
		for (uint32_t page = 0; page < count; page++)
			if (mapping->page_present[first + page])
				return 1;
	}
	return 0;
}

typedef struct {
	arm32_linux_impl_t *impl;
	int fd, result;
	uint64_t offset;
} arm32_fill_backing_t;

static void fill_backing_mutation(void *destination, size_t length, void *user)
{
	arm32_fill_backing_t *operation = user;
	arm32_linux_impl_t *impl = operation->impl;
	int fd = operation->fd;
	uint64_t offset = operation->offset;
	uint64_t bp_zero_start = impl->boot_profile ? monotonic_nanoseconds() : 0u;
	if (fd < 0) {
		memset(destination, 0, length);
		if (bp_zero_start) {
			uint64_t bp_zero_end = monotonic_nanoseconds();
			impl->boot_profile->fill_mapping_count++;
			impl->boot_profile->fill_mapping_bytes += length;
			impl->boot_profile->fill_mapping_zero_ns += bp_zero_end - bp_zero_start;
		}
		return;
	}
	if (fd >= ARM32_LINUX_FD_MAX || impl->fds[fd].type != FD_HOST_FILE) {
		operation->result = -L_EBADF;
		return;
	}
	const arm32_fd_t *entry = &impl->fds[fd];
	int64_t original = fd_stream_tell(entry);
	if (offset > INT64_MAX ||
	    fd_stream_seek(entry, (int64_t)offset, SEEK_SET) != 0) {
		operation->result = -L_EINVAL;
		return;
	}
	/* Read the file extent directly into fresh zero-filled backing and zero
	 * any unread tail through the full mapping length (short reads or EOF). */
	int failed = 0;
	size_t count = fd_stream_read(entry, destination, length, &failed);
	uint64_t bp_read_end = bp_zero_start ? monotonic_nanoseconds() : 0u;
	if (failed) {
		if (bp_zero_start) {
			impl->boot_profile->fill_mapping_count++;
			impl->boot_profile->fill_mapping_bytes += length;
			impl->boot_profile->fill_mapping_read_ns += bp_read_end - bp_zero_start;
		}
		clearerr(entry->file);
		if (original >= 0) (void)fd_stream_seek(entry, original, SEEK_SET);
		operation->result = -L_EIO;
		return;
	}
	if (count < length)
		memset((uint8_t *)destination + count, 0, length - count);
	if (bp_zero_start) {
		uint64_t bp_tail_end = monotonic_nanoseconds();
		impl->boot_profile->fill_mapping_count++;
		impl->boot_profile->fill_mapping_bytes += length;
		impl->boot_profile->fill_mapping_read_ns += bp_read_end - bp_zero_start;
		impl->boot_profile->fill_mapping_zero_ns += bp_tail_end - bp_read_end;
	}
	if (original >= 0) (void)fd_stream_seek(entry, original, SEEK_SET);
}

static int fill_mapping(arm32_linux_impl_t *impl, arm32_mapping_t *mapping,
	                    uint32_t base, uint32_t length, int fd, uint64_t offset)
{
	void *destination = guest_to_host(&mapping->memory, base);
	if (!destination || (uint64_t)base + length > mapping->memory.base + mapping->memory.size)
		return -L_EFAULT;
	arm32_fill_backing_t operation = {impl, fd, 0, offset};
	if (mutate_process_backing(impl, destination, length,
	        fill_backing_mutation, &operation) != KIKI_CPU_OK)
		return -L_EFAULT;
	return operation.result;
}

static uint32_t active_mapping_count(const arm32_linux_impl_t *impl)
{
	uint32_t count = 0;
	for (int index = 0; index < ARM32_LINUX_MAP_MAX; index++)
		if (impl->mappings[index].active)
			count++;
	return count;
}

static void record_mmap_failure(
	arm32_linux_impl_t *impl, const uint32_t arguments[7],
	arm32_linux_mmap_failure_reason_t reason)
{
	uint32_t active_maps = active_mapping_count(impl);
	host_mutex_lock(&impl->state_lock);
	impl->mmap_failure_count++;
	impl->last_failed_mmap_requested = arguments[0];
	impl->last_failed_mmap_length = arguments[1];
	impl->last_failed_mmap_protection = arguments[2];
	impl->last_failed_mmap_flags = arguments[3];
	impl->last_failed_mmap_active_maps = active_maps;
	impl->last_failed_mmap_cursor = impl->mmap_cursor;
	impl->last_failed_mmap_reason = (uint32_t)reason;
	host_mutex_unlock(&impl->state_lock);
}

/* The ENOMEM shape every address-space and bookkeeping failure returns. A
 * refusal that owes the guest a different errno records the failure directly
 * so it still reaches the diagnostics. */
static int32_t fail_mmap2(
	arm32_linux_impl_t *impl, const uint32_t arguments[7],
	arm32_linux_mmap_failure_reason_t reason)
{
	record_mmap_failure(impl, arguments, reason);
	return -L_ENOMEM;
}

static int32_t sys_munmap(
	arm32_linux_impl_t *impl, uint32_t address, uint32_t length);

static int32_t sys_mmap2(arm32_linux_impl_t *impl, const uint32_t arguments[7])
{
	uint32_t requested = arguments[0];
	uint32_t length = arguments[1];
	uint32_t protection = arguments[2];
	uint32_t flags = arguments[3];
	int fd = (int32_t)arguments[4];
	uint64_t offset = (uint64_t)arguments[5] * ARM32_PAGE_SIZE;
	uint32_t size;
	if (align_size(length, &size) != 0)
		return -L_EINVAL;
	int fixed = (flags & 0x10u) != 0;
	int anonymous = (flags & 0x20u) != 0;
	if (fixed && (requested & (ARM32_PAGE_SIZE - 1u)))
		return -L_EINVAL;
	if (!anonymous && (!fd_ready(impl, fd) || impl->fds[fd].type != FD_HOST_FILE))
		return -L_EBADF;
	if (anonymous) fd = -1;

	int stack_mapping = !fixed && !requested && anonymous && (flags & 0x20000u);
	uint32_t base = fixed ? requested :
		(requested ? align_down(requested) : impl->mmap_cursor);
	if (!fixed) {
		/* glibc marks pthread reservations with MAP_STACK. Keep those large,
		 * anonymous mappings at the top of the guest arena so bottom-up asset
		 * and allocator mappings cannot fragment every stack-sized gap before
		 * late-created media threads start. An explicit address remains a hint. */
		if (stack_mapping) {
			if (find_unmapped_range_top_down(
			        impl, impl->mmap_base, impl->mmap_limit, size, &base) != 0)
				return fail_mmap2(
					impl, arguments,
					ARM32_LINUX_MMAP_FAILURE_ADDRESS_SPACE);
		} else {
			if (base < impl->mmap_base || base >= impl->mmap_limit)
				base = impl->mmap_base;
			uint32_t search_start = base;
			if (find_unmapped_range(
			        impl, search_start, impl->mmap_limit, size, &base) != 0 &&
			    (search_start == impl->mmap_base ||
			     find_unmapped_range(
			         impl, impl->mmap_base, search_start, size, &base) != 0))
				return fail_mmap2(
					impl, arguments,
					ARM32_LINUX_MMAP_FAILURE_ADDRESS_SPACE);
		}
	}
	if ((uint64_t)base + size > UINT32_MAX)
		return fail_mmap2(
			impl, arguments, ARM32_LINUX_MMAP_FAILURE_ADDRESS_SPACE);

	if (fixed) {
		/* Linux MAP_FIXED replaces every overlapping VMA. Going through the
		 * same split transaction also handles ranges spanning a reclaimed
		 * hole and either residual side. */
		int32_t unmap_result = sys_munmap(impl, base, size);
		if (unmap_result < 0)
			return unmap_result;
	}

	arm32_mapping_t *mapping = free_mapping(impl);
	if (!mapping)
		return fail_mmap2(
			impl, arguments, ARM32_LINUX_MMAP_FAILURE_MAP_CAPACITY);
	for (;;) {
		memset(mapping, 0, sizeof(*mapping));
		mapping->base = base;
		mapping->size = size;
		mapping->backing = create_mapping_backing();
		if (!mapping->backing)
			return fail_mmap2(
				impl, arguments,
				ARM32_LINUX_MMAP_FAILURE_HOST_RESERVE);
		if (!anonymous) {
			mapping->backing->requested_file = 1;
			mapping->backing->requested_shared = (flags & 0x01u) != 0;
			mapping->backing->source_file_offset = offset;
		}
		int file_result = reserve_shared_file_mapping(
			impl, mapping, fd, offset, length, size, flags, protection);
		if (file_result > 0)
			file_result = reserve_large_file_mapping(
				impl, mapping, fd, offset, length, size, protection);
		if (file_result == -2) {
			record_mmap_failure(
				impl, arguments,
				ARM32_LINUX_MMAP_FAILURE_WRITABLE_FILE_VIEW);
			release_mapping_backing(mapping);
			memset(mapping, 0, sizeof(*mapping));
			return -L_EACCES;
		}
		if (file_result < 0) {
			release_mapping_backing(mapping);
			memset(mapping, 0, sizeof(*mapping));
			return fail_mmap2(
				impl, arguments, ARM32_LINUX_MMAP_FAILURE_FILE_VIEW);
		}
		if (file_result > 0) {
			if (guest_mem_reserve_cpu(
			        &mapping->backing->origin, base, size) != KIKI_CPU_OK ||
			    set_mapping_view(
			        mapping, mapping->backing, base, size) != 0) {
				release_mapping_backing(mapping);
				memset(mapping, 0, sizeof(*mapping));
				return fail_mmap2(
					impl, arguments,
					ARM32_LINUX_MMAP_FAILURE_HOST_RESERVE);
			}
		}
		/* Publish the requested permissions immediately. Attaching RWX and
		 * then removing EXEC repeats topology work on every guest engine and
		 * needlessly invalidates translations for fresh data allocations. */
		if (attach_mapping_to_process(
		        impl, mapping, guest_cpu_protection(protection)) == 0)
			break;
		release_mapping_backing(mapping);
		if (fixed || base > impl->mmap_limit - size - ARM32_PAGE_SIZE)
			return fail_mmap2(
				impl, arguments, ARM32_LINUX_MMAP_FAILURE_GUEST_ATTACH);
		base = align_down(base + size + ARM32_PAGE_SIZE + ARM32_PAGE_SIZE - 1u);
		if ((uint64_t)base + size > impl->mmap_limit)
			return fail_mmap2(
				impl, arguments, ARM32_LINUX_MMAP_FAILURE_GUEST_ATTACH);
		while (mapping_overlaps(impl, base, size)) {
			if (base > impl->mmap_limit - size - ARM32_PAGE_SIZE)
				return fail_mmap2(
					impl, arguments, ARM32_LINUX_MMAP_FAILURE_GUEST_ATTACH);
			base = align_down(base + size + ARM32_PAGE_SIZE + ARM32_PAGE_SIZE - 1u);
		}
	}
	mapping->active = 1;
	mapping->is_stack = stack_mapping ? 1u : 0u;
	mapping->page_protections = create_page_protections(
		size, guest_cpu_protection(protection));
	mapping->page_present = create_page_presence(size);
	if (!mapping->page_protections || !mapping->page_present) {
		detach_mapping_from_process(impl, mapping);
		release_mapping_backing(mapping);
		free(mapping->page_protections);
		free(mapping->page_present);
		memset(mapping, 0, sizeof(*mapping));
		return fail_mmap2(
			impl, arguments, ARM32_LINUX_MMAP_FAILURE_PAGE_TRACKING);
	}
	mapping->present_page_count = size / ARM32_PAGE_SIZE;
	/* Fresh anonymous backing is already demand-zero on every host. Writing
	 * it here faults in the entire reservation (including unused worker
	 * stacks) while all guest engines are stopped for the topology change. */
	int result = anonymous || mapping_is_file_backed(mapping)
		? 0 : fill_mapping(impl, mapping, base, length, fd, offset);
	if (result < 0) {
		detach_mapping_from_process(impl, mapping);
		release_mapping_backing(mapping);
		free(mapping->page_protections);
		free(mapping->page_present);
		memset(mapping, 0, sizeof(*mapping));
		return result;
	}
	if (fs_trace_enabled() && mapping_is_file_backed(mapping))
		fprintf(stderr,
		        "[arm32-fs] mmap2 fd=%d offset=0x%llx length=0x%x "
		        "base=0x%08x size=0x%x threads=%u -> lazy read-only file view\n",
		        fd, (unsigned long long)offset, length, base, size,
		        impl->thread_count);
	if (!fixed && !stack_mapping) {
		impl->mmap_cursor = base + size;
		if (impl->mmap_cursor >= impl->mmap_limit)
			impl->mmap_cursor = impl->mmap_base;
	}
	if (impl->boot_profile) {
		if (stack_mapping) {
			impl->boot_profile->stack_mapping_count++;
			impl->boot_profile->stack_mapping_bytes += size;
		} else if (anonymous) {
			impl->boot_profile->mmap_anon_count++;
			impl->boot_profile->mmap_anon_bytes += size;
		} else if (mapping_is_file_backed(mapping)) {
			impl->boot_profile->mmap_file_view_count++;
			impl->boot_profile->mmap_file_view_bytes += size;
		} else {
			impl->boot_profile->mmap_file_count++;
			impl->boot_profile->mmap_file_bytes += size;
		}
	}
	return (int32_t)base;
}

static int process_range_is_backed(
	arm32_linux_impl_t *impl, uint32_t address, uint32_t size);

typedef struct {
	guest_mem_t *memory;
	uint64_t address;
} arm32_discard_backing_t;

static void discard_backing_mutation(void *backing, size_t size, void *user)
{
	arm32_discard_backing_t *operation = user;
	/* Worker stacks can discard almost 16 MB at once. Return those pages to
	 * demand-zero backing instead of faulting and dirtying each one while
	 * every guest engine is stopped. Small or host-unaligned ranges retain
	 * the eager fallback, as on AArch64. */
	if (size >= 1024u * 1024u &&
	    guest_mem_discard_zero(operation->memory, operation->address, size) == 0)
		return;
	memset(backing, 0, size);
}

static int discard_anonymous_pages(
	arm32_linux_impl_t *impl, uint32_t address, uint32_t size)
{
	uint64_t end = (uint64_t)address + size;
	uint64_t heap_end = ((uint64_t)impl->brk_current + ARM32_PAGE_SIZE - 1u) &
		~((uint64_t)ARM32_PAGE_SIZE - 1u);
	for (uint64_t page = address; page < end;) {
		guest_mem_t *memory = NULL;
		uint64_t chunk_end = page + ARM32_PAGE_SIZE;
		if (page >= impl->heap.base && page < impl->brk_current) {
			memory = &impl->heap;
			chunk_end = heap_end;
		} else {
			arm32_mapping_t *mapping = mapping_containing(
				impl, (uint32_t)page, ARM32_PAGE_SIZE);
			if (mapping) {
				chunk_end = (uint64_t)mapping->base + mapping->size;
				/* Views are non-owning: only the origin carries the host
				 * reservation metadata required by native discard. Bound
				 * each operation to this view, including split mappings. */
				if (!mapping_is_file_backed(mapping))
					memory = &mapping->backing->origin;
			}
		}
		if (chunk_end > end)
			chunk_end = end;
		if (memory) {
			size_t chunk_size = (size_t)(chunk_end - page);
			arm32_discard_backing_t operation = {memory, page};
			if (mutate_process_backing(impl, guest_to_host(memory, page),
			        chunk_size, discard_backing_mutation, &operation) != KIKI_CPU_OK)
				return -1;
		}
		page = chunk_end;
	}
	return 0;
}

static int32_t sys_mprotect(arm32_linux_impl_t *impl, uint32_t address,
	                       uint32_t length, uint32_t protection)
{
	uint32_t size;
	if ((address & (ARM32_PAGE_SIZE - 1u)) || align_size(length, &size) != 0)
		return -L_EINVAL;
	if (!process_range_is_backed(impl, address, size))
		return -L_ENOMEM;
	uint32_t native_protection = guest_cpu_protection(protection);
	if ((native_protection & KIKI_CPU_WRITE) &&
	    range_overlaps_readonly_file_mapping(impl, address, size))
		return -L_EACCES;
	int unchanged = 1;
	for (uint64_t page = address; page < (uint64_t)address + size;
	     page += ARM32_PAGE_SIZE)
		if (tracked_page_protection(impl, (uint32_t)page) !=
		        native_protection) {
			unchanged = 0;
			break;
		}
	if (unchanged)
		return 0;
	arm32_mapping_t *mapping = mapping_containing(impl, address, size);
	if (mapping && mapping->protection_edits_since_compaction >=
	        ARM32_LINUX_PROTECTION_COMPACT_INTERVAL &&
	    !process_has_region_headroom(
		    impl, ARM32_LINUX_PROTECTION_COMPACT_INTERVAL * 2u) &&
	    mapping->present_page_count == mapping->size / ARM32_PAGE_SIZE) {
		/* Overlay edits do not consume physical slots. Compact only when
		 * actual topology pressure warrants rebuilding the mapping.
		 * A safe preflight/restore failure must not change mprotect semantics. */
		if (compact_mapping_in_process(impl, mapping) ==
		        ARM32_MAPPING_COMPACTION_FATAL)
			return -L_ENOMEM;
	}
	if (!process_has_region_headroom(impl, 2u) &&
	    (!mapping || compact_mapping_in_process(impl, mapping) !=
	        ARM32_MAPPING_COMPACTED ||
	     !process_has_region_headroom(impl, 2u)))
		return -L_ENOMEM;
	if (protect_process(impl, address, size, native_protection) != 0)
		return -L_ENOMEM;
	track_page_protections(impl, address, size, native_protection);
	if (mapping && mapping->protection_edits_since_compaction < UINT32_MAX)
		mapping->protection_edits_since_compaction++;
	return 0;
}

static int guest_page_is_backed(arm32_linux_impl_t *impl, uint32_t address)
{
	for (size_t index = 0; index < impl->fixed_region_count; index++) {
		const guest_mem_t *memory = impl->fixed_regions[index].region.memory;
		if (address >= memory->base &&
		    address < (uint64_t)memory->base + memory->size)
			return 1;
	}
	if (address >= impl->heap.base && address < impl->brk_current)
		return 1;
	arm32_mapping_t *mapping = mapping_containing(
		impl, address, ARM32_PAGE_SIZE);
	return mapping_range_is_present(mapping, address, ARM32_PAGE_SIZE);
}

static int process_range_is_backed(
	arm32_linux_impl_t *impl, uint32_t address, uint32_t size)
{
	uint64_t end = (uint64_t)address + size;
	if (end > (uint64_t)UINT32_MAX + 1u)
		return 0;
	for (uint64_t page = address; page < end; page += ARM32_PAGE_SIZE)
		if (!guest_page_is_backed(impl, (uint32_t)page))
			return 0;
	return 1;
}

static int32_t sys_madvise(
	arm32_linux_impl_t *impl, uint32_t address, uint32_t length,
	uint32_t advice)
{
	host_mutex_lock(&impl->state_lock);
	impl->last_madvise_address = address;
	impl->last_madvise_length = length;
	impl->last_madvise_advice = advice;
	impl->madvise_count++;
	host_mutex_unlock(&impl->state_lock);
	if (address & (ARM32_PAGE_SIZE - 1u))
		return -L_EINVAL;
	if (!length)
		return 0;
	uint32_t size;
	if (align_size(length, &size) != 0 ||
	    !process_range_is_backed(impl, address, size))
		return -L_ENOMEM;
	/* Access-pattern hints do not change guest-visible contents. DONTNEED is
	 * different: Linux replaces discarded anonymous private pages with zero
	 * pages on the next access. Allocators rely on that guarantee when recycling
	 * arenas, so retaining stale bytes can corrupt later object construction. */
	switch (advice) {
	case 0: /* MADV_NORMAL */
	case 1: /* MADV_RANDOM */
	case 2: /* MADV_SEQUENTIAL */
	case 3: /* MADV_WILLNEED */
		return 0;
	case 4: /* MADV_DONTNEED */
		return discard_anonymous_pages(impl, address, size) == 0 ? 0 : -L_EFAULT;
	default:
		return -L_EINVAL;
	}
}

typedef struct {
	arm32_mapping_t *source;
	uint32_t overlap_base;
	uint32_t overlap_size;
	arm32_mapping_t slices[2];
	uint32_t slice_count;
	arm32_mapping_t *reserved_slot;
} arm32_munmap_operation_t;

typedef struct {
	kiki_cpu_t *cpu;
	const arm32_mapping_t *mapping;
} arm32_munmap_undo_t;

static void release_prepared_mapping_slice(arm32_mapping_t *slice)
{
	if (!slice)
		return;
	free(slice->page_protections);
	free(slice->page_present);
	memset(slice, 0, sizeof(*slice));
}

static int prepare_mapping_slice(
	const arm32_mapping_t *source, uint32_t base, uint32_t size,
	arm32_mapping_t *slice)
{
	if (!source || !source->active || !source->backing || !slice || !size ||
	    base < source->base ||
	    (uint64_t)base + size > (uint64_t)source->base + source->size)
		return -1;
	memset(slice, 0, sizeof(*slice));
	slice->active = 1;
	if (set_mapping_view(
	        slice, source->backing, base, size) != 0)
		return -1;
	uint32_t page_count = size / ARM32_PAGE_SIZE;
	uint32_t first_page = (base - source->base) / ARM32_PAGE_SIZE;
	slice->page_protections = (uint8_t *)malloc(page_count);
	slice->page_present = (uint8_t *)malloc(page_count);
	if (!slice->page_protections || !slice->page_present) {
		release_prepared_mapping_slice(slice);
		return -1;
	}
	memcpy(
		slice->page_protections,
		source->page_protections + first_page, page_count);
	memcpy(
		slice->page_present,
		source->page_present + first_page, page_count);
	for (uint32_t page = 0; page < page_count; page++)
		if (slice->page_present[page])
			slice->present_page_count++;
	slice->protection_edits_since_compaction = 0;
	return 0;
}

static void release_munmap_operations(
	arm32_munmap_operation_t *operations, uint32_t operation_count)
{
	if (!operations)
		return;
	for (uint32_t operation = 0; operation < operation_count; operation++)
		for (uint32_t slice = 0;
		     slice < operations[operation].slice_count; slice++)
			release_prepared_mapping_slice(
				&operations[operation].slices[slice]);
	free(operations);
}

static arm32_munmap_operation_t *munmap_operation_for_mapping(
	arm32_munmap_operation_t *operations, uint32_t operation_count,
	const arm32_mapping_t *mapping)
{
	for (uint32_t operation = 0; operation < operation_count; operation++)
		if (operations[operation].source == mapping)
			return &operations[operation];
	return NULL;
}

static int munmap_slot_is_reserved(
	const arm32_munmap_operation_t *operations, uint32_t operation_count,
	const arm32_mapping_t *slot)
{
	for (uint32_t operation = 0; operation < operation_count; operation++)
		if (operations[operation].reserved_slot == slot)
			return 1;
	return 0;
}

static int clear_mapping_view_from_engine(
	kiki_cpu_t *cpu, uint32_t base, uint32_t size)
{
	kiki_cpu_region_t *regions = NULL;
	uint32_t region_count = 0;
	if (!cpu || !size ||
	    kiki_cpu_regions(cpu, &regions, &region_count) != KIKI_CPU_OK)
		return -1;
	uint64_t end = (uint64_t)base + size;
	int result = 0;
	for (uint32_t index = 0; index < region_count; index++) {
		uint64_t start = regions[index].begin > base
			? regions[index].begin : base;
		uint64_t region_end = regions[index].end + 1u;
		uint64_t overlap_end = region_end < end ? region_end : end;
		if (start >= overlap_end)
			continue;
		if (kiki_cpu_unmap(cpu, start, (size_t)(overlap_end - start)) != KIKI_CPU_OK)
			result = -1;
	}
	(void)kiki_cpu_regions_free(regions);
	return result;
}

static int restore_mapping_to_engine(
	kiki_cpu_t *cpu, const arm32_mapping_t *mapping)
{
	if (!cpu || !mapping)
		return -1;
	if (clear_mapping_view_from_engine(
	        cpu, mapping->base, mapping->size) != 0)
		return -1;
	if (attach_memory_with_page_protections(
	        cpu, &mapping->memory,
	        mapping->page_protections) != 0) {
		(void)clear_mapping_view_from_engine(
			cpu, mapping->base, mapping->size);
		return -1;
	}
	return 0;
}

static void mark_topology_restore_failure(arm32_linux_impl_t *impl)
{
	host_mutex_lock(&impl->state_lock);
	if (impl->fault_error == KIKI_CPU_OK) {
		impl->fault_tid = impl->dispatch_thread
			? impl->dispatch_thread->tid : 0;
		impl->fault_pc = impl->dispatch_thread
			? impl->dispatch_thread->current_pc : 0;
		impl->fault_error = KIKI_CPU_BACKEND_ERROR;
	}
	request_process_stop_locked(impl);
	host_mutex_unlock(&impl->state_lock);
	wake_device_waiters_for_stop(impl, 1);
}

static int rollback_munmap(
	arm32_linux_impl_t *impl, kiki_cpu_t *failed_cpu,
	const arm32_mapping_t *failed_mapping,
	arm32_munmap_undo_t *undo, size_t undo_count)
{
	int failed = restore_mapping_to_engine(
		failed_cpu, failed_mapping) != 0;
	while (undo_count) {
		arm32_munmap_undo_t *entry = &undo[--undo_count];
		if (restore_mapping_to_engine(
		        entry->cpu, entry->mapping) != 0)
			failed = 1;
	}
	if (failed)
		mark_topology_restore_failure(impl);
	return failed ? -1 : 0;
}

static int32_t sys_munmap(arm32_linux_impl_t *impl, uint32_t address, uint32_t length)
{
	uint32_t size;
	if ((address & (ARM32_PAGE_SIZE - 1u)) || !length ||
	    align_size(length, &size) != 0)
		return -L_EINVAL;
	uint64_t end = (uint64_t)address + size;
	uint32_t overlap_count = 0;
	for (int index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
		const arm32_mapping_t *mapping = &impl->mappings[index];
		if (mapping->active &&
		    address < (uint64_t)mapping->base + mapping->size &&
		    mapping->base < end)
			overlap_count++;
	}
	if (!overlap_count)
		return 0;
	arm32_munmap_operation_t *operations =
		(arm32_munmap_operation_t *)calloc(
			overlap_count, sizeof(*operations));
	if (!operations)
		return -L_ENOMEM;
	uint32_t operation_count = 0;
	uint32_t partial_count = 0;
	for (int index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
		arm32_mapping_t *mapping = &impl->mappings[index];
		if (!mapping->active ||
		    address >= (uint64_t)mapping->base + mapping->size ||
		    mapping->base >= end)
			continue;
		arm32_munmap_operation_t *operation =
			&operations[operation_count++];
		operation->source = mapping;
		operation->overlap_base =
			address > mapping->base ? address : mapping->base;
		uint64_t mapping_end =
			(uint64_t)mapping->base + mapping->size;
		uint64_t overlap_end = end < mapping_end ? end : mapping_end;
		operation->overlap_size =
			(uint32_t)(overlap_end - operation->overlap_base);
		if (operation->overlap_size != mapping->size)
			partial_count++;
		if (mapping->base < operation->overlap_base) {
			uint32_t prefix_size =
				operation->overlap_base - mapping->base;
			if (prepare_mapping_slice(
			        mapping, mapping->base, prefix_size,
			        &operation->slices[operation->slice_count++]) != 0) {
				release_munmap_operations(
					operations, operation_count);
				return -L_ENOMEM;
			}
		}
		if (overlap_end < mapping_end) {
			uint32_t suffix_base = (uint32_t)overlap_end;
			uint32_t suffix_size =
				(uint32_t)(mapping_end - overlap_end);
			if (prepare_mapping_slice(
			        mapping, suffix_base, suffix_size,
			        &operation->slices[operation->slice_count++]) != 0) {
				release_munmap_operations(
					operations, operation_count);
				return -L_ENOMEM;
			}
		}
	}
	/* A middle removal needs one additional descriptor. Slots from mappings
	 * which this transaction removes completely may be reused at commit. */
	for (uint32_t operation = 0; operation < operation_count; operation++) {
		arm32_munmap_operation_t *middle = &operations[operation];
		if (middle->slice_count != 2u)
			continue;
		for (int index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
			arm32_mapping_t *candidate = &impl->mappings[index];
			if (candidate == middle->source ||
			    munmap_slot_is_reserved(
			        operations, operation_count, candidate))
				continue;
			arm32_munmap_operation_t *candidate_operation =
				munmap_operation_for_mapping(
					operations, operation_count, candidate);
			if (!candidate->active ||
			    (candidate_operation &&
			     candidate_operation->slice_count == 0u)) {
				middle->reserved_slot = candidate;
				break;
			}
		}
		if (!middle->reserved_slot) {
			release_munmap_operations(
				operations, operation_count);
			return -L_ENOMEM;
		}
	}

	if (partial_count > UINT32_MAX / 2u) {
		release_munmap_operations(operations, operation_count);
		return -L_ENOMEM;
	}
	uint32_t region_headroom = partial_count * 2u;
	uint32_t thread_count = 0;
	for (arm32_linux_thread_t *thread = impl->threads; thread;
	     thread = thread->next) {
		if (region_headroom &&
		    !guest_cpu_has_region_headroom(
		        thread->cpu, region_headroom)) {
			release_munmap_operations(
				operations, operation_count);
			return -L_ENOMEM;
		}
		thread_count++;
		if (impl->shared_address_space)
			break;
	}
	if (!thread_count ||
	    operation_count > SIZE_MAX / thread_count ||
	    (size_t)operation_count * thread_count >
	        SIZE_MAX / sizeof(arm32_munmap_undo_t)) {
		release_munmap_operations(operations, operation_count);
		return -L_ENOMEM;
	}
	size_t undo_capacity = (size_t)operation_count * thread_count;
	arm32_munmap_undo_t *undo =
		(arm32_munmap_undo_t *)calloc(
			undo_capacity, sizeof(*undo));
	if (!undo) {
		release_munmap_operations(operations, operation_count);
		return -L_ENOMEM;
	}
	size_t undo_count = 0;
	for (arm32_linux_thread_t *thread = impl->threads; thread;
	     thread = thread->next) {
		for (uint32_t operation = 0;
		     operation < operation_count; operation++) {
			arm32_munmap_operation_t *entry =
				&operations[operation];
			if (kiki_cpu_unmap(thread->cpu, entry->overlap_base, entry->overlap_size) != KIKI_CPU_OK) {
				(void)rollback_munmap(
					impl, thread->cpu, entry->source,
					undo, undo_count);
				free(undo);
				release_munmap_operations(
					operations, operation_count);
				return -L_ENOMEM;
			}
			undo[undo_count].cpu = thread->cpu;
			undo[undo_count].mapping = entry->source;
			undo_count++;
		}
		if (impl->shared_address_space)
			break;
	}
	free(undo);

	/* Commit is allocation-free and cannot fail. Remove complete mappings
	 * first so their descriptors can serve as reserved middle-split slots. */
	for (uint32_t operation = 0; operation < operation_count; operation++) {
		arm32_munmap_operation_t *entry = &operations[operation];
		if (entry->slice_count)
			continue;
		release_mapping_backing(entry->source);
		free(entry->source->page_protections);
		free(entry->source->page_present);
		memset(entry->source, 0, sizeof(*entry->source));
	}
	for (uint32_t operation = 0; operation < operation_count; operation++) {
		arm32_munmap_operation_t *entry = &operations[operation];
		if (!entry->slice_count)
			continue;
		uint8_t *old_page_protections =
			entry->source->page_protections;
		uint8_t *old_page_present = entry->source->page_present;
		arm32_mapping_backing_t *backing =
			entry->source->backing;
		*entry->source = entry->slices[0];
		memset(
			&entry->slices[0], 0,
			sizeof(entry->slices[0]));
		if (entry->slice_count == 2u) {
			retain_mapping_backing(backing);
			*entry->reserved_slot = entry->slices[1];
			memset(
				&entry->slices[1], 0,
				sizeof(entry->slices[1]));
		}
		free(old_page_protections);
		free(old_page_present);
	}
	release_munmap_operations(operations, operation_count);
	return 0;
}

static int ranges_overlap(
	uint32_t first_base, uint32_t first_size,
	uint32_t second_base, uint32_t second_size)
{
	return first_base < (uint64_t)second_base + second_size &&
	       second_base < (uint64_t)first_base + first_size;
}

static int find_mremap_destination(
	arm32_linux_impl_t *impl, const arm32_mapping_t *source,
	uint32_t size, uint32_t *destination)
{
	uint32_t base = impl->mmap_base;
	while ((uint64_t)base + size <= impl->mmap_limit) {
		uint32_t next = base;
		if (ranges_overlap(base, size, source->base, source->size)) {
			uint64_t source_end = (uint64_t)source->base + source->size;
			if (source_end > UINT32_MAX) return -1;
			next = (uint32_t)source_end;
		}
		for (int index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
			const arm32_mapping_t *mapping = &impl->mappings[index];
			if (!mapping->active || mapping == source ||
			    !ranges_overlap(base, size, mapping->base, mapping->size))
				continue;
			uint64_t mapping_end = (uint64_t)mapping->base + mapping->size;
			if (mapping_end > UINT32_MAX) return -1;
			if ((uint32_t)mapping_end > next) next = (uint32_t)mapping_end;
		}
		if (next == base) {
			*destination = base;
			return 0;
		}
		if (next > UINT32_MAX - (ARM32_PAGE_SIZE - 1u)) return -1;
		base = align_down(next + ARM32_PAGE_SIZE - 1u);
	}
	return -1;
}

static int restore_mapping_to_process(
	arm32_linux_impl_t *impl, arm32_mapping_t *mapping)
{
	return attach_mapping_to_process(impl, mapping, (KIKI_CPU_READ | KIKI_CPU_WRITE | KIKI_CPU_EXEC)) == 0 &&
	       apply_mapping_protections_to_process(impl, mapping) == 0 ? 0 : -1;
}

static int32_t sys_mremap(
	arm32_linux_impl_t *impl, uint32_t old_address, uint32_t old_length,
	uint32_t new_length, uint32_t flags, uint32_t new_address)
{
	uint32_t old_size, new_size;
	if ((old_address & (ARM32_PAGE_SIZE - 1u)) ||
	    align_size(old_length, &old_size) != 0 ||
	    align_size(new_length, &new_size) != 0 ||
	    (flags & ~(ARM32_MREMAP_MAYMOVE | ARM32_MREMAP_FIXED)) ||
	    ((flags & ARM32_MREMAP_FIXED) && !(flags & ARM32_MREMAP_MAYMOVE)))
		return -L_EINVAL;

	arm32_mapping_t *mapping = mapping_containing(impl, old_address, old_size);
	if (!mapping || mapping->base != old_address || mapping->size != old_size)
		return -L_EFAULT;
	if (!mapping_range_is_present(mapping, old_address, old_size))
		return -L_EFAULT;
	/* Large direct file views stay lazy: rebuilding one would commit/copy
	 * gigabytes. Copied file mappings retain their request provenance below. */
	if (mapping_is_file_backed(mapping))
		return -L_EINVAL;

	if (new_size == old_size && !(flags & ARM32_MREMAP_FIXED))
		return (int32_t)old_address;

	uint32_t destination = old_address;
	if (flags & ARM32_MREMAP_FIXED) {
		if ((new_address & (ARM32_PAGE_SIZE - 1u)) ||
		    new_address < impl->mmap_base ||
		    (uint64_t)new_address + new_size > impl->mmap_limit ||
		    ranges_overlap(new_address, new_size, old_address, old_size))
			return -L_EINVAL;
		if (mapping_overlaps_except(impl, new_address, new_size, mapping))
			return -L_EINVAL;
		destination = new_address;
	} else if (new_size > old_size &&
	           ((uint64_t)old_address + new_size > impl->mmap_limit ||
	            mapping_overlaps_except(
	                impl, old_address, new_size, mapping))) {
		if (!(flags & ARM32_MREMAP_MAYMOVE))
			return -L_ENOMEM;
		if (find_mremap_destination(
		        impl, mapping, new_size, &destination) != 0)
			return -L_ENOMEM;
	}

	arm32_mapping_t replacement;
	memset(&replacement, 0, sizeof(replacement));
	replacement.active = 1;
	replacement.base = destination;
	replacement.size = new_size;
	replacement.backing = create_mapping_backing();
	if (!replacement.backing)
		return -L_ENOMEM;
	if (mapping->backing->requested_file) {
		replacement.backing->requested_file = 1;
		replacement.backing->requested_shared =
			mapping->backing->requested_shared;
		replacement.backing->source_file_offset =
			mapping->backing->source_file_offset +
			(old_address - mapping->backing->origin.base);
	}
	if (guest_mem_reserve_cpu(
	        &replacement.backing->origin, destination, new_size) != KIKI_CPU_OK ||
	    set_mapping_view(
	        &replacement, replacement.backing,
	        destination, new_size) != 0) {
		release_mapping_backing(&replacement);
		return -L_ENOMEM;
	}
	replacement.page_protections = create_page_protections(new_size, 0);
	replacement.page_present = create_page_presence(new_size);
	if (!replacement.page_protections || !replacement.page_present) {
		release_mapping_backing(&replacement);
		free(replacement.page_protections);
		free(replacement.page_present);
		return -L_ENOMEM;
	}

	uint32_t copy_size = old_size < new_size ? old_size : new_size;
	memcpy(replacement.memory.host, mapping->memory.host, copy_size);
	memcpy(replacement.page_protections, mapping->page_protections,
	       copy_size / ARM32_PAGE_SIZE);
	memcpy(replacement.page_present, mapping->page_present,
	       copy_size / ARM32_PAGE_SIZE);
	if (new_size > old_size) {
		uint8_t extension_protection =
			mapping->page_protections[old_size / ARM32_PAGE_SIZE - 1u];
		memset(replacement.page_protections + old_size / ARM32_PAGE_SIZE,
		       extension_protection,
		       (new_size - old_size) / ARM32_PAGE_SIZE);
	}
	for (uint32_t page = 0; page < new_size / ARM32_PAGE_SIZE; page++)
		if (replacement.page_present[page])
			replacement.present_page_count++;

	if (destination == old_address) {
		if (unmap_mapping_from_process(impl, mapping) != 0) {
			release_mapping_backing(&replacement);
			free(replacement.page_protections);
			free(replacement.page_present);
			return -L_ENOMEM;
		}
		if (restore_mapping_to_process(impl, &replacement) != 0) {
			detach_mapping_from_process(impl, &replacement);
			(void)restore_mapping_to_process(impl, mapping);
			release_mapping_backing(&replacement);
			free(replacement.page_protections);
			free(replacement.page_present);
			return -L_ENOMEM;
		}
	} else {
		if (restore_mapping_to_process(impl, &replacement) != 0) {
			detach_mapping_from_process(impl, &replacement);
			release_mapping_backing(&replacement);
			free(replacement.page_protections);
			free(replacement.page_present);
			return -L_ENOMEM;
		}
		if (unmap_mapping_from_process(impl, mapping) != 0) {
			detach_mapping_from_process(impl, &replacement);
			release_mapping_backing(&replacement);
			free(replacement.page_protections);
			free(replacement.page_present);
			return -L_ENOMEM;
		}
	}

	arm32_mapping_t old_mapping = *mapping;
	uint8_t *old_page_protections = mapping->page_protections;
	uint8_t *old_page_present = mapping->page_present;
	*mapping = replacement;
	release_mapping_backing(&old_mapping);
	free(old_page_protections);
	free(old_page_present);
	if (destination + new_size > impl->mmap_cursor)
		impl->mmap_cursor = destination + new_size;
	return (int32_t)destination;
}

static int32_t sys_writev(arm32_linux_impl_t *impl, int fd,
	                      uint32_t vectors, uint32_t count)
{
	if (count > 1024u)
		return -L_EINVAL;
	if (fd >= 0 && fd < ARM32_LINUX_FD_MAX &&
	    impl->fds[fd].type == FD_SPIKE2_UART) {
		uint8_t frame[SPIKE2_UART_REQUEST_CAPACITY];
		uint32_t frame_length = 0;
		for (uint32_t index = 0; index < count; index++) {
			uint32_t vector[2];
			uint64_t vector_address =
				(uint64_t)vectors + (uint64_t)index * 8u;
			if (vector_address > UINT32_MAX ||
			    guest_read(impl, (uint32_t)vector_address,
			               vector, sizeof(vector)) != 0)
				return -L_EFAULT;
			if (vector[1] > SPIKE2_UART_REQUEST_CAPACITY - frame_length)
				return -L_EINVAL;
			if (guest_read(impl, vector[0], frame + frame_length,
			               vector[1]) != 0)
				return -L_EFAULT;
			frame_length += vector[1];
		}
		return uart_write_bytes(impl, fd, frame, frame_length);
	}
	uint32_t total = 0;
	for (uint32_t index = 0; index < count; index++) {
		uint32_t vector[2];
		if (guest_read(impl, vectors + index * 8u, vector, sizeof(vector)) != 0)
			return total ? (int32_t)total : -L_EFAULT;
		int32_t result = sys_write(impl, fd, vector[0], vector[1]);
		if (result < 0) return total ? (int32_t)total : result;
		if ((uint64_t)total + (uint32_t)result > INT32_MAX)
			return -L_EINVAL;
		total += (uint32_t)result;
		if ((uint32_t)result != vector[1]) break;
	}
	return (int32_t)total;
}

static int32_t sys_set_tls(arm32_linux_impl_t *impl, uint32_t value)
{
	return kiki_cpu_write_register(
		impl->dispatch_thread->cpu, (kiki_cpu_register_t){KIKI_CPU_TLS, 1}, &value,
		sizeof(value)) == KIKI_CPU_OK
		? 0 : -L_EINVAL;
}

static int32_t sys_ugetrlimit(arm32_linux_impl_t *impl, uint32_t resource,
	                          uint32_t destination)
{
	uint32_t limits[2] = { UINT32_MAX, UINT32_MAX };
	if (resource == 3u) limits[0] = impl->stack_limit;
	if (resource == 7u) limits[0] = limits[1] = ARM32_LINUX_FD_MAX;
	return guest_write(impl, destination, limits, sizeof(limits)) == 0 ? 0 : -L_EFAULT;
}

static int32_t futex_read_timespec(
	kiki_cpu_t *cpu, uint32_t address, uint64_t *nanoseconds)
{
	uint32_t words[2];
	if (!address || !nanoseconds ||
	    kiki_cpu_read_memory(cpu, address, words, sizeof(words)) != KIKI_CPU_OK)
		return -L_EFAULT;
	int32_t seconds = (int32_t)words[0];
	int32_t nanos = (int32_t)words[1];
	if (seconds < 0 || nanos < 0 || nanos >= 1000000000)
		return -L_EINVAL;
	*nanoseconds = (uint64_t)(uint32_t)seconds * UINT64_C(1000000000) +
	               (uint32_t)nanos;
	return 0;
}

static uint64_t futex_wait_microseconds(
	arm32_linux_impl_t *impl,
	int has_deadline, uint64_t deadline, int realtime)
{
	if (!has_deadline)
		return UINT64_C(60000000);
	uint64_t now = realtime
		? guest_realtime_nanoseconds(impl)
		: guest_monotonic_nanoseconds(impl);
	if (now >= deadline)
		return 0u;
	uint64_t remaining = deadline - now;
	uint64_t microseconds = (remaining + UINT64_C(999)) / UINT64_C(1000);
	uint64_t cap_us = atomic_load(&impl->pause_started_host_ns)
		? UINT64_C(50000) : (realtime ? UINT64_C(1000000) : UINT64_C(60000000));
	if (microseconds > cap_us)
		microseconds = cap_us;
	return microseconds ? microseconds : 1u;
}

static int32_t futex_wait(
	arm32_linux_impl_t *impl, arm32_linux_thread_t *thread, kiki_cpu_t *cpu,
	uint32_t pc,
	uint32_t address, uint32_t expected, uint32_t timeout_address,
	uint32_t bitset, int absolute_timeout, int realtime_timeout)
{
	uint64_t deadline = 0;
	int has_deadline = timeout_address != 0;
	if (has_deadline) {
		int32_t result = futex_read_timespec(thread->cpu, timeout_address, &deadline);
		if (result != 0)
			return result;
		if (!absolute_timeout) {
			uint64_t now = guest_monotonic_nanoseconds(impl);
			deadline = deadline > UINT64_MAX - now ? UINT64_MAX : now + deadline;
		}
	}

	host_mutex_lock(&impl->futex_lock);
	uint32_t current;
	int32_t result = guest_futex_read_word_cpu(cpu, address, &current);
	if (result != 0) {
		host_mutex_unlock(&impl->futex_lock);
		return result;
	}
	if (current != expected) {
		host_mutex_unlock(&impl->futex_lock);
		return -L_EAGAIN;
	}
	if (impl->futex_stopping || process_stopping(impl) ||
	    checkpoint_requested(impl)) {
		host_mutex_unlock(&impl->futex_lock);
		return -L_EINTR;
	}
	if (has_deadline &&
	    futex_wait_microseconds(
		    impl, 1, deadline, realtime_timeout) == 0u) {
		host_mutex_unlock(&impl->futex_lock);
		return -L_ETIMEDOUT;
	}

	thread->futex_waiter.woken = 0;
	thread->futex_waiter.interrupted = 0;
	thread->futex_waiter.has_deadline = has_deadline;
	guest_futex_enqueue_locked(
		&impl->futex_table, &thread->futex_waiter, address, bitset);
	if (impl->dependency_trace.events) {
		arm32_dependency_event_t event = {0};
		event.kind = ARM32_DEPENDENCY_FUTEX_ENQUEUE;
		event.detail.futex.address = address;
		event.detail.futex.expected = expected;
		event.detail.futex.bitset = bitset;
		event.detail.futex.wait_sequence = thread->current_syscall_sequence;
		dependency_trace_record(impl, thread, &event);
	}
	if (futex_trace_matches(impl, address))
		fprintf(stderr,
		        "[arm32-futex] wait-enter tid=%u pc=%08x address=%08x "
		        "expected=%08x bitset=%08x\n",
		        thread->tid, pc, address, expected, bitset);
	kiki_cpu_t *sleeping_cpu = cpu;
	arm32_linux_thread_t *sleeping_thread = thread;
	uint32_t agent_owner_before = impl->agent_startup.owner_tid;
	arm32_agent_park(&impl->agent_startup, thread->tid, address);
	int agent_released = agent_owner_before != 0 && impl->agent_startup.owner_tid == 0;
	if (agent_released && impl->boot_profile)
		impl->boot_profile->agent_defer_park++;
	uint64_t deadline_clock_ns = has_deadline
		? (realtime_timeout
			? guest_realtime_ns_to_clock_ns(impl, deadline)
			: guest_monotonic_ns_to_clock_ns(impl, deadline))
		: 0u;
	arm32_boot_ff_wakes_t wakes = {0, 0};
	uint64_t bp_futex_start = 0u;
	int registered_timed = 0;
	host_mutex_lock(&impl->state_lock);
	if (impl->boot_profile) {
		bp_futex_start = monotonic_nanoseconds();
		boot_profile_account_locked(impl, bp_futex_start);
		if (has_deadline)
			impl->boot_profile->finite_waiters++;
	}
	set_thread_state_locked(thread, ARM32_LINUX_THREAD_WAITING,
		ARM32_LINUX_THREAD_WAIT_FUTEX);
	if (has_deadline &&
	    atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed)) {
		thread->timed_wait_kind = ARM32_TIMED_WAIT_FUTEX;
		thread->timed_wait_deadline_ns = deadline_clock_ns;
		thread->timed_wait_cond = NULL;
		registered_timed = 1;
	}
	if (agent_released)
		signal_io_state_mask_locked(impl, ARM32_IO_MASK_BIT(FD_LOCAL_SOCKET));
	boot_clock_maybe_advance_locked(impl, thread, &wakes);
	host_mutex_unlock(&impl->state_lock);
	/* Keep futex_lock held until the BQL is released. A waker can acquire the
	 * BQL next, but cannot inspect the queue until the condition wait atomically
	 * releases futex_lock, so compare/enqueue/park cannot lose a wake. */
	bql_unlock(impl);
	if (wakes.wake_futex)
		guest_futex_broadcast_timed_locked(&impl->futex_table);
	if (wakes.wake_uart && impl->uart_sync_initialized) {
		host_mutex_unlock(&impl->futex_lock);
		host_mutex_lock(&impl->uart_lock);
		signal_uart_ready_locked(impl);
		host_mutex_unlock(&impl->uart_lock);
		host_mutex_lock(&impl->futex_lock);
	}
	int timed_out = 0;
	for (;;) {
		if (thread->futex_waiter.woken || thread->futex_waiter.interrupted ||
		    impl->futex_stopping || process_stopping(impl) ||
		    checkpoint_requested(impl))
			break;
		if (!has_deadline) {
			host_cond_wait(&thread->futex_waiter.cond, &impl->futex_lock);
			continue;
		}
		uint64_t wait_us = futex_wait_microseconds(
			impl, has_deadline, deadline, realtime_timeout);
		if (!wait_us) {
			timed_out = 1;
			break;
		}
		unsigned wait_ms = (unsigned)((wait_us + UINT64_C(999)) / UINT64_C(1000));
		(void)host_cond_timedwait(
			&thread->futex_waiter.cond, &impl->futex_lock,
			wait_ms ? wait_ms : 1u);
	}
	int was_requeued = thread->futex_waiter.queued &&
		thread->futex_waiter.key.offset != (uint64_t)address;
	if (thread->futex_waiter.queued)
		guest_futex_remove_locked(&impl->futex_table, &thread->futex_waiter);
	if (thread->futex_waiter.woken)
		result = 0;
	else if (thread->futex_waiter.interrupted || impl->futex_stopping ||
	         process_stopping(impl) || checkpoint_requested(impl))
		result = -L_EINTR;
	else if (timed_out)
		result = -L_ETIMEDOUT;
	else
		result = -L_EINTR;
	thread->futex_waiter.woken = 0;
	thread->futex_waiter.interrupted = 0;
	thread->futex_waiter.has_deadline = 0;
	memset(&thread->futex_waiter.key, 0, sizeof(thread->futex_waiter.key));
	thread->futex_waiter.bitset = 0;
	host_mutex_unlock(&impl->futex_lock);
	if (registered_timed ||
	    atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed)) {
		host_mutex_lock(&impl->state_lock);
		if (registered_timed) {
			sleeping_thread->timed_wait_kind = ARM32_TIMED_WAIT_NONE;
			sleeping_thread->timed_wait_deadline_ns = 0u;
			sleeping_thread->timed_wait_cond = NULL;
		}
		if (atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed) ||
		    impl->boot_profile)
			mark_thread_waking_locked(impl, sleeping_thread);
		host_mutex_unlock(&impl->state_lock);
	}
	if (bp_futex_start)
		boot_profile_wait_exit(
			impl, sleeping_thread,
			has_deadline ? ARM32_BOOT_WAIT_FUTEX_TIMED : ARM32_BOOT_WAIT_FUTEX_INDEF,
			pc, bp_futex_start, has_deadline, 0, 1);
	/* Never reacquire the BQL while holding futex_lock: a waker owns the BQL
	 * before it takes futex_lock. */
	resume_guest_execution(impl, sleeping_thread, __func__);
	impl->dispatch_cpu = sleeping_cpu;
	impl->dispatch_thread = sleeping_thread;
	thread->checkpoint_futex_requeued = (result == -L_EINTR && was_requeued);
	thread_end_explicit_wait(sleeping_thread);
	if (futex_trace_matches(impl, address)) {
		uint32_t final_word = 0;
		int final_word_valid =
			guest_futex_read_word_cpu(cpu, address, &final_word) == 0;
		fprintf(stderr,
		        "[arm32-futex] wait-exit tid=%u pc=%08x address=%08x "
		        "result=%d word=%s%08x\n",
		        thread->tid, pc, address, result,
		        final_word_valid ? "" : "unreadable:", final_word);
	}
	if (impl->dependency_trace.events) {
		arm32_dependency_event_t event = {0};
		event.kind = ARM32_DEPENDENCY_FUTEX_RETURN;
		event.detail.futex.address = address;
		event.detail.futex.wait_sequence = thread->current_syscall_sequence;
		event.detail.futex.result = result;
		dependency_trace_record(impl, thread, &event);
	}
	return result;
}

static int32_t futex_sign_extend_12(uint32_t value)
{
	return (int32_t)(value << 20u) >> 20u;
}

static int futex_compare(int32_t left, uint32_t comparison, int32_t right)
{
	switch (comparison) {
	case ARM32_FUTEX_CMP_EQ: return left == right;
	case ARM32_FUTEX_CMP_NE: return left != right;
	case ARM32_FUTEX_CMP_LT: return left < right;
	case ARM32_FUTEX_CMP_LE: return left <= right;
	case ARM32_FUTEX_CMP_GT: return left > right;
	case ARM32_FUTEX_CMP_GE: return left >= right;
	default: return -1;
	}
}

static int32_t sys_futex(
	arm32_linux_impl_t *impl, arm32_linux_thread_t *thread, kiki_cpu_t *cpu,
	const uint32_t arguments[7], uint32_t pc)
{
	uint32_t address = arguments[0];
	uint32_t raw_operation = arguments[1];
	uint32_t operation = raw_operation & ARM32_FUTEX_CMD_MASK;
	int realtime = (raw_operation & ARM32_FUTEX_CLOCK_REALTIME) != 0;
	if (realtime && operation != ARM32_FUTEX_WAIT_BITSET)
		return -L_ENOSYS;

	switch (operation) {
	case ARM32_FUTEX_WAIT:
		return futex_wait(
			impl, thread, cpu, pc, address, arguments[2], arguments[3],
			ARM32_FUTEX_BITSET_MATCH_ANY, 0, 0);
	case ARM32_FUTEX_WAIT_BITSET:
		if (!arguments[5])
			return -L_EINVAL;
		return futex_wait(
			impl, thread, cpu, pc, address, arguments[2], arguments[3],
			arguments[5], 1, realtime);
	case ARM32_FUTEX_WAKE:
	case ARM32_FUTEX_WAKE_BITSET: {
		if ((int32_t)arguments[2] < 0)
			return -L_EINVAL;
		uint32_t mask = operation == ARM32_FUTEX_WAKE_BITSET
			? arguments[5] : ARM32_FUTEX_BITSET_MATCH_ANY;
		if (!mask)
			return -L_EINVAL;
		uint32_t ignored;
		int32_t result = guest_futex_read_word_cpu(cpu, address, &ignored);
		if (result != 0)
			return result;
		host_mutex_lock(&impl->futex_lock);
		uint32_t woken = futex_wake_with_dependency_trace_locked(
			impl, thread, operation, address, arguments[2], mask);
		host_mutex_unlock(&impl->futex_lock);
		if (futex_trace_matches(impl, address))
			fprintf(stderr,
			        "[arm32-futex] wake tid=%u pc=%08x address=%08x max=%u "
			        "woken=%u\n",
			        thread->tid, pc, address, arguments[2], woken);
		return (int32_t)woken;
	}
	case ARM32_FUTEX_CMP_REQUEUE: {
		if ((int32_t)arguments[2] < 0 || (int32_t)arguments[3] < 0)
			return -L_EINVAL;
		uint32_t destination = arguments[4];
		if (address == destination)
			return -L_EINVAL;
		host_mutex_lock(&impl->futex_lock);
		uint32_t current, destination_word;
		int32_t result = guest_futex_read_word_cpu(cpu, address, &current);
		if (result == 0)
			result = guest_futex_read_word_cpu(
				cpu, destination, &destination_word);
		(void)destination_word;
		if (result != 0) {
			host_mutex_unlock(&impl->futex_lock);
			return result;
		}
		if (current != arguments[5]) {
			host_mutex_unlock(&impl->futex_lock);
			return -L_EAGAIN;
		}
		uint32_t woken = futex_wake_with_dependency_trace_locked(
			impl, thread, operation, address, arguments[2],
			ARM32_FUTEX_BITSET_MATCH_ANY);
		uint32_t moved = futex_requeue_with_dependency_trace_locked(
			impl, thread, address, destination, arguments[3]);
		host_mutex_unlock(&impl->futex_lock);
		if (futex_trace_matches(impl, address) ||
		    futex_trace_matches(impl, destination))
			fprintf(stderr,
			        "[arm32-futex] requeue tid=%u pc=%08x source=%08x "
			        "destination=%08x woken=%u moved=%u\n",
			        thread->tid, pc, address, destination, woken, moved);
		return (int32_t)(woken + moved);
	}
	case ARM32_FUTEX_WAKE_OP: {
		if ((int32_t)arguments[2] < 0 || (int32_t)arguments[3] < 0)
			return -L_EINVAL;
		uint32_t encoded = arguments[5];
		uint32_t encoded_operation = (encoded >> 28u) & 0xfu;
		uint32_t alu = encoded_operation & 7u;
		uint32_t comparison = (encoded >> 24u) & 0xfu;
		int32_t operand = futex_sign_extend_12((encoded >> 12u) & 0xfffu);
		int32_t compare_operand = futex_sign_extend_12(encoded & 0xfffu);
		if (alu > ARM32_FUTEX_OP_XOR || comparison > ARM32_FUTEX_CMP_GE)
			return -L_ENOSYS;
		if (encoded_operation & 8u) {
			if (operand < 0 || operand >= 32)
				return -L_EINVAL;
			operand = (int32_t)(UINT32_C(1) << (uint32_t)operand);
		}
		uint32_t destination = arguments[4];
		host_mutex_lock(&impl->futex_lock);
		uint32_t source_word, old_word;
		int32_t result = guest_futex_read_word_cpu(cpu, address, &source_word);
		if (result == 0)
			result = guest_futex_read_word_cpu(cpu, destination, &old_word);
		(void)source_word;
		if (result != 0) {
			host_mutex_unlock(&impl->futex_lock);
			return result;
		}
		uint32_t new_word;
		switch (alu) {
		case ARM32_FUTEX_OP_SET: new_word = (uint32_t)operand; break;
		case ARM32_FUTEX_OP_ADD: new_word = old_word + (uint32_t)operand; break;
		case ARM32_FUTEX_OP_OR: new_word = old_word | (uint32_t)operand; break;
		case ARM32_FUTEX_OP_ANDN: new_word = old_word & ~(uint32_t)operand; break;
		case ARM32_FUTEX_OP_XOR: new_word = old_word ^ (uint32_t)operand; break;
		default:
			host_mutex_unlock(&impl->futex_lock);
			return -L_ENOSYS;
		}
		result = guest_futex_write_word_cpu(cpu, destination, new_word);
		if (result != 0) {
			host_mutex_unlock(&impl->futex_lock);
			return result;
		}
		int comparison_result = futex_compare(
			(int32_t)old_word, comparison, compare_operand);
		uint32_t woken = futex_wake_with_dependency_trace_locked(
			impl, thread, operation, address, arguments[2],
			ARM32_FUTEX_BITSET_MATCH_ANY);
		if (comparison_result > 0)
			woken += futex_wake_with_dependency_trace_locked(
				impl, thread, operation, destination, arguments[3],
				ARM32_FUTEX_BITSET_MATCH_ANY);
		host_mutex_unlock(&impl->futex_lock);
		if (futex_trace_matches(impl, address) ||
		    futex_trace_matches(impl, destination))
			fprintf(stderr,
			        "[arm32-futex] wake-op tid=%u pc=%08x source=%08x "
			        "destination=%08x compare=%d woken=%u\n",
			        thread->tid, pc, address, destination,
			        comparison_result, woken);
		return (int32_t)woken;
	}
	default:
		return -L_ENOSYS;
	}
}

static int32_t sys_nanosleep(
	arm32_linux_impl_t *impl, uint32_t request_address, uint32_t remainder_address,
	uint32_t pc)
{
	uint32_t request[2];
	if (!request_address ||
	    guest_read(impl, request_address, request, sizeof(request)) != 0)
		return -L_EFAULT;
	if (request[1] >= 1000000000u || request[0] > 86400u)
		return -L_EINVAL;
	uint64_t request_ns = (uint64_t)request[0] * UINT64_C(1000000000) +
	                      (uint64_t)request[1];
	kiki_cpu_t *sleeping_cpu = impl->dispatch_cpu;
	arm32_linux_thread_t *sleeping_thread = impl->dispatch_thread;
	if (sleeping_thread && nanosleep_trace_matches(impl, sleeping_thread->tid)) {
		uint32_t emitted = impl->nanosleep_trace_emitted++;
		if (emitted < 64u)
			fprintf(stderr,
			        "[arm32-nanosleep] tid=%u pc=%08x request=%u.%09u\n",
			        sleeping_thread->tid, pc, request[0], request[1]);
		else if (emitted == 64u)
			fprintf(stderr,
			        "[arm32-nanosleep] trace limit reached; further calls suppressed\n");
	}
	if (!request_ns)
		return 0;
	uint64_t start_guest_ns = guest_monotonic_nanoseconds(impl);
	uint64_t deadline_guest_ns = request_ns > UINT64_MAX - start_guest_ns
		? UINT64_MAX : start_guest_ns + request_ns;
	uint64_t deadline_clock_ns =
		guest_monotonic_ns_to_clock_ns(impl, deadline_guest_ns);
	host_cond_t *wait_cond =
		(sleeping_thread && sleeping_thread->io_cond_initialized)
			? &sleeping_thread->io_cond : &impl->io_ready_cond;
	/* The SVC callback runs while the cooperative execution lock is held.
	 * Drop it for the wakeable guest-clock wait so a cloned peer can run or
	 * boot fast-forwarding can advance idle time, then reacquire BQL before
	 * returning to the surrounding execution call. */
	arm32_boot_ff_wakes_t wakes = {0, 0};
	uint64_t bp_ns_start = 0u;
	host_mutex_lock(&impl->state_lock);
	if (impl->boot_profile) {
		bp_ns_start = monotonic_nanoseconds();
		boot_profile_account_locked(impl, bp_ns_start);
		impl->boot_profile->finite_waiters++;
	}
	if (sleeping_thread) {
		set_thread_state_locked(
			sleeping_thread, ARM32_LINUX_THREAD_WAITING,
			ARM32_LINUX_THREAD_WAIT_NANOSLEEP);
		sleeping_thread->timed_wait_kind = ARM32_TIMED_WAIT_STATE_COND;
		sleeping_thread->timed_wait_deadline_ns = deadline_clock_ns;
		sleeping_thread->timed_wait_cond = wait_cond;
	}
	bql_unlock(impl);
	boot_clock_maybe_advance_locked(impl, sleeping_thread, &wakes);
	if (wakes.wake_futex || wakes.wake_uart) {
		host_mutex_unlock(&impl->state_lock);
		boot_clock_flush_external_wakes(impl, &wakes);
		host_mutex_lock(&impl->state_lock);
	}
	while (!impl->stop_requested && !checkpoint_requested(impl)) {
		uint64_t now_ns = guest_monotonic_nanoseconds(impl);
		if (now_ns >= deadline_guest_ns)
			break;
		if (impl->execution_paused) {
			(void)host_cond_timedwait(wait_cond, &impl->state_lock, 50u);
			continue;
		}
		uint64_t remaining_ns = deadline_guest_ns - now_ns;
		if (atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed)) {
			uint64_t rem_ms = (remaining_ns + UINT64_C(999999)) / UINT64_C(1000000);
			unsigned wait_ms = rem_ms > 50u ? 50u : (unsigned)(rem_ms ? rem_ms : 1u);
			(void)host_cond_timedwait(wait_cond, &impl->state_lock, wait_ms);
		} else {
			uint64_t wait_us = (remaining_ns + UINT64_C(999)) / UINT64_C(1000);
			if (!wait_us)
				wait_us = 1u;
			if (wait_us > UINT64_C(50000))
				wait_us = UINT64_C(50000);
			(void)host_cond_timedwait_us(wait_cond, &impl->state_lock, wait_us);
		}
	}
	if (sleeping_thread) {
		sleeping_thread->timed_wait_kind = ARM32_TIMED_WAIT_NONE;
		sleeping_thread->timed_wait_deadline_ns = 0u;
		sleeping_thread->timed_wait_cond = NULL;
	}
	if (atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed) ||
	    impl->boot_profile)
		mark_thread_waking_locked(impl, sleeping_thread);
	host_mutex_unlock(&impl->state_lock);
	if (bp_ns_start)
		boot_profile_wait_exit(impl, sleeping_thread, ARM32_BOOT_WAIT_NANOSLEEP,
			pc, bp_ns_start, 1, 0, 1);
	resume_guest_execution(impl, sleeping_thread, __func__);
	impl->dispatch_cpu = sleeping_cpu;
	impl->dispatch_thread = sleeping_thread;
	thread_end_explicit_wait(sleeping_thread);
	uint64_t end_guest_ns = guest_monotonic_nanoseconds(impl);
	if (end_guest_ns < deadline_guest_ns) {
		uint64_t rem_ns = deadline_guest_ns - end_guest_ns;
		if (remainder_address) {
			uint32_t remainder[2] = {
				(uint32_t)(rem_ns / UINT64_C(1000000000)),
				(uint32_t)(rem_ns % UINT64_C(1000000000)),
			};
			(void)guest_write(impl, remainder_address, remainder, sizeof(remainder));
		}
		return -L_EINTR;
	}
	return 0;
}

static int32_t sys_sched_yield(arm32_linux_impl_t *impl)
{
	kiki_cpu_t *yielding_cpu = impl->dispatch_cpu;
	arm32_linux_thread_t *yielding_thread = impl->dispatch_thread;
	/* sched_yield is an advisory handoff, but it must release the cooperative
	 * execution lock so another guest engine can actually run in-process. */
	bql_unlock(impl);
	host_thread_yield();
	resume_guest_execution(impl, yielding_thread, __func__);
	impl->dispatch_cpu = yielding_cpu;
	impl->dispatch_thread = yielding_thread;
	return 0;
}

static uint64_t host_realtime_nanoseconds(void)
{
#if defined(_WIN32)
	FILETIME file_time;
	GetSystemTimeAsFileTime(&file_time);
	ULARGE_INTEGER ticks;
	ticks.LowPart = file_time.dwLowDateTime;
	ticks.HighPart = file_time.dwHighDateTime;
	return (ticks.QuadPart - UINT64_C(116444736000000000)) * 100u;
#else
	struct timespec value;
	clock_gettime(CLOCK_REALTIME, &value);
	return (uint64_t)value.tv_sec * UINT64_C(1000000000) + (uint64_t)value.tv_nsec;
#endif
}

static uint64_t monotonic_nanoseconds(void)
{
#if defined(_WIN32)
	LARGE_INTEGER frequency, counter;
	QueryPerformanceFrequency(&frequency);
	QueryPerformanceCounter(&counter);
	uint64_t whole = (uint64_t)(counter.QuadPart / frequency.QuadPart);
	uint64_t remainder = (uint64_t)(counter.QuadPart % frequency.QuadPart);
	return whole * UINT64_C(1000000000) +
	       remainder * UINT64_C(1000000000) / (uint64_t)frequency.QuadPart;
#else
	struct timespec value;
	clock_gettime(CLOCK_MONOTONIC, &value);
	return (uint64_t)value.tv_sec * UINT64_C(1000000000) + (uint64_t)value.tv_nsec;
#endif
}

static int execution_pause_requested(const arm32_linux_impl_t *impl)
{
	return impl && atomic_load_explicit(
		&((arm32_linux_impl_t *)impl)->pause_requested, memory_order_acquire);
}

/* Host monotonic time with every host pause removed. While paused it stays at
 * the pause start, so guest clocks, futex deadlines and interval timers do not
 * advance; after resume the guest sees no gap. */
static uint64_t guest_clock_host_nanoseconds(const arm32_linux_impl_t *impl)
{
	if (!impl)
		return monotonic_nanoseconds();
	const atomic_uint *sequence = &impl->pause_seq;
	for (;;) {
		unsigned before = atomic_load(sequence);
		if (before & 1u) {
			host_thread_yield();
			continue;
		}
		uint64_t started = atomic_load(&impl->pause_started_host_ns);
		uint64_t total = atomic_load(&impl->paused_total_ns);
		uint64_t boot_offset = atomic_load(&impl->boot_clock_offset_ns);
		uint64_t host_now = started ? started : monotonic_nanoseconds();
		if (atomic_load(sequence) != before)
			continue;
		uint64_t base = host_now >= total ? host_now - total : 0;
		return base > UINT64_MAX - boot_offset ? UINT64_MAX : base + boot_offset;
	}
}

static uint64_t guest_monotonic_nanoseconds(
	const arm32_linux_impl_t *impl)
{
	uint64_t host_now = guest_clock_host_nanoseconds(impl);
	if (!impl || !impl->guest_monotonic_origin_host_ns)
		return host_now;
	uint64_t elapsed =
		host_now >= impl->guest_monotonic_origin_host_ns
			? host_now - impl->guest_monotonic_origin_host_ns : 0;
	return impl->guest_monotonic_origin_value_ns > UINT64_MAX - elapsed
		? UINT64_MAX
		: impl->guest_monotonic_origin_value_ns + elapsed;
}

static uint64_t guest_realtime_nanoseconds(
	const arm32_linux_impl_t *impl)
{
	uint64_t host_now = guest_clock_host_nanoseconds(impl);
	if (!impl || !impl->guest_realtime_origin_host_ns)
		return host_realtime_nanoseconds();
	uint64_t elapsed =
		host_now >= impl->guest_realtime_origin_host_ns
			? host_now - impl->guest_realtime_origin_host_ns : 0;
	return impl->guest_realtime_origin_value_ns > UINT64_MAX - elapsed
		? UINT64_MAX
		: impl->guest_realtime_origin_value_ns + elapsed;
}

static int32_t write_time_pair_cpu(kiki_cpu_t *cpu, uint32_t address,
	                               uint64_t nanoseconds, int microseconds)
{
	uint32_t pair[2];
	pair[0] = (uint32_t)(nanoseconds / UINT64_C(1000000000));
	pair[1] = (uint32_t)((nanoseconds % UINT64_C(1000000000)) /
	                    (microseconds ? 1000u : 1u));
	return guest_write_cpu(cpu, address, pair, sizeof(pair)) == 0 ? 0 : -L_EFAULT;
}

static int32_t write_time_pair(arm32_linux_impl_t *impl, uint32_t address,
	                           uint64_t nanoseconds, int microseconds)
{
	if (!impl->dispatch_thread)
		return -L_EFAULT;
	return write_time_pair_cpu(
		impl->dispatch_thread->cpu, address, nanoseconds, microseconds);
}

/* adjtimex(2). Any adjustment mode is a clock mutation and draws the same
 * EPERM the QEMU-user oracle relays from its unprivileged host process. The
 * read-only form (modes == 0) needs no privilege: report an undisciplined
 * clock — nothing NTP-syncs an emulated Spike 2 — carrying the guest's current
 * realtime, and return TIME_ERROR exactly as the kernel does for STA_UNSYNC.
 * Host clock state is never read beyond the shared realtime source and never
 * written. */
static int32_t sys_adjtimex(arm32_linux_impl_t *impl, uint32_t address)
{
	uint32_t modes = 0;
	if (guest_read(impl, address, &modes, sizeof(modes)) != 0)
		return -L_EFAULT;
	if (modes != 0)
		return -L_EPERM;
	uint32_t words[ARM32_TIMEX_SIZE / 4u] = {0};
	uint64_t now = guest_realtime_nanoseconds(impl);
	words[ARM32_TIMEX_WORD_MAXERROR] = ARM32_NTP_PHASE_LIMIT_US;
	words[ARM32_TIMEX_WORD_ESTERROR] = ARM32_NTP_PHASE_LIMIT_US;
	words[ARM32_TIMEX_WORD_STATUS] = ARM32_STA_UNSYNC;
	words[ARM32_TIMEX_WORD_PRECISION] = 1u;
	words[ARM32_TIMEX_WORD_TIME_SEC] =
		(uint32_t)(now / UINT64_C(1000000000));
	words[ARM32_TIMEX_WORD_TIME_USEC] =
		(uint32_t)((now % UINT64_C(1000000000)) / 1000u);
	words[ARM32_TIMEX_WORD_TICK] = 10000u;
	if (guest_write(impl, address, words, sizeof(words)) != 0)
		return -L_EFAULT;
	return ARM32_TIME_ERROR;
}

static int32_t sys_fcntl64(arm32_linux_impl_t *impl, int fd,
	                       uint32_t command, uint32_t argument)
{
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX || impl->fds[fd].type == FD_UNUSED)
		return -L_EBADF;
	switch (command) {
	case 1: return (int32_t)impl->fds[fd].descriptor_flags; /* F_GETFD */
	case 2: /* F_SETFD */
		impl->fds[fd].descriptor_flags = argument & 1u;
		return 0;
	case 3: /* F_GETFL */
		if (impl->fds[fd].type == FD_EVENTFD)
			return (int32_t)impl->fds[fd].eventfd->status_flags;
		if (impl->fds[fd].type == FD_LOCAL_STREAM)
			return (int32_t)impl->fds[fd].local_stream->status_flags;
		return (int32_t)impl->fds[fd].flags;
	case 4: /* F_SETFL: access mode is an open-file property. */
		if (impl->fds[fd].type == FD_EVENTFD)
			impl->fds[fd].eventfd->status_flags =
				(impl->fds[fd].eventfd->status_flags & 3u) |
				(argument & ~3u);
		else if (impl->fds[fd].type == FD_LOCAL_STREAM)
			impl->fds[fd].local_stream->status_flags =
				(impl->fds[fd].local_stream->status_flags & 3u) |
				(argument & ~3u);
		else
			impl->fds[fd].flags =
				(impl->fds[fd].flags & 3u) | (argument & ~3u);
		signal_io_state_mask(impl, ARM32_IO_MASK_BIT(impl->fds[fd].type));
		if (impl->fds[fd].type == FD_SPIKE2_UART &&
		    impl->uart_sync_initialized) {
			host_mutex_lock(&impl->uart_lock);
			signal_uart_ready_locked(impl);
			host_mutex_unlock(&impl->uart_lock);
		}
		return 0;
	default: return -L_EINVAL;
	}
}

static int32_t sys_socket(
	arm32_linux_impl_t *impl, uint32_t domain, uint32_t type,
	uint32_t protocol)
{
	if (conagent_trace_enabled(impl))
		fprintf(
			stderr,
			"[arm32-net] socket domain=%u type=0x%x protocol=%u\n",
			domain, type, protocol);
	/* The guest sees only runtime-owned networking surfaces. AF_NETLINK exposes
	 * a deterministic synthetic route table, datagram AF_INET exists for bounded
	 * interface ioctls, stream AF_INET/AF_INET6 can reach only Kiki's loopback
	 * HTTP service, and AF_UNIX carries in-process peers. No host socket or host
	 * interface identity crosses this boundary. */
	if (domain == ARM32_AF_NETLINK) {
		if (!impl->spike2_network_monitor)
			return -L_EAFNOSUPPORT;
		if ((type & ARM32_SOCK_TYPE_MASK) != ARM32_SOCK_RAW)
			return -L_ESOCKTNOSUPPORT;
		const uint32_t accepted = ARM32_SOCK_RAW |
			ARM32_SOCK_NONBLOCK | ARM32_SOCK_CLOEXEC;
		if (type & ~accepted)
			return -L_EINVAL;
		if (protocol != ARM32_NETLINK_ROUTE)
			return -L_EPROTONOSUPPORT;
		int fd = allocate_fd(impl);
		if (fd < 0)
			return -L_EMFILE;
		arm32_fd_t *descriptor = &impl->fds[fd];
		descriptor->type = FD_NETLINK_ROUTE;
		descriptor->socket_domain = ARM32_AF_NETLINK;
		descriptor->flags = 2u | (type & ARM32_SOCK_NONBLOCK);
		descriptor->descriptor_flags =
			(type & ARM32_SOCK_CLOEXEC) ? 1u : 0u;
		descriptor->inode = inode_for_path("socket:[netlink-route]");
		descriptor->mode = 0140666u;
		copy_text(
			descriptor->guest_path, sizeof(descriptor->guest_path),
			"socket:[netlink-route]");
		return fd;
	}
	if (domain == ARM32_AF_INET || domain == ARM32_AF_INET6) {
		uint32_t socket_type = type & ARM32_SOCK_TYPE_MASK;
		if (socket_type == ARM32_SOCK_DGRAM) {
			if (domain != ARM32_AF_INET || !impl->spike2_network_monitor)
				return -L_EAFNOSUPPORT;
			const uint32_t accepted = ARM32_SOCK_DGRAM |
				ARM32_SOCK_NONBLOCK | ARM32_SOCK_CLOEXEC;
			if (type & ~accepted)
				return -L_EINVAL;
			if (protocol != 0)
				return -L_EPROTONOSUPPORT;
			int fd = allocate_fd(impl);
			if (fd < 0)
				return -L_EMFILE;
			arm32_fd_t *descriptor = &impl->fds[fd];
			descriptor->type = FD_INET_DGRAM;
			descriptor->socket_domain = ARM32_AF_INET;
			descriptor->flags = 2u | (type & ARM32_SOCK_NONBLOCK);
			descriptor->descriptor_flags =
				(type & ARM32_SOCK_CLOEXEC) ? 1u : 0u;
			descriptor->inode = inode_for_path("socket:[inet-dgram]");
			descriptor->mode = 0140666u;
			copy_text(
				descriptor->guest_path, sizeof(descriptor->guest_path),
				"socket:[inet-dgram]");
			return fd;
		}
		if (socket_type != ARM32_SOCK_STREAM)
			return -L_ESOCKTNOSUPPORT;
		const uint32_t accepted = ARM32_SOCK_STREAM |
			ARM32_SOCK_NONBLOCK | ARM32_SOCK_CLOEXEC;
		if (type & ~accepted)
			return -L_EINVAL;
		if (protocol != 0u && protocol != 6u)
			return -L_EPROTONOSUPPORT;
		int fd = allocate_fd(impl);
		if (fd < 0)
			return -L_EMFILE;
		arm32_fd_t *descriptor = &impl->fds[fd];
		descriptor->type = FD_LOCAL_SOCKET;
		descriptor->socket_domain = (uint16_t)domain;
		descriptor->socket_send_buffer =
			ARM32_SOCKET_OPTION_BUFFER_DEFAULT;
		descriptor->socket_receive_buffer =
			ARM32_SOCKET_OPTION_BUFFER_DEFAULT;
		descriptor->flags = 2u | (type & ARM32_SOCK_NONBLOCK);
		descriptor->descriptor_flags =
			(type & ARM32_SOCK_CLOEXEC) ? 1u : 0u;
		descriptor->inode = inode_for_path("socket:[inet-stream]");
		descriptor->mode = 0140666u;
		copy_text(
			descriptor->guest_path, sizeof(descriptor->guest_path),
			"socket:[inet-stream]");
		return fd;
	}
	if (domain != ARM32_AF_UNIX) {
		if (fs_trace_enabled())
			fprintf(stderr,
			        "[arm32-net] socket domain=%u type=0x%x protocol=%u -> "
			        "-EAFNOSUPPORT\n",
			        domain, type, protocol);
		return -L_EAFNOSUPPORT;
	}
	if ((type & ARM32_SOCK_TYPE_MASK) != ARM32_SOCK_STREAM)
		return -L_ESOCKTNOSUPPORT;
	const uint32_t accepted = ARM32_SOCK_STREAM |
		ARM32_SOCK_NONBLOCK | ARM32_SOCK_CLOEXEC;
	if (type & ~accepted)
		return -L_EINVAL;
	if (protocol != 0)
		return -L_EPROTONOSUPPORT;
	int fd = allocate_fd(impl);
	if (fd < 0)
		return -L_EMFILE;
	arm32_fd_t *descriptor = &impl->fds[fd];
	descriptor->type = FD_LOCAL_SOCKET;
	descriptor->socket_domain = ARM32_AF_UNIX;
	descriptor->socket_send_buffer = ARM32_SOCKET_OPTION_BUFFER_DEFAULT;
	descriptor->socket_receive_buffer = ARM32_SOCKET_OPTION_BUFFER_DEFAULT;
	descriptor->flags = 2u | (type & ARM32_SOCK_NONBLOCK);
	descriptor->descriptor_flags =
		(type & ARM32_SOCK_CLOEXEC) ? 1u : 0u;
	descriptor->inode = inode_for_path("socket:[unix]");
	descriptor->mode = 0140666u;
	copy_text(
		descriptor->guest_path, sizeof(descriptor->guest_path),
		"socket:[unix]");
	return fd;
}

static int is_agent_service_name(const char *name, uint32_t name_length);

static int32_t read_socket_name(
	arm32_linux_impl_t *impl, uint32_t address, uint32_t length,
	char name[110], uint32_t *name_length)
{
	if (!address)
		return -L_EFAULT;
	if (length < 2u || length > 112u)
		return -L_EINVAL;
	uint8_t sockaddr[112];
	memset(sockaddr, 0, sizeof(sockaddr));
	if (guest_read(impl, address, sockaddr, length) != 0)
		return -L_EFAULT;
	uint16_t family = 0;
	memcpy(&family, sockaddr, sizeof(family));
	if (family != ARM32_AF_UNIX)
		return -L_EAFNOSUPPORT;
	uint32_t copied = length - 2u;
	memcpy(name, sockaddr + 2u, copied);
	if (copied < 110u)
		memset(name + copied, 0, 110u - copied);
	*name_length = copied;
	return 0;
}

static int32_t sys_bind(
	arm32_linux_impl_t *impl, int fd, uint32_t address, uint32_t length)
{
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
	    impl->fds[fd].type == FD_UNUSED)
		return -L_EBADF;
	if (impl->fds[fd].type == FD_NETLINK_ROUTE) {
		uint8_t sockaddr[12];
		if (length != sizeof(sockaddr))
			return -L_EINVAL;
		if (guest_read(impl, address, sockaddr, sizeof(sockaddr)) != 0)
			return -L_EFAULT;
		uint16_t family = 0;
		memcpy(&family, sockaddr, sizeof(family));
		if (family != ARM32_AF_NETLINK)
			return -L_EINVAL;
		impl->fds[fd].socket_bound = 1;
		return 0;
	}
	if (impl->fds[fd].type != FD_LOCAL_SOCKET)
		return -L_ENOTSOCK;
	if (length < 2u || length > 2u + sizeof(impl->fds[fd].socket_name))
		return -L_EINVAL;
	uint8_t sockaddr[2u + sizeof(impl->fds[fd].socket_name)];
	memset(sockaddr, 0, sizeof(sockaddr));
	if (guest_read(impl, address, sockaddr, length) != 0)
		return -L_EFAULT;
	uint16_t family = 0;
	memcpy(&family, sockaddr, sizeof(family));
	if (family != ARM32_AF_UNIX)
		return -L_EINVAL;
	memcpy(impl->fds[fd].socket_name, sockaddr + 2u, length - 2u);
	impl->fds[fd].socket_name_length = length - 2u;
	impl->fds[fd].socket_bound = 1;
	if (conagent_trace_enabled(impl))
		fprintf(
			stderr,
			"[arm32-net] bind fd=%d family=%u name_bytes=%u agent=%d\n",
			fd, family, length - 2u,
			is_agent_service_name(
				impl->fds[fd].socket_name,
				impl->fds[fd].socket_name_length));
	return 0;
}

static int32_t sys_connect_inet(
	arm32_linux_impl_t *impl, arm32_fd_t *socket,
	uint32_t address, uint32_t length)
{
	uint8_t sockaddr[28];
	if (!address)
		return -L_EFAULT;
	size_t required =
		socket->socket_domain == ARM32_AF_INET ? 16u : 28u;
	if (length < required ||
	    guest_read(impl, address, sockaddr, required) != 0)
		return length < required ? -L_EINVAL : -L_EFAULT;
	uint16_t family = 0;
	memcpy(&family, sockaddr, sizeof(family));
	if (family != socket->socket_domain)
		return -L_EAFNOSUPPORT;
	int loopback = 0;
	if (family == ARM32_AF_INET) {
		loopback = sockaddr[4] == 127u;
	} else {
		const uint8_t *bytes = sockaddr + 8u;
		loopback = bytes[15] == 1u;
		for (size_t index = 0; loopback && index < 15u; index++)
			if (bytes[index] != 0u)
				loopback = 0;
		if (!loopback && bytes[10] == 0xffu &&
		    bytes[11] == 0xffu && bytes[12] == 127u) {
			loopback = 1;
			for (size_t index = 0; index < 10u; index++)
				if (bytes[index] != 0u)
					loopback = 0;
		}
	}
	if (!loopback) {
		fprintf(
			stderr,
			"[arm32-net] Spike 2 INET connect blocked: "
			"loopback only (family=%u)\n",
			(unsigned)family);
		return -L_ENETUNREACH;
	}
	uint16_t port =
		(uint16_t)(((uint16_t)sockaddr[2] << 8) | sockaddr[3]);
	if (port != 8345u || !impl->http_exchange)
		return -L_ECONNREFUSED;
	uint32_t flags = socket->flags;
	uint32_t descriptor_flags = socket->descriptor_flags;
	uint32_t send_buffer = socket->socket_send_buffer;
	uint32_t receive_buffer = socket->socket_receive_buffer;
	uint16_t domain = socket->socket_domain;
	memset(socket, 0, sizeof(*socket));
	socket->type = FD_HTTP_STREAM;
	socket->flags = flags;
	socket->descriptor_flags = descriptor_flags;
	socket->inode = inode_for_path("socket:[loopback-http]");
	socket->mode = 0140666u;
	socket->socket_domain = domain;
	socket->socket_send_buffer = send_buffer;
	socket->socket_receive_buffer = receive_buffer;
	socket->socket_peer_address_length = (uint32_t)required;
	memcpy(socket->socket_peer_address, sockaddr, required);
	socket->socket_local_address_length = (uint32_t)required;
	memcpy(
		socket->socket_local_address, sockaddr,
		sizeof(socket->socket_domain));
	copy_text(
		socket->guest_path, sizeof(socket->guest_path),
		"socket:[loopback-http]");
	signal_io_state_mask(
		impl,
		ARM32_IO_MASK_BIT(FD_LOCAL_SOCKET) | ARM32_IO_MASK_BIT(FD_HTTP_STREAM));
	return 0;
}

static int32_t sys_connect(
	arm32_linux_impl_t *impl, int fd, uint32_t address, uint32_t length)
{
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
	    impl->fds[fd].type == FD_UNUSED)
		return -L_EBADF;
	if (impl->fds[fd].type == FD_LOCAL_STREAM ||
	    impl->fds[fd].type == FD_HTTP_STREAM)
		return -L_EISCONN;
	if (impl->fds[fd].type != FD_LOCAL_SOCKET)
		return -L_ENOTSOCK;
	if (impl->fds[fd].socket_listening)
		return -L_EINVAL;
	if (impl->fds[fd].socket_domain == ARM32_AF_INET ||
	    impl->fds[fd].socket_domain == ARM32_AF_INET6)
		return sys_connect_inet(
			impl, &impl->fds[fd], address, length);
	if (impl->fds[fd].socket_domain != ARM32_AF_UNIX)
		return -L_EAFNOSUPPORT;

	char peer_name[110];
	uint32_t peer_name_length = 0;
	int32_t result = read_socket_name(
		impl, address, length, peer_name, &peer_name_length);
	if (result != 0)
		return result;

	arm32_fd_t *listener = NULL;
	for (int candidate = 3; candidate < ARM32_LINUX_FD_MAX; candidate++) {
		arm32_fd_t *entry = &impl->fds[candidate];
		if (entry->type == FD_LOCAL_SOCKET && entry->socket_listening &&
		    entry->socket_name_length == peer_name_length &&
		    memcmp(entry->socket_name, peer_name, peer_name_length) == 0) {
			listener = entry;
			break;
		}
	}
	if (!listener ||
	    listener->socket_pending_size >= ARM32_SOCKET_BACKLOG_CAPACITY)
		return -L_ECONNREFUSED;

	arm32_local_stream_pair_t *pair =
		(arm32_local_stream_pair_t *)calloc(1, sizeof(*pair));
	if (!pair)
		return -L_ENOMEM;
	for (uint8_t side = 0; side < 2u; side++) {
		pair->endpoints[side].pair = pair;
		pair->endpoints[side].references = 1u;
		pair->endpoints[side].status_flags = 2u;
		pair->endpoints[side].side = side;
	}

	arm32_fd_t *client = &impl->fds[fd];
	arm32_local_stream_endpoint_t *client_endpoint = &pair->endpoints[0];
	arm32_local_stream_endpoint_t *server_endpoint = &pair->endpoints[1];
	client_endpoint->status_flags = client->flags;
	uint32_t descriptor_flags = client->descriptor_flags;
	memset(client, 0, sizeof(*client));
	client->type = FD_LOCAL_STREAM;
	client->flags = client_endpoint->status_flags;
	client->descriptor_flags = descriptor_flags;
	client->inode = inode_for_path("socket:[local]");
	client->mode = 0140666u;
	client->local_stream = client_endpoint;
	copy_text(client->guest_path, sizeof(client->guest_path), "socket:[local]");

	uint32_t tail =
		(listener->socket_pending_head + listener->socket_pending_size) %
		ARM32_SOCKET_BACKLOG_CAPACITY;
	listener->socket_pending[tail] = server_endpoint;
	listener->socket_pending_size++;
	signal_io_state_mask(impl, ARM32_IO_MASK_BIT(FD_LOCAL_SOCKET));
	if (conagent_trace_enabled(impl))
		fprintf(
			stderr,
			"[arm32-net] connect fd=%d name_bytes=%u result=0\n",
			fd, peer_name_length);
	return 0;
}

static int32_t write_raw_socket_address(
	arm32_linux_impl_t *impl, uint32_t address,
	uint32_t length_address, const uint8_t *sockaddr, uint32_t total)
{
	if (!address)
		return 0;
	if (!length_address)
		return -L_EFAULT;
	uint32_t capacity = 0;
	if (guest_read(
	        impl, length_address, &capacity, sizeof(capacity)) != 0)
		return -L_EFAULT;
	uint32_t copied = capacity < total ? capacity : total;
	if (copied && guest_write(impl, address, sockaddr, copied) != 0)
		return -L_EFAULT;
	return guest_write(
		impl, length_address, &total, sizeof(total)) == 0
		? 0 : -L_EFAULT;
}

static int32_t sys_getsockname(
	arm32_linux_impl_t *impl, int fd, uint32_t address,
	uint32_t length_address)
{
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
	    impl->fds[fd].type == FD_UNUSED)
		return -L_EBADF;
	arm32_fd_t *descriptor = &impl->fds[fd];
	if (descriptor->type == FD_HTTP_STREAM)
		return write_raw_socket_address(
			impl, address, length_address,
			descriptor->socket_local_address,
			descriptor->socket_local_address_length);
	if (descriptor->type == FD_LOCAL_SOCKET &&
	    (descriptor->socket_domain == ARM32_AF_INET ||
	     descriptor->socket_domain == ARM32_AF_INET6)) {
		uint8_t sockaddr[28] = {0};
		memcpy(
			sockaddr, &descriptor->socket_domain,
			sizeof(descriptor->socket_domain));
		return write_raw_socket_address(
			impl, address, length_address, sockaddr,
			descriptor->socket_domain == ARM32_AF_INET ? 16u : 28u);
	}
	return -L_ENOTCONN;
}

static int32_t sys_getpeername(
	arm32_linux_impl_t *impl, int fd, uint32_t address,
	uint32_t length_address)
{
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
	    impl->fds[fd].type == FD_UNUSED)
		return -L_EBADF;
	if (impl->fds[fd].type != FD_HTTP_STREAM)
		return -L_ENOTCONN;
	return write_raw_socket_address(
		impl, address, length_address,
		impl->fds[fd].socket_peer_address,
		impl->fds[fd].socket_peer_address_length);
}

static int netlink_append(
	uint8_t *response, size_t *length,
	const void *source, size_t source_length)
{
	if (!response || !length || !source ||
	    *length > ARM32_NETLINK_RESPONSE_CAPACITY ||
	    source_length > ARM32_NETLINK_RESPONSE_CAPACITY - *length)
		return -1;
	memcpy(response + *length, source, source_length);
	*length += source_length;
	return 0;
}

static int netlink_append_u8(
	uint8_t *response, size_t *length, uint8_t value)
{
	return netlink_append(response, length, &value, sizeof(value));
}

static int netlink_append_u16(
	uint8_t *response, size_t *length, uint16_t value)
{
	return netlink_append(response, length, &value, sizeof(value));
}

static int netlink_append_u32(
	uint8_t *response, size_t *length, uint32_t value)
{
	return netlink_append(response, length, &value, sizeof(value));
}

static int netlink_begin_message(
	uint8_t *response, size_t *length,
	uint16_t type, uint16_t flags, uint32_t sequence,
	size_t *message_start)
{
	if (!message_start)
		return -1;
	*message_start = *length;
	return netlink_append_u32(response, length, 0) == 0 &&
	       netlink_append_u16(response, length, type) == 0 &&
	       netlink_append_u16(response, length, flags) == 0 &&
	       netlink_append_u32(response, length, sequence) == 0 &&
	       netlink_append_u32(response, length, 0) == 0 ? 0 : -1;
}

static int netlink_finish_message(
	uint8_t *response, size_t length, size_t message_start)
{
	if (!response || message_start > length ||
	    length - message_start > UINT32_MAX)
		return -1;
	uint32_t message_length = (uint32_t)(length - message_start);
	memcpy(response + message_start, &message_length, sizeof(message_length));
	return 0;
}

static int netlink_append_attribute(
	uint8_t *response, size_t *length, uint16_t type,
	const void *value, uint16_t value_length)
{
	uint16_t attribute_length = (uint16_t)(4u + value_length);
	if (netlink_append_u16(response, length, attribute_length) != 0 ||
	    netlink_append_u16(response, length, type) != 0 ||
	    (value_length && netlink_append(
	        response, length, value, value_length) != 0))
		return -1;
	uint8_t padding[3] = {0};
	size_t aligned = ((size_t)attribute_length + 3u) & ~(size_t)3u;
	return aligned == attribute_length ? 0 : netlink_append(
		response, length, padding, aligned - attribute_length);
}

static int netlink_append_done(
	uint8_t *response, size_t *length, uint32_t sequence)
{
	size_t start = 0;
	return netlink_begin_message(
		       response, length, ARM32_NLMSG_DONE,
		       ARM32_NLM_F_MULTI, sequence, &start) == 0 &&
	       netlink_finish_message(response, *length, start) == 0 ? 0 : -1;
}

static int build_synthetic_route_response(
	uint16_t request_type, uint32_t sequence,
	uint8_t *response, size_t *response_length)
{
	static const uint8_t mac_address[6] = {
		0x02, 0x4b, 0x49, 0x4b, 0x49, 0x32,
	};
	static const uint8_t mac_broadcast[6] = {
		0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	};
	static const uint8_t interface_name[] = "eth0";
	static const uint8_t interface_address[4] = {192, 0, 2, 2};
	static const uint8_t interface_network[4] = {192, 0, 2, 0};
	static const uint8_t interface_broadcast[4] = {192, 0, 2, 255};
	static const uint8_t gateway_address[4] = {192, 0, 2, 1};
	const uint32_t interface_index = ARM32_SYNTHETIC_INTERFACE_INDEX;
	const uint16_t ethernet_type = ARM32_ARPHRD_ETHER;
	const uint32_t interface_flags =
		ARM32_IFF_UP | ARM32_IFF_BROADCAST |
		ARM32_IFF_RUNNING | ARM32_IFF_MULTICAST;
	const uint32_t interface_mtu = 1500u;
	const uint8_t interface_operstate = 6u;
	size_t length = 0;
	size_t start = 0;

	if (!response || !response_length)
		return -1;
	if (request_type == ARM32_RTM_GETLINK) {
		if (netlink_begin_message(
		        response, &length, ARM32_RTM_NEWLINK,
		        ARM32_NLM_F_MULTI, sequence, &start) != 0 ||
		    netlink_append_u8(response, &length, 0) != 0 ||
		    netlink_append_u8(response, &length, 0) != 0 ||
		    netlink_append_u16(response, &length, ethernet_type) != 0 ||
		    netlink_append_u32(response, &length, interface_index) != 0 ||
		    netlink_append_u32(response, &length, interface_flags) != 0 ||
		    netlink_append_u32(response, &length, UINT32_MAX) != 0 ||
		    netlink_append_attribute(response, &length, ARM32_IFLA_ADDRESS,
		        mac_address, sizeof(mac_address)) != 0 ||
		    netlink_append_attribute(response, &length, ARM32_IFLA_BROADCAST,
		        mac_broadcast, sizeof(mac_broadcast)) != 0 ||
		    netlink_append_attribute(response, &length, ARM32_IFLA_IFNAME,
		        interface_name, sizeof(interface_name)) != 0 ||
		    netlink_append_attribute(response, &length, ARM32_IFLA_MTU,
		        &interface_mtu, sizeof(interface_mtu)) != 0 ||
		    netlink_append_attribute(response, &length, ARM32_IFLA_OPERSTATE,
		        &interface_operstate, sizeof(interface_operstate)) != 0)
			return -1;
	} else if (request_type == ARM32_RTM_GETADDR) {
		const uint8_t address_family = ARM32_AF_INET;
		const uint8_t prefix_length = 24u;
		if (netlink_begin_message(
		        response, &length, ARM32_RTM_NEWADDR,
		        ARM32_NLM_F_MULTI, sequence, &start) != 0 ||
		    netlink_append_u8(response, &length, address_family) != 0 ||
		    netlink_append_u8(response, &length, prefix_length) != 0 ||
		    netlink_append_u8(response, &length, 0) != 0 ||
		    netlink_append_u8(response, &length, 0) != 0 ||
		    netlink_append_u32(response, &length, interface_index) != 0 ||
		    netlink_append_attribute(response, &length, ARM32_IFA_ADDRESS,
		        interface_address, sizeof(interface_address)) != 0 ||
		    netlink_append_attribute(response, &length, ARM32_IFA_LOCAL,
		        interface_address, sizeof(interface_address)) != 0 ||
		    netlink_append_attribute(response, &length, ARM32_IFA_LABEL,
		        interface_name, sizeof(interface_name)) != 0 ||
		    netlink_append_attribute(response, &length, ARM32_IFA_BROADCAST,
		        interface_broadcast, sizeof(interface_broadcast)) != 0)
			return -1;
	} else if (request_type == ARM32_RTM_GETROUTE) {
		const uint8_t address_family = ARM32_AF_INET;
		if (netlink_begin_message(
		        response, &length, ARM32_RTM_NEWROUTE,
		        ARM32_NLM_F_MULTI, sequence, &start) != 0 ||
		    netlink_append_u8(response, &length, address_family) != 0 ||
		    netlink_append_u8(response, &length, 0) != 0 ||
		    netlink_append_u8(response, &length, 0) != 0 ||
		    netlink_append_u8(response, &length, 0) != 0 ||
		    netlink_append_u8(response, &length, ARM32_RT_TABLE_MAIN) != 0 ||
		    netlink_append_u8(response, &length, ARM32_RTPROT_BOOT) != 0 ||
		    netlink_append_u8(response, &length, ARM32_RT_SCOPE_UNIVERSE) != 0 ||
		    netlink_append_u8(response, &length, ARM32_RTN_UNICAST) != 0 ||
		    netlink_append_u32(response, &length, 0) != 0 ||
		    netlink_append_attribute(response, &length, ARM32_RTA_GATEWAY,
		        gateway_address, sizeof(gateway_address)) != 0 ||
		    netlink_append_attribute(response, &length, ARM32_RTA_OIF,
		        &interface_index, sizeof(interface_index)) != 0)
			return -1;
		if (netlink_finish_message(response, length, start) != 0 ||
		    netlink_begin_message(
		        response, &length, ARM32_RTM_NEWROUTE,
		        ARM32_NLM_F_MULTI, sequence, &start) != 0 ||
		    netlink_append_u8(response, &length, address_family) != 0 ||
		    netlink_append_u8(response, &length, 24u) != 0 ||
		    netlink_append_u8(response, &length, 0) != 0 ||
		    netlink_append_u8(response, &length, 0) != 0 ||
		    netlink_append_u8(response, &length, ARM32_RT_TABLE_MAIN) != 0 ||
		    netlink_append_u8(response, &length, ARM32_RTPROT_KERNEL) != 0 ||
		    netlink_append_u8(response, &length, ARM32_RT_SCOPE_LINK) != 0 ||
		    netlink_append_u8(response, &length, ARM32_RTN_UNICAST) != 0 ||
		    netlink_append_u32(response, &length, 0) != 0 ||
		    netlink_append_attribute(response, &length, ARM32_RTA_DST,
		        interface_network, sizeof(interface_network)) != 0 ||
		    netlink_append_attribute(response, &length, ARM32_RTA_PREFSRC,
		        interface_address, sizeof(interface_address)) != 0 ||
		    netlink_append_attribute(response, &length, ARM32_RTA_OIF,
		        &interface_index, sizeof(interface_index)) != 0)
			return -1;
	} else {
		return -1;
	}
	if (netlink_finish_message(response, length, start) != 0 ||
	    netlink_append_done(response, &length, sequence) != 0)
		return -1;
	*response_length = length;
	return 0;
}

static int queue_netlink_response(
	arm32_fd_t *descriptor, const uint8_t *response, size_t response_length)
{
	if (!descriptor || !response || !response_length ||
	    descriptor->gl_response_offset > descriptor->gl_response_length)
		return -1;
	if (descriptor->gl_response &&
	    descriptor->gl_response_offset < descriptor->gl_response_length)
		return 1;
	release_gl_response(descriptor);
	uint8_t *queued = (uint8_t *)malloc(response_length);
	if (!queued)
		return -1;
	memcpy(queued, response, response_length);
	descriptor->gl_response = queued;
	descriptor->gl_response_length = response_length;
	descriptor->gl_response_offset = 0;
	return 0;
}

static int inet_socket_option_fields(
	arm32_fd_t *descriptor,
	uint32_t **send_buffer, uint32_t **receive_buffer)
{
	if (!descriptor ||
	    (descriptor->type != FD_HTTP_STREAM &&
	     !(descriptor->type == FD_LOCAL_SOCKET &&
	       (descriptor->socket_domain == ARM32_AF_INET ||
	        descriptor->socket_domain == ARM32_AF_INET6))))
		return 0;
	*send_buffer = &descriptor->socket_send_buffer;
	*receive_buffer = &descriptor->socket_receive_buffer;
	return 1;
}

static uint32_t socket_buffer_value(uint32_t requested, uint32_t minimum)
{
	uint64_t doubled = (uint64_t)requested * 2u;
	if (doubled < minimum)
		doubled = minimum;
	if (doubled > ARM32_SOCKET_OPTION_BUFFER_MAX)
		doubled = ARM32_SOCKET_OPTION_BUFFER_MAX;
	return (uint32_t)doubled;
}

static int32_t sys_setsockopt(
	arm32_linux_impl_t *impl, int fd, uint32_t level, uint32_t option,
	uint32_t value_address, uint32_t value_length)
{
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
	    impl->fds[fd].type == FD_UNUSED)
		return -L_EBADF;
	if (impl->fds[fd].type == FD_NETLINK_ROUTE) {
		if (level != ARM32_SOL_NETLINK ||
		    option != ARM32_NETLINK_ADD_MEMBERSHIP)
			return -L_ENOPROTOOPT;
		if (value_length != sizeof(uint32_t))
			return -L_EINVAL;
		uint32_t group = 0;
		if (guest_read(impl, value_address, &group, sizeof(group)) != 0)
			return -L_EFAULT;
		return group ? 0 : -L_EINVAL;
	}
	uint32_t *send_buffer = NULL;
	uint32_t *receive_buffer = NULL;
	if (!inet_socket_option_fields(
	        &impl->fds[fd], &send_buffer, &receive_buffer))
		return -L_ENOTSOCK;
	if (level != ARM32_SOL_SOCKET)
		return -L_ENOPROTOOPT;
	if (!value_address)
		return -L_EFAULT;
	if (value_length < sizeof(int32_t))
		return -L_EINVAL;
	int32_t value = 0;
	if (guest_read(impl, value_address, &value, sizeof(value)) != 0)
		return -L_EFAULT;
	switch (option) {
	case ARM32_SO_SNDBUF:
		if (value < 0)
			return -L_EINVAL;
		*send_buffer = socket_buffer_value(
			(uint32_t)value, ARM32_SOCKET_OPTION_SNDBUF_MIN);
		return 0;
	case ARM32_SO_RCVBUF:
		if (value < 0)
			return -L_EINVAL;
		*receive_buffer = socket_buffer_value(
			(uint32_t)value, ARM32_SOCKET_OPTION_RCVBUF_MIN);
		return 0;
	default:
		return -L_ENOPROTOOPT;
	}
}

static int32_t sys_getsockopt(
	arm32_linux_impl_t *impl, int fd, uint32_t level, uint32_t option,
	uint32_t value_address, uint32_t length_address)
{
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
	    impl->fds[fd].type == FD_UNUSED)
		return -L_EBADF;
	uint32_t *send_buffer = NULL;
	uint32_t *receive_buffer = NULL;
	if (!inet_socket_option_fields(
	        &impl->fds[fd], &send_buffer, &receive_buffer))
		return -L_ENOTSOCK;
	if (level != ARM32_SOL_SOCKET)
		return -L_ENOPROTOOPT;
	if (!length_address)
		return -L_EFAULT;
	uint32_t capacity = 0;
	if (guest_read(
	        impl, length_address, &capacity, sizeof(capacity)) != 0)
		return -L_EFAULT;
	if (capacity && !value_address)
		return -L_EFAULT;
	int32_t value = 0;
	switch (option) {
	case ARM32_SO_TYPE:
		value = ARM32_SOCK_STREAM;
		break;
	case ARM32_SO_ERROR:
		value = 0;
		break;
	case ARM32_SO_SNDBUF:
		value = (int32_t)*send_buffer;
		break;
	case ARM32_SO_RCVBUF:
		value = (int32_t)*receive_buffer;
		break;
	default:
		return -L_ENOPROTOOPT;
	}
	uint32_t value_length = sizeof(value);
	uint32_t copied = capacity < value_length ? capacity : value_length;
	if (copied && guest_write(impl, value_address, &value, copied) != 0)
		return -L_EFAULT;
	return guest_write(
		impl, length_address, &value_length,
		sizeof(value_length)) == 0 ? 0 : -L_EFAULT;
}

static int32_t sys_sendmsg(
	arm32_linux_impl_t *impl, int fd,
	uint32_t message_address, uint32_t flags)
{
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
	    impl->fds[fd].type == FD_UNUSED)
		return -L_EBADF;
	if (impl->fds[fd].type != FD_NETLINK_ROUTE)
		return -L_ENOTSOCK;
	if (flags != 0)
		return -L_EOPNOTSUPP;
	uint32_t message[7];
	if (guest_read(impl, message_address, message, sizeof(message)) != 0)
		return -L_EFAULT;
	if (message[0] && message[1]) {
		uint16_t family = 0;
		if (message[1] < sizeof(family) ||
		    guest_read(impl, message[0], &family, sizeof(family)) != 0)
			return -L_EFAULT;
		if (family != ARM32_AF_NETLINK)
			return -L_EINVAL;
	}
	if (message[3] == 0 || message[3] > 16u)
		return message[3] == 0 ? 0 : -L_EMSGSIZE;
	uint8_t request[ARM32_SOCKET_BUFFER_CAPACITY];
	size_t request_length = 0;
	for (uint32_t index = 0; index < message[3]; index++) {
		uint32_t vector[2];
		if (guest_read(
		        impl, message[2] + index * sizeof(vector),
		        vector, sizeof(vector)) != 0)
			return -L_EFAULT;
		if (vector[1] > sizeof(request) - request_length)
			return -L_EMSGSIZE;
		if (vector[1] && guest_read(
		        impl, vector[0], request + request_length,
		        vector[1]) != 0)
			return -L_EFAULT;
		request_length += vector[1];
	}
	if (request_length < 16u)
		return -L_EINVAL;
	uint32_t header_length = 0;
	uint16_t request_type = 0;
	uint32_t sequence = 0;
	memcpy(&header_length, request, sizeof(header_length));
	memcpy(&request_type, request + 4, sizeof(request_type));
	memcpy(&sequence, request + 8, sizeof(sequence));
	if (header_length < 16u || header_length > request_length)
		return -L_EINVAL;
	uint8_t response[ARM32_NETLINK_RESPONSE_CAPACITY];
	size_t response_length = 0;
	if (build_synthetic_route_response(
	        request_type, sequence, response, &response_length) != 0)
		return -L_EOPNOTSUPP;
	int queued = queue_netlink_response(
		&impl->fds[fd], response, response_length);
	if (queued != 0)
		return queued > 0 ? -L_EAGAIN : -L_ENOMEM;
	signal_io_state_mask(impl, ARM32_IO_MASK_BIT(FD_NETLINK_ROUTE));
	if (conagent_trace_enabled(impl))
		fprintf(
			stderr,
			"[arm32-net] netlink request type=0x%x sequence=%u response_bytes=%zu\n",
			(unsigned)request_type, (unsigned)sequence, response_length);
	return (int32_t)request_length;
}

static int32_t sys_recvmsg(
	arm32_linux_impl_t *impl, int fd,
	uint32_t message_address, uint32_t flags)
{
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
	    impl->fds[fd].type == FD_UNUSED)
		return -L_EBADF;
	if (impl->fds[fd].type != FD_NETLINK_ROUTE)
		return -L_ENOTSOCK;
	if (flags & ~(ARM32_MSG_TRUNC | ARM32_MSG_DONTWAIT))
		return -L_EOPNOTSUPP;
	arm32_fd_t *descriptor = &impl->fds[fd];
	if (!descriptor->gl_response ||
	    descriptor->gl_response_offset >= descriptor->gl_response_length)
		return -L_EAGAIN;
	uint32_t message[7];
	if (guest_read(impl, message_address, message, sizeof(message)) != 0)
		return -L_EFAULT;
	if (message[3] == 0 || message[3] > 16u)
		return -L_EMSGSIZE;
	size_t available = descriptor->gl_response_length -
		descriptor->gl_response_offset;
	size_t copied = 0;
	for (uint32_t index = 0; index < message[3] && copied < available; index++) {
		uint32_t vector[2];
		if (guest_read(
		        impl, message[2] + index * sizeof(vector),
		        vector, sizeof(vector)) != 0)
			return -L_EFAULT;
		size_t count = available - copied;
		if (count > vector[1])
			count = vector[1];
		if (count && guest_write(
		        impl, vector[0],
		        descriptor->gl_response +
		            descriptor->gl_response_offset + copied,
		        count) != 0)
			return -L_EFAULT;
		copied += count;
	}
	if (message[0] && message[1]) {
		uint8_t sockaddr[12] = {0};
		uint16_t family = ARM32_AF_NETLINK;
		memcpy(sockaddr, &family, sizeof(family));
		size_t name_length = message[1];
		if (name_length > sizeof(sockaddr))
			name_length = sizeof(sockaddr);
		if (guest_write(impl, message[0], sockaddr, name_length) != 0)
			return -L_EFAULT;
		message[1] = sizeof(sockaddr);
	}
	message[6] = copied < available ? ARM32_MSG_TRUNC : 0u;
	if (guest_write(impl, message_address, message, sizeof(message)) != 0)
		return -L_EFAULT;
	if (conagent_trace_enabled(impl))
		fprintf(
			stderr,
			"[arm32-net] netlink receive fd=%d available=%zu copied=%zu flags=0x%x\n",
			fd, available, copied, flags);
	release_gl_response(descriptor);
	signal_io_state_mask(impl, ARM32_IO_MASK_BIT(FD_NETLINK_ROUTE));
	return (flags & ARM32_MSG_TRUNC) ? (int32_t)available : (int32_t)copied;
}

static int is_agent_service_name(const char *name, uint32_t name_length)
{
	static const char expected[] = "/usr/local/spike/agent.uds";
	const size_t expected_length = sizeof(expected) - 1u;
	if (!name || name_length < 1u + expected_length ||
	    name[0] != '\0' ||
	    memcmp(name + 1u, expected, expected_length) != 0)
		return 0;
	for (size_t index = 1u + expected_length;
	     index < name_length; index++)
		if (name[index] != '\0')
			return 0;
	return 1;
}

static int32_t attach_agent_service(
	arm32_linux_impl_t *impl, arm32_fd_t *listener)
{
	if (!impl->local_service_exchange || impl->agent_service_endpoint)
		return 0;
	if (!is_agent_service_name(
		    listener->socket_name, listener->socket_name_length)) {
		if (conagent_trace_enabled(impl))
			fprintf(
				stderr,
				"[arm32-net] local listener did not match conagent endpoint; "
				"name_bytes=%u\n",
				listener->socket_name_length);
		return 0;
	}
	if (listener->socket_pending_size >= ARM32_SOCKET_BACKLOG_CAPACITY)
		return -L_EAGAIN;
	arm32_local_stream_pair_t *pair =
		(arm32_local_stream_pair_t *)calloc(1, sizeof(*pair));
	if (!pair)
		return -L_ENOMEM;
	for (uint8_t side = 0; side < 2u; side++) {
		pair->endpoints[side].pair = pair;
		pair->endpoints[side].references = 1u;
		pair->endpoints[side].status_flags = 2u;
		pair->endpoints[side].side = side;
	}
	arm32_local_stream_endpoint_t *service = &pair->endpoints[0];
	arm32_local_stream_endpoint_t *server = &pair->endpoints[1];
	size_t service_capacity = local_service_buffer_capacity(
		impl->local_service_response_capacity);
	if (service_capacity > ARM32_SOCKET_BUFFER_CAPACITY &&
	    local_stream_buffer_expand(
		    &pair->incoming[server->side], service_capacity) != 0) {
		release_local_stream(service);
		release_local_stream(server);
		return -L_ENOMEM;
	}
	if (impl->service_calls) {
		/* Keep the listener active; accept/poll retries the greeting once
		 * the old connection's host request has finished. */
		release_local_stream(service);
		release_local_stream(server);
		return 0;
	}
	uint8_t *greeting = NULL;
	size_t greeting_bytes = 0;
	int exchange_result = impl->local_service_exchange(
		impl->local_service_user, NULL, 0,
		&greeting, &greeting_bytes);
	if (exchange_result != 0 ||
	    greeting_bytes > impl->local_service_response_capacity ||
	    greeting_bytes >
	        local_stream_buffer_capacity(&pair->incoming[server->side]) ||
	    (greeting_bytes && !greeting)) {
		free(greeting);
		release_local_stream(service);
		release_local_stream(server);
		return -L_EIO;
	}
	(void)local_stream_buffer_write(
		&pair->incoming[server->side], greeting, greeting_bytes);
	free(greeting);
	uint32_t tail =
		(listener->socket_pending_head + listener->socket_pending_size) %
		ARM32_SOCKET_BACKLOG_CAPACITY;
	listener->socket_pending[tail] = server;
	listener->socket_pending_size++;
	impl->agent_service_endpoint = service;
	signal_io_state_mask(impl, ARM32_IO_MASK_BIT(FD_LOCAL_SOCKET));
	if (conagent_trace_enabled(impl))
		fprintf(
			stderr,
			"[arm32-net] attached Spike 2 conagent peer; greeting_bytes=%zu\n",
			greeting_bytes);
	return 0;
}

static int listener_ready(arm32_linux_impl_t *impl, arm32_fd_t *listener)
{
	if (!listener->socket_pending_size)
		return 0;
	arm32_local_stream_endpoint_t *pending =
		listener->socket_pending[listener->socket_pending_head];
	if (!impl->agent_service_endpoint || !pending ||
	    pending->pair != impl->agent_service_endpoint->pair || !impl->dispatch_thread)
		return 1;
	uint32_t owner_before = impl->agent_startup.owner_tid;
	int ready = arm32_agent_ready(
		&impl->agent_startup, impl->dispatch_thread->tid,
		guest_monotonic_ms(impl));
	if (impl->boot_profile && owner_before) {
		if (!ready)
			impl->boot_profile->agent_defer_count++;
		else if (!impl->agent_startup.owner_tid)
			impl->boot_profile->agent_defer_timeout++;
	}
	return ready;
}

static int32_t sys_listen(arm32_linux_impl_t *impl, int fd)
{
	if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
	    impl->fds[fd].type != FD_LOCAL_SOCKET)
		return -L_EBADF;
	if (!impl->fds[fd].socket_bound)
		return -L_EINVAL;
	impl->fds[fd].socket_listening = 1;
	int had_peer = impl->agent_service_endpoint != NULL;
	int32_t result = attach_agent_service(impl, &impl->fds[fd]);
	if (!had_peer && impl->agent_service_endpoint && impl->dispatch_thread)
		impl->agent_startup = (arm32_agent_startup_t){
			.owner_tid = impl->dispatch_thread->tid};
	if (result != 0)
		impl->fds[fd].socket_listening = 0;
	if (conagent_trace_enabled(impl))
		fprintf(
			stderr,
			"[arm32-net] listen fd=%d result=%d pending=%u\n",
			fd, result, impl->fds[fd].socket_pending_size);
	return result;
}

static int32_t wait_for_listener(arm32_linux_impl_t *impl, int fd)
{
	for (;;) {
		arm32_io_snapshot_t observed_io = snapshot_io_generations(impl);
		if (fd < 0 || fd >= ARM32_LINUX_FD_MAX ||
		    impl->fds[fd].type != FD_LOCAL_SOCKET)
			return -L_EBADF;
		arm32_fd_t *listener = &impl->fds[fd];
		if (!listener->socket_listening)
			return -L_EINVAL;
		int32_t result = attach_agent_service(impl, listener);
		if (result != 0)
			return result;
		if (listener_ready(impl, listener))
			return 0;
		if (listener->flags & ARM32_O_NONBLOCK)
			return -L_EAGAIN;
		if (!impl->dispatch_thread)
			return -L_EAGAIN;
		int watch_agent_startup =
			listener->socket_pending_size != 0 &&
			impl->agent_startup.owner_tid != 0 &&
			impl->agent_startup.deadline_ms != 0;
		if (wait_for_io_event(
		        impl, ARM32_LINUX_THREAD_WAIT_POLL,
		        ARM32_IO_MASK_BIT(FD_LOCAL_SOCKET), &observed_io, 0, 0,
		        watch_agent_startup))
			return -L_EINTR;
	}
}

static int32_t write_accepted_socket_name(
	arm32_linux_impl_t *impl, uint32_t address, uint32_t length_address)
{
	if (!address)
		return 0;
	if (!length_address)
		return -L_EFAULT;
	uint32_t capacity = 0;
	if (guest_read(
	        impl, length_address, &capacity, sizeof(capacity)) != 0)
		return -L_EFAULT;
	uint16_t family = ARM32_AF_UNIX;
	uint32_t copied = capacity < sizeof(family)
		? capacity : (uint32_t)sizeof(family);
	if (copied && guest_write(impl, address, &family, copied) != 0)
		return -L_EFAULT;
	uint32_t total = sizeof(family);
	return guest_write(
		impl, length_address, &total, sizeof(total)) == 0
		? 0 : -L_EFAULT;
}

static int32_t sys_accept(
	arm32_linux_impl_t *impl, int fd,
	uint32_t address, uint32_t length_address)
{
	int32_t result = wait_for_listener(impl, fd);
	if (result != 0)
		return result;
	arm32_fd_t *listener = &impl->fds[fd];
	arm32_local_stream_endpoint_t *endpoint =
		listener->socket_pending[listener->socket_pending_head];
	if (!endpoint)
		return -L_EIO;
	result = write_accepted_socket_name(impl, address, length_address);
	if (result != 0)
		return result;
	int accepted_fd = allocate_fd(impl);
	if (accepted_fd < 0)
		return -L_EMFILE;
	listener->socket_pending[listener->socket_pending_head] = NULL;
	listener->socket_pending_head =
		(listener->socket_pending_head + 1u) %
		ARM32_SOCKET_BACKLOG_CAPACITY;
	listener->socket_pending_size--;
	if (impl->agent_service_endpoint && endpoint->pair == impl->agent_service_endpoint->pair) {
		impl->agent_startup = (arm32_agent_startup_t){0};
		signal_io_state_mask(impl, ARM32_IO_MASK_BIT(FD_LOCAL_SOCKET));
	}
	arm32_fd_t *accepted = &impl->fds[accepted_fd];
	accepted->type = FD_LOCAL_STREAM;
	accepted->flags = endpoint->status_flags;
	accepted->inode = inode_for_path("socket:[local]");
	accepted->mode = 0140666u;
	accepted->local_stream = endpoint;
	copy_text(
		accepted->guest_path, sizeof(accepted->guest_path),
		"socket:[local]");
	if (conagent_trace_enabled(impl))
		fprintf(
			stderr,
			"[arm32-net] accept listener_fd=%d accepted_fd=%d pending=%u\n",
			fd, accepted_fd, listener->socket_pending_size);
	return accepted_fd;
}

static int32_t sys_socketpair(
	arm32_linux_impl_t *impl, uint32_t domain, uint32_t type,
	uint32_t protocol, uint32_t result_address)
{
	if (domain != ARM32_AF_UNIX)
		return -L_EAFNOSUPPORT;
	if ((type & ARM32_SOCK_TYPE_MASK) != ARM32_SOCK_STREAM)
		return -L_ESOCKTNOSUPPORT;
	const uint32_t accepted = ARM32_SOCK_STREAM |
		ARM32_SOCK_NONBLOCK | ARM32_SOCK_CLOEXEC;
	if (type & ~accepted)
		return -L_EINVAL;
	if (protocol != 0)
		return -L_EPROTONOSUPPORT;

	/* Validate the complete guest result pair before allocating descriptors.
	 * Rewriting the original bytes is intentionally side-effect-free and proves
	 * that the syscall can commit its two-int result atomically. */
	int32_t original_pair[2];
	if (guest_read(
	        impl, result_address, original_pair,
	        sizeof(original_pair)) != 0 ||
	    guest_write(
	        impl, result_address, original_pair,
	        sizeof(original_pair)) != 0)
		return -L_EFAULT;

	int first_fd = allocate_fd(impl);
	if (first_fd < 0)
		return -L_EMFILE;
	int second_fd = -1;
	for (int candidate = 3; candidate < ARM32_LINUX_FD_MAX; candidate++) {
		if (candidate != first_fd && impl->fds[candidate].type == FD_UNUSED) {
			second_fd = candidate;
			break;
		}
	}
	if (second_fd < 0)
		return -L_EMFILE;

	arm32_local_stream_pair_t *pair =
		(arm32_local_stream_pair_t *)calloc(1, sizeof(*pair));
	if (!pair)
		return -L_ENOMEM;
	for (uint8_t side = 0; side < 2; side++) {
		pair->endpoints[side].pair = pair;
		pair->endpoints[side].references = 1;
		pair->endpoints[side].status_flags =
			2u | (type & ARM32_SOCK_NONBLOCK);
		pair->endpoints[side].side = side;
	}

	const int descriptors[2] = { first_fd, second_fd };
	for (uint8_t side = 0; side < 2; side++) {
		arm32_fd_t *descriptor = &impl->fds[descriptors[side]];
		descriptor->type = FD_LOCAL_STREAM;
		descriptor->flags = pair->endpoints[side].status_flags;
		descriptor->descriptor_flags =
			(type & ARM32_SOCK_CLOEXEC) ? 1u : 0u;
		descriptor->inode = inode_for_path("socket:[local]");
		descriptor->mode = 0140666u;
		descriptor->local_stream = &pair->endpoints[side];
		copy_text(
			descriptor->guest_path, sizeof(descriptor->guest_path),
			"socket:[local]");
	}
	int32_t result_pair[2] = { first_fd, second_fd };
	if (guest_write(
	        impl, result_address, result_pair,
	        sizeof(result_pair)) != 0) {
		release_local_stream(impl->fds[first_fd].local_stream);
		release_local_stream(impl->fds[second_fd].local_stream);
		memset(&impl->fds[first_fd], 0, sizeof(impl->fds[first_fd]));
		memset(&impl->fds[second_fd], 0, sizeof(impl->fds[second_fd]));
		return -L_EFAULT;
	}
	if (fs_trace_enabled())
		fprintf(stderr,
		        "[arm32-net] in-memory socketpair type=0x%x -> %d,%d\n",
		        type, first_fd, second_fd);
	return 0;
}

/* pipe(2)/pipe2(2). Reuses the in-memory local-stream pair (as socketpair does):
 * a pipe is that pair used one-directionally — the guest writes fd[1] and reads
 * fd[0]. Static ARMv5 libc sets pipes up during early init; ARMv7
 * spike2 reaches the same machinery through socketpair. */
static int32_t sys_pipe2(
	arm32_linux_impl_t *impl, uint32_t result_address, uint32_t flags)
{
	if (flags & ~(ARM32_O_NONBLOCK | ARM32_O_CLOEXEC))
		return -L_EINVAL;

	int32_t original_pair[2];
	if (guest_read(
	        impl, result_address, original_pair, sizeof(original_pair)) != 0 ||
	    guest_write(
	        impl, result_address, original_pair, sizeof(original_pair)) != 0)
		return -L_EFAULT;

	int read_fd = allocate_fd(impl);
	if (read_fd < 0)
		return -L_EMFILE;
	int write_fd = -1;
	for (int candidate = 3; candidate < ARM32_LINUX_FD_MAX; candidate++) {
		if (candidate != read_fd && impl->fds[candidate].type == FD_UNUSED) {
			write_fd = candidate;
			break;
		}
	}
	if (write_fd < 0)
		return -L_EMFILE;

	arm32_local_stream_pair_t *pair =
		(arm32_local_stream_pair_t *)calloc(1, sizeof(*pair));
	if (!pair)
		return -L_ENOMEM;
	for (uint8_t side = 0; side < 2; side++) {
		pair->endpoints[side].pair = pair;
		pair->endpoints[side].references = 1;
		pair->endpoints[side].status_flags =
			(uint32_t)side | (flags & ARM32_O_NONBLOCK);
		pair->endpoints[side].side = side;
	}

	/* side 0 = read end (fd[0]), side 1 = write end (fd[1]). */
	const int descriptors[2] = { read_fd, write_fd };
	for (uint8_t side = 0; side < 2; side++) {
		arm32_fd_t *descriptor = &impl->fds[descriptors[side]];
		descriptor->type = FD_LOCAL_STREAM;
		descriptor->flags = pair->endpoints[side].status_flags;
		descriptor->descriptor_flags =
			(flags & ARM32_O_CLOEXEC) ? 1u : 0u;
		descriptor->inode = inode_for_path("pipe:[local]");
		descriptor->mode = 0010666u;
		descriptor->local_stream = &pair->endpoints[side];
		copy_text(
			descriptor->guest_path, sizeof(descriptor->guest_path),
			"pipe:[local]");
	}
	int32_t result_pair[2] = { read_fd, write_fd };
	if (guest_write(
	        impl, result_address, result_pair, sizeof(result_pair)) != 0) {
		release_local_stream(impl->fds[read_fd].local_stream);
		release_local_stream(impl->fds[write_fd].local_stream);
		memset(&impl->fds[read_fd], 0, sizeof(impl->fds[read_fd]));
		memset(&impl->fds[write_fd], 0, sizeof(impl->fds[write_fd]));
		return -L_EFAULT;
	}
	if (fs_trace_enabled())
		fprintf(stderr, "[arm32-net] in-memory pipe2 flags=0x%x -> %d,%d\n",
		        flags, read_fd, write_fd);
	return 0;
}

static uint16_t poll_descriptor(
	arm32_linux_impl_t *impl, int fd, uint16_t requested)
{
	if (fd < 0)
		return 0;
	if (fd >= ARM32_LINUX_FD_MAX || impl->fds[fd].type == FD_UNUSED)
		return ARM32_POLLNVAL;
	uint16_t available = 0;
	switch (impl->fds[fd].type) {
	case FD_HOST_FILE:
	case FD_NULL:
	case FD_ZERO:
	case FD_RANDOM:
		available = ARM32_POLLIN | ARM32_POLLOUT;
		break;
	case FD_STDIN:
		available = ARM32_POLLIN;
		break;
	case FD_STDOUT:
	case FD_STDERR:
	case FD_SPIKE2_SPI:
	case FD_SPIKE2_I2C:
	case FD_KIKI_PCM:
	case FD_KIKI_PCM_CABINET:
		available = ARM32_POLLOUT;
		break;
	case FD_KIKI_VIDEO:
		available = ARM32_POLLOUT;
		if (impl->fds[fd].gl_response &&
		    impl->fds[fd].gl_response_offset <
		        impl->fds[fd].gl_response_length)
			available |= ARM32_POLLIN;
		break;
	case FD_KIKI_GL:
		if (impl->fds[fd].gl_exchange)
			break;
		if (impl->fds[fd].gl_response &&
		    impl->fds[fd].gl_response_offset <
		        impl->fds[fd].gl_response_length)
			available = ARM32_POLLIN;
		else
			available = ARM32_POLLOUT;
		break;
	case FD_PROC_TEXT:
	case FD_GPIO_SYSFS:
		available = ARM32_POLLOUT;
		if (impl->fds[fd].gl_response &&
		    impl->fds[fd].gl_response_offset <
		        impl->fds[fd].gl_response_length)
			available |= ARM32_POLLIN;
		break;
	case FD_SPIKE2_UART:
		available = ARM32_POLLOUT;
		host_mutex_lock(&impl->uart_lock);
		if (spike2_uart_pending(impl->spike2_uart) != 0)
			available |= ARM32_POLLIN;
		host_mutex_unlock(&impl->uart_lock);
		break;
	case FD_EVENTFD: {
		arm32_eventfd_t *event = impl->fds[fd].eventfd;
		if (!event || !event->active)
			return ARM32_POLLNVAL;
		if (event->counter != 0)
			available |= ARM32_POLLIN;
		if (event->counter < UINT64_MAX - UINT64_C(1))
			available |= ARM32_POLLOUT;
		break;
	}
	case FD_LOCAL_SOCKET:
		if (impl->fds[fd].socket_listening) {
			if (!impl->fds[fd].socket_pending_size)
				(void)attach_agent_service(impl, &impl->fds[fd]);
			if (listener_ready(impl, &impl->fds[fd]))
				available |= ARM32_POLLIN;
		}
		available |= ARM32_POLLOUT;
		break;
	case FD_HTTP_STREAM:
		if (!impl->fds[fd].http_response_ready ||
		    (impl->fds[fd].socket_shutdown & 2u))
			available |= ARM32_POLLOUT;
		if ((impl->fds[fd].socket_shutdown & 1u) ||
		    ((impl->fds[fd].socket_shutdown & 2u) &&
		     !impl->fds[fd].http_exchange_token))
			available |= ARM32_POLLIN;
		if (impl->fds[fd].http_response_ready &&
		    impl->fds[fd].http_response_offset <
		        impl->fds[fd].http_response_length)
			available |= ARM32_POLLIN;
		return (requested & available) |
			(impl->fds[fd].http_response_ready &&
			 impl->fds[fd].http_response_offset >=
			     impl->fds[fd].http_response_length
				? ARM32_POLLHUP : 0u);
	case FD_LOCAL_STREAM: {
		arm32_local_stream_endpoint_t *endpoint =
			impl->fds[fd].local_stream;
		if (!endpoint || !endpoint->pair || !endpoint->references)
			return ARM32_POLLNVAL;
		arm32_local_stream_pair_t *pair = endpoint->pair;
		arm32_local_stream_endpoint_t *peer =
			&pair->endpoints[1u - endpoint->side];
		arm32_local_stream_buffer_t *incoming =
			&pair->incoming[endpoint->side];
		arm32_local_stream_buffer_t *outgoing =
			&pair->incoming[1u - endpoint->side];
		uint32_t access = endpoint->status_flags & 3u;
		if (access != 1u && (incoming->size || !peer->references ||
		                    (endpoint->shutdown & 1u) || (peer->shutdown & 2u)))
			available |= ARM32_POLLIN;
		if (access != 0u &&
		    ((endpoint->shutdown & 2u) || (peer->shutdown & 1u)))
			available |= ARM32_POLLOUT; /* a write completes immediately with EPIPE */
		if (access != 0u && peer->references && !(peer->shutdown & 1u)) {
			if (peer == impl->agent_service_endpoint) {
				if (local_stream_buffer_capacity(incoming) -
				        incoming->size >=
				    impl->local_service_response_capacity)
					available |= ARM32_POLLOUT;
			} else if (outgoing->size <
			           local_stream_buffer_capacity(outgoing)) {
				available |= ARM32_POLLOUT;
			}
		}
		return (requested & available) |
			(!peer->references ||
			 (((endpoint->shutdown & 1u) || (peer->shutdown & 2u)) &&
			  ((endpoint->shutdown & 2u) || (peer->shutdown & 1u)))
				? ARM32_POLLHUP : 0u);
	}
	case FD_NETLINK_ROUTE:
		available = 0;
		if (impl->fds[fd].gl_response &&
		    impl->fds[fd].gl_response_offset <
		        impl->fds[fd].gl_response_length)
			available |= ARM32_POLLIN;
		else
			available |= ARM32_POLLOUT;
		break;
	case FD_INET_DGRAM:
		available = ARM32_POLLOUT;
		break;
	default:
		break;
	}
	return requested & available;
}

static int32_t scan_pollfds(
	arm32_linux_impl_t *impl, uint32_t address, uint32_t count,
	int *agent_startup_deferred, uint32_t *wait_mask_out, int first_pass)
{
	if (agent_startup_deferred)
		*agent_startup_deferred = 0;
	uint32_t wait_mask = 0u;
	int32_t ready = 0;
	for (uint32_t index = 0; index < count; index++) {
		uint64_t entry_address = (uint64_t)address + (uint64_t)index * 8u;
		if (entry_address + 8u > (uint64_t)UINT32_MAX + 1u)
			return -L_EFAULT;
		uint8_t entry[8];
		if (guest_read(impl, (uint32_t)entry_address, entry, sizeof(entry)) != 0)
			return -L_EFAULT;
		int32_t fd;
		uint16_t requested;
		uint16_t existing_revents;
		memcpy(&fd, entry, sizeof(fd));
		memcpy(&requested, entry + 4, sizeof(requested));
		memcpy(&existing_revents, entry + 6, sizeof(existing_revents));
		if (fd >= 0 && fd < ARM32_LINUX_FD_MAX &&
		    impl->fds[fd].type != FD_UNUSED)
			wait_mask |= ARM32_IO_MASK_BIT(impl->fds[fd].type);
		uint16_t revents = poll_descriptor(impl, fd, requested);
		if (agent_startup_deferred && (requested & ARM32_POLLIN) &&
		    !(revents & ARM32_POLLIN) &&
		    fd >= 0 && fd < ARM32_LINUX_FD_MAX &&
		    impl->fds[fd].type == FD_LOCAL_SOCKET &&
		    impl->fds[fd].socket_listening &&
		    impl->fds[fd].socket_pending_size != 0 &&
		    impl->agent_startup.owner_tid != 0 &&
		    impl->agent_startup.deadline_ms != 0)
			*agent_startup_deferred = 1;
		if ((first_pass || existing_revents != revents) &&
		    guest_write(
		        impl, (uint32_t)entry_address + 6u,
		        &revents, sizeof(revents)) != 0)
			return -L_EFAULT;
		if (revents)
			ready++;
	}
	if (wait_mask_out)
		*wait_mask_out = wait_mask;
	return ready;
}

static int32_t sys_poll(
	arm32_linux_impl_t *impl, uint32_t address, uint32_t count,
	int32_t timeout_ms)
{
	if (count > ARM32_LINUX_FD_MAX)
		return -L_EINVAL;
	int has_deadline = timeout_ms > 0;
	uint64_t deadline = has_deadline
		? guest_monotonic_ms(impl) + (uint32_t)timeout_ms : 0;
	int first_pass = 1;
	for (;;) {
		arm32_io_snapshot_t observed_io = snapshot_io_generations(impl);
		int agent_startup_deferred = 0;
		uint32_t wait_mask = 0u;
		int32_t ready = scan_pollfds(
			impl, address, count, &agent_startup_deferred, &wait_mask,
			first_pass);
		first_pass = 0;
		if (ready != 0 || timeout_ms == 0)
			return ready;
		if (has_deadline && guest_monotonic_ms(impl) >= deadline)
			return 0;
		if (wait_for_io_event(
		        impl, ARM32_LINUX_THREAD_WAIT_POLL, wait_mask, &observed_io,
		        has_deadline, deadline, agent_startup_deferred))
			return -L_EINTR;
	}
}

static int32_t scan_fdsets(arm32_linux_impl_t *impl, uint32_t nfds,
	uint32_t readfds, uint32_t writefds, uint32_t exceptfds,
	uint8_t *out_read, uint8_t *out_write, uint8_t *out_except,
	uint32_t setbytes, int *agent_startup_deferred, uint32_t *wait_mask_out)
{
	if (agent_startup_deferred)
		*agent_startup_deferred = 0;
	uint32_t wait_mask = 0u;
	uint8_t in_read[128] = {0}, in_write[128] = {0}, in_except[128] = {0};
	if ((readfds && guest_read(impl, readfds, in_read, setbytes) != 0) ||
	    (writefds && guest_read(impl, writefds, in_write, setbytes) != 0) ||
	    (exceptfds && guest_read(impl, exceptfds, in_except, setbytes) != 0))
		return -L_EFAULT;
	memset(out_read, 0, setbytes);
	memset(out_write, 0, setbytes);
	memset(out_except, 0, setbytes);
	int32_t count = 0;
	for (uint32_t fd = 0; fd < nfds; fd++) {
		uint32_t byte = fd >> 3, bit = 1u << (fd & 7u);
		int want_read = readfds && (in_read[byte] & bit);
		int want_write = writefds && (in_write[byte] & bit);
		int want_except = exceptfds && (in_except[byte] & bit);
		if (!want_read && !want_write && !want_except)
			continue;
		if (impl->fds[fd].type != FD_UNUSED)
			wait_mask |= ARM32_IO_MASK_BIT(impl->fds[fd].type);
		uint16_t requested = (uint16_t)((want_read ? ARM32_POLLIN : 0) |
		                                (want_write ? ARM32_POLLOUT : 0));
		uint16_t available = poll_descriptor(impl, (int)fd, requested);
		if (available & ARM32_POLLNVAL)
			return -L_EBADF;
		if (agent_startup_deferred && want_read &&
		    !(available & ARM32_POLLIN) &&
		    impl->fds[fd].type == FD_LOCAL_SOCKET &&
		    impl->fds[fd].socket_listening &&
		    impl->fds[fd].socket_pending_size != 0 &&
		    impl->agent_startup.owner_tid != 0 &&
		    impl->agent_startup.deadline_ms != 0)
			*agent_startup_deferred = 1;
		int descriptor_ready = 0;
		if (want_read && (available & ARM32_POLLIN)) {
			out_read[byte] |= bit;
			descriptor_ready = 1;
		}
		if (want_write && (available & ARM32_POLLOUT)) {
			out_write[byte] |= bit;
			descriptor_ready = 1;
		}
		if (descriptor_ready)
			count++;
	}
	if (wait_mask_out)
		*wait_mask_out = wait_mask;
	return count;
}

/* select(2) / _newselect. Reuses poll_descriptor + the same cooperative wait
 * loop as sys_poll, translating between fd_sets and readiness masks. Static ARM32
 * and Spike 2 both use select in observed game paths. */
static int32_t sys_select(arm32_linux_impl_t *impl, uint32_t nfds,
	uint32_t readfds, uint32_t writefds, uint32_t exceptfds,
	uint32_t timeout_address)
{
	if (nfds > ARM32_LINUX_FD_MAX)
		nfds = ARM32_LINUX_FD_MAX;
	uint32_t setbytes = (nfds + 7u) >> 3;
	if (setbytes > 128u)
		setbytes = 128u;
	int32_t timeout_ms = -1;
	if (timeout_address) {
		int32_t timeval[2];
		if (guest_read(impl, timeout_address, timeval, sizeof(timeval)) != 0)
			return -L_EFAULT;
		if (timeval[0] < 0 || timeval[1] < 0)
			return -L_EINVAL;
		uint64_t milliseconds = (uint64_t)(uint32_t)timeval[0] * 1000u +
			((uint32_t)timeval[1] + 999u) / 1000u;
		timeout_ms = milliseconds > INT32_MAX ? INT32_MAX : (int32_t)milliseconds;
	}
	int has_deadline = timeout_ms > 0;
	uint64_t deadline = has_deadline ? guest_monotonic_ms(impl) + (uint32_t)timeout_ms : 0;
	uint8_t out_read[128], out_write[128], out_except[128];
	for (;;) {
		arm32_io_snapshot_t observed_io = snapshot_io_generations(impl);
		int agent_startup_deferred = 0;
		uint32_t wait_mask = 0u;
		int32_t ready = scan_fdsets(impl, nfds, readfds, writefds, exceptfds,
			out_read, out_write, out_except, setbytes,
			&agent_startup_deferred, &wait_mask);
		if (ready < 0)
			return ready;
		int expired = timeout_ms == 0 ||
			(has_deadline && guest_monotonic_ms(impl) >= deadline);
		if (ready || expired) {
			if ((readfds && guest_write(impl, readfds, out_read, setbytes) != 0) ||
			    (writefds && guest_write(impl, writefds, out_write, setbytes) != 0) ||
			    (exceptfds && guest_write(impl, exceptfds, out_except, setbytes) != 0))
				return -L_EFAULT;
			if (timeout_address) {
				uint64_t timeout_now = guest_monotonic_ms(impl);
				uint64_t remaining_ms = has_deadline &&
					timeout_now < deadline ? deadline - timeout_now : 0u;
				int32_t timeval[2] = {
					(int32_t)(remaining_ms / 1000u),
					(int32_t)((remaining_ms % 1000u) * 1000u),
				};
				if (guest_write(impl, timeout_address, timeval,
				                sizeof(timeval)) != 0)
					return -L_EFAULT;
			}
			return ready;
		}
		if (wait_for_io_event(
		        impl, ARM32_LINUX_THREAD_WAIT_POLL, wait_mask, &observed_io,
		        has_deadline, deadline, agent_startup_deferred))
			return -L_EINTR;
	}
}

static int32_t sys_ppoll(
	arm32_linux_impl_t *impl, uint32_t address, uint32_t count,
	uint32_t timeout_address, uint32_t signal_mask_address,
	uint32_t signal_set_size)
{
	if (count > ARM32_LINUX_FD_MAX)
		return -L_EINVAL;
	/* ARM EABI exposes the kernel's eight-byte signal set here. The bounded
	 * runtime does not deliver asynchronous guest signals, but still validates
	 * a supplied mask before treating it as an inert temporary mask. */
	if (signal_mask_address) {
		uint64_t signal_mask;
		if (signal_set_size != sizeof(signal_mask))
			return -L_EINVAL;
		if (guest_read(
		        impl, signal_mask_address, &signal_mask,
		        sizeof(signal_mask)) != 0)
			return -L_EFAULT;
	}

	int32_t timeout_ms = -1;
	if (timeout_address) {
		int32_t timeout[2];
		if (guest_read(
		        impl, timeout_address, timeout,
		        sizeof(timeout)) != 0)
			return -L_EFAULT;
		if (timeout[0] < 0 || timeout[1] < 0 ||
		    timeout[1] >= 1000000000)
			return -L_EINVAL;
		uint64_t milliseconds = (uint64_t)(uint32_t)timeout[0] * 1000u +
			((uint32_t)timeout[1] + 999999u) / 1000000u;
		timeout_ms = milliseconds > INT32_MAX
			? INT32_MAX : (int32_t)milliseconds;
	}
	return sys_poll(impl, address, count, timeout_ms);
}

static int32_t sys_readlink(arm32_linux_impl_t *impl, uint32_t path_address,
	                        uint32_t destination, uint32_t capacity)
{
	char raw[ARM32_LINUX_PATH_MAX], guest[ARM32_LINUX_PATH_MAX];
	if (guest_cstr(impl, path_address, raw, sizeof(raw)) != 0)
		return -L_EFAULT;
	if (normalize_guest_path(impl, raw, guest, sizeof(guest)) != 0)
		return -L_ENAMETOOLONG;
	const char *target = impl->executable;
	char link_target[ARM32_LINUX_PATH_MAX];
	size_t length = strlen(impl->executable);
	if (strcmp(guest, "/proc/self/exe") != 0) {
		if (guest_vfs_readlink(
		        &impl->vfs, guest, link_target,
		        sizeof(link_target), &length) != 0)
			return linux_host_error();
		target = link_target;
	}
	if (length > capacity) length = capacity;
	return guest_write(impl, destination, target, length) == 0
		? (int32_t)length : -L_EFAULT;
}

static int32_t sys_getcwd(
	arm32_linux_impl_t *impl, uint32_t destination, uint32_t capacity)
{
	if (!capacity)
		return -L_EINVAL;
	size_t length = strlen(impl->vfs.cwd) + 1u;
	if (length > capacity)
		return -L_ERANGE;
	return guest_write(impl, destination, impl->vfs.cwd, length) == 0
		? (int32_t)length : -L_EFAULT;
}

static int32_t sys_chdir(arm32_linux_impl_t *impl, uint32_t path_address)
{
	char raw[ARM32_LINUX_PATH_MAX], guest[ARM32_LINUX_PATH_MAX];
	char host[ARM32_LINUX_PATH_MAX];
	host_metadata_t metadata;
	if (guest_cstr(impl, path_address, raw, sizeof(raw)) != 0)
		return -L_EFAULT;
	if (normalize_guest_path(impl, raw, guest, sizeof(guest)) != 0)
		return -L_ENAMETOOLONG;
	if (is_virtual_directory_path(guest)) {
		copy_text(impl->vfs.cwd, sizeof(impl->vfs.cwd), guest);
		return 0;
	}
	if (resolve_existing(
	        impl, guest, host, sizeof(host), &metadata, NULL) != 0) {
		if (fs_trace_enabled())
			fprintf(stderr, "[arm32-fs] chdir raw=%s guest=%s -> -ENOENT cwd=%s\n",
			        raw, guest, impl->vfs.cwd);
		return -L_ENOENT;
	}
	if (!metadata.is_directory)
		return -L_ENOTDIR;
	copy_text(impl->vfs.cwd, sizeof(impl->vfs.cwd), guest);
	if (fs_trace_enabled())
		fprintf(stderr, "[arm32-fs] chdir raw=%s guest=%s host=%s -> 0\n",
		        raw, guest, host);
	return 0;
}

/* ARM architected generic-timer frequency presented to the guest. Real Spike 2
 * (i.MX6/Cortex-A9) has no CP15 architected timer, so library probes of it
 * (CNTVCT/CNTFRQ) trap as invalid instructions on the A9 model we run. We
 * emulate a self-consistent virtual counter derived from the host monotonic
 * clock and scaled by this frequency; CNTFRQ reports the same value, so any
 * guest elapsed = (cnt2 - cnt1) / freq computation stays time-correct. */
#define ARM32_ARCH_TIMER_HZ UINT64_C(24000000)

/* Validate an ARM GPR index from an instruction's Rt/Rt2 field.
 * r13/r14 alias SP/LR. r15 (PC) as a timer target is
 * unpredictable, so reject it and let the access fault. */
static int arm32_reg_id_for_index(unsigned index)
{
	if (index <= 14) return (int)index;
	return -1;
}

static uint64_t arm32_arch_timer_count(
	const arm32_linux_impl_t *impl)
{
	uint64_t ns = guest_monotonic_nanoseconds(impl);
	uint64_t sec = ns / UINT64_C(1000000000);
	uint64_t frac_ns = ns % UINT64_C(1000000000);
	/* Split to keep the multiply well inside 64 bits. */
	return sec * ARM32_ARCH_TIMER_HZ +
	       frac_ns * ARM32_ARCH_TIMER_HZ / UINT64_C(1000000000);
}

static bool on_invalid_instruction(
	kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
	(void)event;
	arm32_linux_thread_t *thread = (arm32_linux_thread_t *)user;
	arm32_linux_impl_t *impl = thread ? thread->process : NULL;
	uint32_t pc = 0, instruction = 0;
	if (!impl || kiki_cpu_read_register(cpu, (kiki_cpu_register_t){KIKI_CPU_PC, 0}, &pc, sizeof(pc)) != KIKI_CPU_OK ||
	    kiki_cpu_read_memory(cpu, pc, &instruction, sizeof(instruction)) != KIKI_CPU_OK)
		return false;

	/* mrc p15,0,r0,c9,c13,0 (PMCCNTR), sampled by OpenSSL for entropy. */
	if (instruction == 0xee190f1du) {
		host_mutex_lock(&impl->state_lock);
		impl->fake_cycle_counter += 100003u;
		uint32_t counter = impl->fake_cycle_counter;
		host_mutex_unlock(&impl->state_lock);
		kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 0}, &counter, sizeof(counter));
		pc += 4;
		kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_PC, 0}, &pc, sizeof(pc));
		return true;
	}

	/* ARM architected generic-timer count reads. Register fields are decoded so
	 * any Rt/Rt2 allocation the compiler picked is honoured.
	 *   mrrc p15,1,Rt,Rt2,c14  (CNTVCT, virtual count)  -> 0x0c500f1e masked
	 *   mrrc p15,0,Rt,Rt2,c14  (CNTPCT, physical count) -> 0x0c500f0e masked */
	if ((instruction & 0x0ff00fffu) == 0x0c500f1eu ||
	    (instruction & 0x0ff00fffu) == 0x0c500f0eu) {
		int rt = arm32_reg_id_for_index((instruction >> 12) & 0xfu);
		int rt2 = arm32_reg_id_for_index((instruction >> 16) & 0xfu);
		if (rt < 0 || rt2 < 0)
			return false;
		uint64_t count = arm32_arch_timer_count(impl);
		uint32_t lo = (uint32_t)count;
		uint32_t hi = (uint32_t)(count >> 32);
		kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, (uint32_t)rt}, &lo, sizeof(lo));
		kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, (uint32_t)rt2}, &hi, sizeof(hi));
		pc += 4;
		kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_PC, 0}, &pc, sizeof(pc));
		return true;
	}

	/* mrc p15,0,Rt,c14,c0,0 (CNTFRQ): report the presented timer frequency. */
	if ((instruction & 0x0fff0fffu) == 0x0e1e0f10u) {
		int rt = arm32_reg_id_for_index((instruction >> 12) & 0xfu);
		if (rt < 0)
			return false;
		uint32_t freq = (uint32_t)ARM32_ARCH_TIMER_HZ;
		kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, (uint32_t)rt}, &freq, sizeof(freq));
		pc += 4;
		kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_PC, 0}, &pc, sizeof(pc));
		return true;
	}

	return false;
}

static const kiki_cpu_register_t debug_guest_call_general_registers[] = {
	{KIKI_CPU_GPR, 0}, {KIKI_CPU_GPR, 1}, {KIKI_CPU_GPR, 2},
	{KIKI_CPU_GPR, 3}, {KIKI_CPU_GPR, 12}, {KIKI_CPU_GPR, 14},
};

static const kiki_cpu_register_t debug_guest_call_vfp_registers[] = {
	{KIKI_CPU_VECTOR64, 0}, {KIKI_CPU_VECTOR64, 1}, {KIKI_CPU_VECTOR64, 2}, {KIKI_CPU_VECTOR64, 3},
	{KIKI_CPU_VECTOR64, 4}, {KIKI_CPU_VECTOR64, 5}, {KIKI_CPU_VECTOR64, 6}, {KIKI_CPU_VECTOR64, 7},
	{KIKI_CPU_VECTOR64, 8}, {KIKI_CPU_VECTOR64, 9}, {KIKI_CPU_VECTOR64, 10}, {KIKI_CPU_VECTOR64, 11},
	{KIKI_CPU_VECTOR64, 12}, {KIKI_CPU_VECTOR64, 13}, {KIKI_CPU_VECTOR64, 14}, {KIKI_CPU_VECTOR64, 15},
	{KIKI_CPU_VECTOR64, 16}, {KIKI_CPU_VECTOR64, 17}, {KIKI_CPU_VECTOR64, 18}, {KIKI_CPU_VECTOR64, 19},
	{KIKI_CPU_VECTOR64, 20}, {KIKI_CPU_VECTOR64, 21}, {KIKI_CPU_VECTOR64, 22}, {KIKI_CPU_VECTOR64, 23},
	{KIKI_CPU_VECTOR64, 24}, {KIKI_CPU_VECTOR64, 25}, {KIKI_CPU_VECTOR64, 26}, {KIKI_CPU_VECTOR64, 27},
	{KIKI_CPU_VECTOR64, 28}, {KIKI_CPU_VECTOR64, 29}, {KIKI_CPU_VECTOR64, 30}, {KIKI_CPU_VECTOR64, 31},
};

static int save_debug_guest_call_frame(
	kiki_cpu_t *cpu, arm32_debug_guest_call_frame_t *frame)
{
	arm32_debug_guest_call_frame_t saved = {0};
	if (!cpu || !frame ||
	    kiki_cpu_read_register(
	            cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &saved.cpsr,
	            sizeof(saved.cpsr)) != KIKI_CPU_OK)
		return -1;
	for (size_t index = 0;
	     index < sizeof(debug_guest_call_general_registers) /
	             sizeof(debug_guest_call_general_registers[0]);
	     index++)
		if (kiki_cpu_read_register(
		        cpu, debug_guest_call_general_registers[index], &saved.general[index],
		        sizeof(saved.general[index])) != KIKI_CPU_OK)
			return -1;
	for (size_t index = 0;
	     index < sizeof(debug_guest_call_vfp_registers) /
	             sizeof(debug_guest_call_vfp_registers[0]);
	     index++)
		if (kiki_cpu_read_register(
		        cpu, debug_guest_call_vfp_registers[index], &saved.vfp[index],
		        sizeof(saved.vfp[index])) != KIKI_CPU_OK)
			return -1;
	if (kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_FP_STATUS, 0}, &saved.fpscr,
	        sizeof(saved.fpscr)) != KIKI_CPU_OK ||
	    kiki_cpu_read_register(
	            cpu, (kiki_cpu_register_t){KIKI_CPU_FP_ENABLE, 0}, &saved.fpexc,
	            sizeof(saved.fpexc)) != KIKI_CPU_OK)
		return -1;
	*frame = saved;
	return 0;
}

static int restore_debug_guest_call_frame(
	kiki_cpu_t *cpu, const arm32_debug_guest_call_frame_t *frame, uint32_t resume_pc)
{
	if (!cpu || !frame) return -1;
	for (size_t index = 0;
	     index < sizeof(debug_guest_call_general_registers) /
	             sizeof(debug_guest_call_general_registers[0]);
	     index++)
		if (kiki_cpu_write_register(
		        cpu, debug_guest_call_general_registers[index], &frame->general[index],
		        sizeof(frame->general[index])) != KIKI_CPU_OK)
			return -1;
	if (kiki_cpu_write_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_FP_ENABLE, 0}, &frame->fpexc,
	        sizeof(frame->fpexc)) != KIKI_CPU_OK ||
	    kiki_cpu_write_register(
	            cpu, (kiki_cpu_register_t){KIKI_CPU_FP_STATUS, 0}, &frame->fpscr,
	            sizeof(frame->fpscr)) != KIKI_CPU_OK)
		return -1;
	for (size_t index = 0;
	     index < sizeof(debug_guest_call_vfp_registers) /
	             sizeof(debug_guest_call_vfp_registers[0]);
	     index++)
		if (kiki_cpu_write_register(
		        cpu, debug_guest_call_vfp_registers[index], &frame->vfp[index],
		        sizeof(frame->vfp[index])) != KIKI_CPU_OK)
			return -1;
	/* Explicitly reselect the saved instruction boundary before restoring T
	 * and IT. A native PC write can clear T, and merely writing CPSR does not
	 * necessarily leave a translated block compiled with different IT state. */
	resume_pc &= ~UINT32_C(1);
	if (kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_PC, 0},
	        &resume_pc, sizeof(resume_pc)) != KIKI_CPU_OK ||
	    kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0},
	        &frame->cpsr, sizeof(frame->cpsr)) != KIKI_CPU_OK)
		return -1;
	return 0;
}

static bool on_debug_guest_call_boundary(
	kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
	(void)event;
	uint64_t address = event->address;
	uint32_t size = event->size;
	(void)address;
	(void)size;
	arm32_linux_thread_t *thread = (arm32_linux_thread_t *)user;
	if (!thread || !thread->process)
		return false;
	arm32_linux_impl_t *impl = thread->process;
	int injected = 0;
	int restored = 0;
	host_mutex_lock(&impl->state_lock);
	arm32_debug_guest_call_t *call = &impl->debug_guest_call;
	if (call->state == ARM32_DEBUG_GUEST_CALL_REQUESTED) {
		arm32_debug_guest_call_frame_t saved = {0};
		int register_ok = save_debug_guest_call_frame(cpu, &saved) == 0;
		if (register_ok) {
			call->saved_frame = saved;
			call->tid = thread->tid;
			call->state = ARM32_DEBUG_GUEST_CALL_IN_FLIGHT;
			uint32_t target_cpsr = saved.cpsr & ~(ARM32_CPSR_T | ARM32_CPSR_IT);
			uint32_t return_address = impl->debug_guest_call_address |
				((saved.cpsr & ARM32_CPSR_T) ? 1u : 0u);
			register_ok =
				kiki_cpu_write_register(
				        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 0}, &call->argument,
				        sizeof(call->argument)) == KIKI_CPU_OK &&
				kiki_cpu_write_register(
				        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 14}, &return_address,
				        sizeof(return_address)) == KIKI_CPU_OK &&
				kiki_cpu_write_register(
				        cpu, (kiki_cpu_register_t){KIKI_CPU_PC, 0}, &call->function_address,
				        sizeof(call->function_address)) == KIKI_CPU_OK &&
				kiki_cpu_write_register(
				        cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &target_cpsr,
				        sizeof(target_cpsr)) == KIKI_CPU_OK;
			if (register_ok) {
				injected = 1;
			} else {
				(void)restore_debug_guest_call_frame(cpu, &saved,
					impl->debug_guest_call_address);
				call->state = ARM32_DEBUG_GUEST_CALL_IDLE;
				call->tid = 0;
			}
		} else {
			call->state = ARM32_DEBUG_GUEST_CALL_IDLE;
			call->tid = 0;
		}
	} else if (call->state == ARM32_DEBUG_GUEST_CALL_IN_FLIGHT &&
	           call->tid == thread->tid) {
		int register_ok = restore_debug_guest_call_frame(
			cpu, &call->saved_frame, impl->debug_guest_call_address) == 0;
		call->state = ARM32_DEBUG_GUEST_CALL_IDLE;
		call->tid = 0;
		restored = register_ok;
	}
	host_mutex_unlock(&impl->state_lock);
	if (timer_trace_enabled())
		fprintf(stderr,
		        "[arm32-timer] debug-call boundary entered tid=%u%s%s\n",
		        thread->tid, injected ? " debug-call-injected" : "",
		        restored ? " debug-call-restored" : "");
	return false;
}

#define ARM32_RADIUM_STRING_MAX_BYTES 4096u

static int read_radium_cow_string(
	kiki_cpu_t *cpu, uint32_t object_address, uint32_t member_offset,
	char *destination, size_t capacity, uint32_t *bytes, int *truncated)
{
	if (!cpu || !object_address || !member_offset || !destination ||
	    capacity < 2u || !bytes || !truncated ||
	    (uint64_t)object_address + member_offset > UINT32_MAX)
		return -1;
	*bytes = 0;
	*truncated = 0;
	destination[0] = '\0';
	uint32_t data_address = 0;
	if (kiki_cpu_read_memory(
	        cpu, object_address + member_offset, &data_address,
	        sizeof(data_address)) != KIKI_CPU_OK || data_address < 12u)
		return -1;
	uint32_t representation[3] = {0};
	if (kiki_cpu_read_memory(cpu, data_address - 12u, representation, sizeof(representation)) != KIKI_CPU_OK)
		return -1;
	uint32_t length = representation[0];
	uint32_t string_capacity = representation[1];
	if (length > string_capacity || length > ARM32_RADIUM_STRING_MAX_BYTES)
		return -1;
	if (!length)
		return 0;
	size_t copied = length;
	if (copied >= capacity) {
		copied = capacity - 1u;
		*truncated = 1;
	}
	if ((uint64_t)data_address + copied > UINT32_MAX ||
	    kiki_cpu_read_memory(cpu, data_address, destination, copied) != KIKI_CPU_OK ||
	    memchr(destination, '\0', copied) != NULL)
		return -1;
	destination[copied] = '\0';
	if (kiki_utf8_validate_text(destination) != 0 && *truncated) {
		/* A bounded read can split the final UTF-8 code point. At most three
		 * trailing bytes need to be removed to recover a valid prefix. */
		for (uint32_t removed = 0; removed < 3u && copied; removed++) {
			destination[--copied] = '\0';
			if (kiki_utf8_validate_text(destination) == 0)
				break;
		}
	}
	if (kiki_utf8_validate_text(destination) != 0)
		return -1;
	*bytes = (uint32_t)copied;
	return 0;
}

static uint64_t splitmix64_avalanche(uint64_t value)
{
	value += UINT64_C(0x9e3779b97f4a7c15);
	value = (value ^ (value >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
	value = (value ^ (value >> 27)) * UINT64_C(0x94d049bb133111eb);
	value ^= value >> 31;
	return value ? value : 1u;
}

static uint64_t radium_element_id(
	const arm32_linux_impl_t *impl, uint32_t object_address)
{
	/* SplitMix64 gives callers a stable opaque identity without exposing the
	 * guest address. The per-runtime epoch makes the mapping non-portable. */
	uint64_t value = (uint64_t)object_address ^ impl->diagnostic_epoch_ns;
	return splitmix64_avalanche(value);
}

static bool on_radium_text_render(
	kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
	(void)event;
	uint64_t address = event->address;
	uint32_t size = event->size;
	(void)size;
	arm32_linux_thread_t *thread = (arm32_linux_thread_t *)user;
	arm32_linux_impl_t *impl = thread ? thread->process : NULL;
	if (!impl || address != impl->radium_text_render_address)
		return false;
	uint32_t object_address = 0;
	uint32_t vtable = 0;
	uint8_t render_enabled = 0;
	if (kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 0}, &object_address,
	        sizeof(object_address)) != KIKI_CPU_OK ||
	    !object_address ||
	    kiki_cpu_read_memory(cpu, object_address, &vtable, sizeof(vtable)) != KIKI_CPU_OK ||
	    vtable != impl->radium_text_vtable_address_point ||
	    (uint64_t)object_address +
	        impl->radium_text_render_enabled_offset > UINT32_MAX ||
	    kiki_cpu_read_memory(
	            cpu, object_address + impl->radium_text_render_enabled_offset, &render_enabled,
	            sizeof(render_enabled)) != KIKI_CPU_OK ||
	    !render_enabled)
		return false;

	arm32_linux_display_text_item_t observed;
	memset(&observed, 0, sizeof(observed));
	observed.element_id = radium_element_id(impl, object_address);
	observed.source = ARM32_LINUX_DISPLAY_TEXT_SOURCE_RADIUM;
	observed.flags = ARM32_LINUX_DISPLAY_TEXT_ITEM_RENDERED;
	int name_truncated = 0;
	if (read_radium_cow_string(
	        cpu, object_address, impl->radium_text_name_string_offset,
	        observed.name_utf8, sizeof(observed.name_utf8),
	        &observed.name_bytes, &name_truncated) != 0) {
		observed.name_utf8[0] = '\0';
		observed.name_bytes = 0;
	}
	if (name_truncated)
		observed.flags |= ARM32_LINUX_DISPLAY_TEXT_ITEM_NAME_TRUNCATED;
	int value_truncated = 0;
	if (read_radium_cow_string(
	        cpu, object_address, impl->radium_text_value_string_offset,
	        observed.text_utf8, sizeof(observed.text_utf8),
	        &observed.text_bytes, &value_truncated) != 0 ||
	    !observed.text_bytes)
		return false;
	if (value_truncated)
		observed.flags |= ARM32_LINUX_DISPLAY_TEXT_ITEM_VALUE_TRUNCATED;

	host_mutex_lock(&impl->switch_trace_lock);
	arm32_linux_display_text_frame_t *staging = &impl->display_text_staging;
	for (uint32_t index = 0; index < staging->item_count; index++) {
		if (staging->items[index].element_id == observed.element_id) {
			observed.draw_order = staging->items[index].draw_order;
			staging->items[index] = observed;
			host_mutex_unlock(&impl->switch_trace_lock);
			return false;
		}
	}
	if (staging->item_count >= ARM32_LINUX_DISPLAY_TEXT_ITEM_CAPACITY) {
		staging->flags |= ARM32_LINUX_DISPLAY_TEXT_FRAME_OVERFLOW;
		host_mutex_unlock(&impl->switch_trace_lock);
		return false;
	}
	observed.draw_order = staging->item_count;
	staging->items[staging->item_count++] = observed;
	host_mutex_unlock(&impl->switch_trace_lock);
	return false;
}

static bool on_radium_text_frame_boundary(
	kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
	(void)event;
	uint64_t address = event->address;
	uint32_t size = event->size;
	(void)cpu;
	(void)size;
	arm32_linux_thread_t *thread = (arm32_linux_thread_t *)user;
	arm32_linux_impl_t *impl = thread ? thread->process : NULL;
	if (!impl || address != impl->radium_text_frame_boundary_address ||
	    !impl->display_text_publish)
		return false;
	arm32_linux_display_text_frame_t frame;
	host_mutex_lock(&impl->switch_trace_lock);
	frame.flags = impl->display_text_staging.flags;
	frame.item_count = impl->display_text_staging.item_count;
	if (frame.item_count)
		memcpy(
			frame.items, impl->display_text_staging.items,
			frame.item_count * sizeof(frame.items[0]));
	impl->display_text_staging.flags = 0;
	impl->display_text_staging.item_count = 0;
	frame.frame_number = ++impl->display_text_frame_number;
	frame.captured_us = monotonic_nanoseconds() / UINT64_C(1000);
	host_mutex_unlock(&impl->switch_trace_lock);
	impl->display_text_publish(impl->display_text_user, &frame);
	return false;
}

static int install_radium_text_hooks(arm32_linux_thread_t *thread)
{
	if (!thread || !thread->process)
		return -1;
	arm32_linux_impl_t *impl = thread->process;
	if (!impl->radium_text_render_address)
		return 0;
	if (!thread->radium_text_render_hook_installed) {
		if (kiki_cpu_hook_add_quiescent(
		        thread->cpu, KIKI_CPU_EVENT_INSTRUCTION, impl->radium_text_render_address,
		        (uint64_t)(impl->radium_text_render_address) + 1u, on_radium_text_render, thread,
		        &thread->radium_text_render_hook) != KIKI_CPU_OK)
			return -1;
		thread->radium_text_render_hook_installed = 1;
	}
	if (!thread->radium_text_frame_boundary_hook_installed) {
		if (kiki_cpu_hook_add_quiescent(
		        thread->cpu, KIKI_CPU_EVENT_INSTRUCTION, impl->radium_text_frame_boundary_address,
		        (uint64_t)(impl->radium_text_frame_boundary_address) + 1u, on_radium_text_frame_boundary,
		        thread, &thread->radium_text_frame_boundary_hook) != KIKI_CPU_OK) {
			kiki_cpu_hook_remove_quiescent(thread->radium_text_render_hook);
			thread->radium_text_render_hook_installed = 0;
			return -1;
		}
		thread->radium_text_frame_boundary_hook_installed = 1;
	}
	return 0;
}

static void uninstall_radium_text_hooks(arm32_linux_thread_t *thread)
{
	if (!thread)
		return;
	if (thread->radium_text_frame_boundary_hook_installed) {
		kiki_cpu_hook_remove_quiescent(thread->radium_text_frame_boundary_hook);
		thread->radium_text_frame_boundary_hook_installed = 0;
	}
	if (thread->radium_text_render_hook_installed) {
		kiki_cpu_hook_remove_quiescent(thread->radium_text_render_hook);
		thread->radium_text_render_hook_installed = 0;
	}
}

static bool on_proc_dispatch_entry(
	kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
	(void)event;
	uint64_t address = event->address;
	uint32_t size = event->size;
	(void)cpu;
	(void)address;
	(void)size;
	arm32_linux_thread_t *thread = (arm32_linux_thread_t *)user;
	if (!thread || !thread->process)
		return false;
	host_mutex_lock(&thread->process->state_lock);
	copy_text(thread->name, sizeof(thread->name), "procDispatch");
	host_mutex_unlock(&thread->process->state_lock);
	if (timer_trace_enabled())
		fprintf(stderr,
		        "[arm32-timer] procDispatch entered tid=%u\n",
		        thread->tid);
	return false;
}

static uint32_t effective_protection(kiki_cpu_t *cpu, uint32_t address)
{
	kiki_cpu_region_t *regions = NULL;
	uint32_t count = 0, result = 0;
	if (kiki_cpu_regions(cpu, &regions, &count) == KIKI_CPU_OK) {
		for (uint32_t index = 0; index < count; index++) {
			if (address >= regions[index].begin && address <= regions[index].end) {
				result = regions[index].permissions;
				break;
			}
		}
	}
	if (regions) (void)kiki_cpu_regions_free(regions);
	return result;
}

static void recorded_mapping(
	arm32_linux_impl_t *impl, uint32_t address, uint32_t *base,
	uint32_t *size, uint32_t *protection)
{
	*base = 0;
	*size = 0;
	*protection = 0;
	for (size_t index = 0; index < impl->fixed_region_count; index++) {
		const arm32_fixed_region_t *fixed = &impl->fixed_regions[index];
		const guest_mem_t *memory = fixed->region.memory;
		if (address >= memory->base &&
		    address < (uint64_t)memory->base + memory->size) {
			*base = memory->base;
			*size = (uint32_t)memory->size;
			*protection = page_protection_at(
				fixed->page_protections, memory->base,
				(uint32_t)memory->size, address);
			return;
		}
	}
	if (impl->heap_committed_size && address >= impl->heap.base &&
	    address < (uint64_t)impl->heap.base + impl->heap_committed_size) {
		*base = impl->heap.base;
		*size = (uint32_t)impl->heap_committed_size;
		*protection = page_protection_at(
			impl->heap_page_protections, impl->heap.base,
			(uint32_t)impl->heap_committed_size, address);
		return;
	}
	arm32_mapping_t *mapping = mapping_containing(impl, address, 1u);
	if (mapping) {
		*base = mapping->base;
		*size = mapping->size;
		*protection = page_protection_at(
			mapping->page_protections, mapping->base, mapping->size, address);
	}
}

static bool on_memory_fault(
	kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
	(void)cpu;
	uint64_t address = event->address;
	int size = (int)event->size;
	int64_t value = event->value;
	kiki_cpu_status_t status = event->status;
	arm32_linux_thread_t *thread = (arm32_linux_thread_t *)user;
	arm32_linux_impl_t *impl = thread ? thread->process : NULL;
	if (!impl ||
	    (status != KIKI_CPU_READ_PROTECTED &&
	     status != KIKI_CPU_READ_UNMAPPED &&
	     status != KIKI_CPU_WRITE_PROTECTED &&
	     status != KIKI_CPU_WRITE_UNMAPPED) ||
	    address > UINT32_MAX)
		return false;
	host_mutex_lock(&impl->state_lock);
	if (!impl->fault_memory_valid) {
		impl->fault_memory_valid = 1;
		impl->fault_memory_tid = thread->tid;
		impl->fault_memory_status = status;
		impl->fault_memory_address = (uint32_t)address;
		impl->fault_memory_size = size > 0 ? (uint32_t)size : 0;
		impl->fault_memory_value = (uint64_t)value;
	}
	host_mutex_unlock(&impl->state_lock);
	/* Do not inspect mappings or guest memory from a CPU memory hook.
	 * Re-entering CPU memory maps or guest memory while translated memory access is
	 * active can corrupt the engine's execution state. The first failed
	 * emulation slice captures its own context after execution returns. */
	return false;
}

static void capture_memory_fault_context(
	arm32_linux_thread_t *thread)
{
	if (!thread || !thread->process)
		return;
	arm32_linux_impl_t *impl = thread->process;
	host_mutex_lock(&impl->state_lock);
	int owns_fault =
		impl->fault_memory_valid &&
		impl->fault_memory_tid == thread->tid;
	host_mutex_unlock(&impl->state_lock);
	if (!owns_fault)
		return;
	kiki_cpu_t *cpu = thread->cpu;
	recorded_mapping(
		impl, impl->fault_memory_address, &impl->fault_memory_mapping_base,
		&impl->fault_memory_mapping_size,
		&impl->fault_memory_recorded_protection);
	impl->fault_memory_parent_protection = effective_protection(
		impl->main_thread->cpu, impl->fault_memory_address);
	impl->fault_memory_child_protection = effective_protection(
		cpu, impl->fault_memory_address);
	(void)kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 0}, &impl->fault_memory_r0,
	        sizeof(impl->fault_memory_r0));
	(void)kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 1}, &impl->fault_memory_r1,
	        sizeof(impl->fault_memory_r1));
	(void)kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 2}, &impl->fault_memory_r2,
	        sizeof(impl->fault_memory_r2));
	(void)kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 3}, &impl->fault_memory_r3,
	        sizeof(impl->fault_memory_r3));
	(void)kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 4}, &impl->fault_memory_r4,
	        sizeof(impl->fault_memory_r4));
	(void)kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 5}, &impl->fault_memory_r5,
	        sizeof(impl->fault_memory_r5));
	(void)kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 6}, &impl->fault_memory_r6,
	        sizeof(impl->fault_memory_r6));
	(void)kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 7}, &impl->fault_memory_r7,
	        sizeof(impl->fault_memory_r7));
	(void)kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 14}, &impl->fault_memory_lr,
	        sizeof(impl->fault_memory_lr));
}

static bool on_memory_write_trace(
	kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
	(void)event;
	uint64_t address = event->address;
	int size = (int)event->size;
	int64_t value = event->value;
	arm32_linux_thread_t *thread = (arm32_linux_thread_t *)user;
	arm32_linux_impl_t *impl = thread ? thread->process : NULL;
	if (!impl || !impl->memory_write_trace_enabled || size < 1 || size > 8 ||
	    address != impl->memory_write_trace_address)
		return false;
	if (atomic_fetch_add_explicit(
	        &impl->memory_write_trace_emitted, 1, memory_order_relaxed) >= 128u)
		return false;
	uint32_t pc = 0;
	uint32_t lr = 0;
	(void)kiki_cpu_read_register(cpu, (kiki_cpu_register_t){KIKI_CPU_PC, 0}, &pc, sizeof(pc));
	(void)kiki_cpu_read_register(cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 14}, &lr, sizeof(lr));
	/* In particular, do not use guest memory reads here to report the old value. A
	 * write hook runs inside the CPU memory access path. */
	fprintf(stderr,
	        "[arm32-mem-write] tid=%u pc=%08x lr=%08x address=%08x "
	        "size=%d value=%016" PRIx64 "\n",
	        thread->tid, pc, lr, (uint32_t)address, size,
	        (uint64_t)value);
	return false;
}

static int install_memory_write_trace_hook(arm32_linux_thread_t *thread)
{
	if (!thread || !thread->process)
		return -1;
	arm32_linux_impl_t *impl = thread->process;
	if (!impl->memory_write_trace_enabled ||
	    thread->memory_write_trace_hook_installed)
		return 0;
	uint32_t address = impl->memory_write_trace_address;
	if (kiki_cpu_hook_add_quiescent(
	        thread->cpu, KIKI_CPU_EVENT_MEMORY_WRITE, address, (uint64_t)(address) + 1u,
	        on_memory_write_trace, thread, &thread->memory_write_trace_hook) != KIKI_CPU_OK)
		return -1;
	thread->memory_write_trace_hook_installed = 1;
	return 0;
}

static void uninstall_memory_write_trace_hook(arm32_linux_thread_t *thread)
{
	if (!thread || !thread->memory_write_trace_hook_installed)
		return;
	kiki_cpu_hook_remove_quiescent(thread->memory_write_trace_hook);
	thread->memory_write_trace_hook_installed = 0;
}

static bool on_switch_translate_entry(
	kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
	(void)event;
	uint64_t address = event->address;
	uint32_t size = event->size;
	(void)address;
	(void)size;
	arm32_linux_thread_t *thread = (arm32_linux_thread_t *)user;
	arm32_linux_impl_t *impl = thread ? thread->process : NULL;
	if (!impl || !impl->switch_translate_address)
		return false;

	uint32_t channel = 0;
	if (kiki_cpu_read_register(cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 0}, &channel, sizeof(channel)) != KIKI_CPU_OK)
		return false;
	for (uint32_t index = 0; index < impl->switch_channel_alias_count;
	     index++) {
		if (impl->switch_channel_alias_wire[index] != channel)
			continue;
		channel = impl->switch_channel_alias_guest[index];
		if (kiki_cpu_write_register(
		        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 0}, &channel, sizeof(channel)) != KIKI_CPU_OK)
			return false;
		break;
	}
	if (!impl->switch_translation_tracing ||
	    !impl->switch_channel_state_bytes)
		return false;

	arm32_linux_switch_translation_entry_t observed;
	memset(&observed, 0, sizeof(observed));
	uint32_t source_address = 0;
	uint32_t link_register = 0;
	if (kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 1}, &source_address,
	        sizeof(source_address)) != KIKI_CPU_OK ||
	    kiki_cpu_read_register(
	            cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 14}, &link_register,
	            sizeof(link_register)) != KIKI_CPU_OK)
		return false;
	uint64_t now = monotonic_nanoseconds();
	observed.uptime_us = now >= impl->diagnostic_epoch_ns
		? (now - impl->diagnostic_epoch_ns) / UINT64_C(1000) : 0;
	observed.tid = thread->tid;
	observed.channel = channel;
	observed.source_address = source_address;
	observed.link_register = link_register;
	observed.source_valid = kiki_cpu_read_memory(
	        cpu, source_address, observed.source, impl->switch_channel_state_bytes) == KIKI_CPU_OK;

	uint64_t previous_address =
		(uint64_t)impl->switch_channel_state_base +
		(uint64_t)channel * impl->switch_channel_state_stride;
	if (impl->switch_channel_state_base && previous_address <= UINT32_MAX &&
	    previous_address + impl->switch_channel_state_bytes <=
	        (uint64_t)UINT32_MAX + 1u) {
		observed.previous_address = (uint32_t)previous_address;
		observed.previous_valid = kiki_cpu_read_memory(
		        cpu, observed.previous_address, observed.previous,
		        impl->switch_channel_state_bytes) == KIKI_CPU_OK;
	}

	host_mutex_lock(&impl->switch_trace_lock);
	uint32_t index = impl->switch_translation_write_index;
	observed.sequence = impl->switch_translation_total + 1u;
	impl->switch_translations[index] = observed;
	impl->switch_translation_total++;
	impl->switch_translation_write_index =
		(index + 1u) % ARM32_LINUX_SWITCH_TRANSLATION_CAPACITY;
	if (impl->switch_translation_count <
	    ARM32_LINUX_SWITCH_TRANSLATION_CAPACITY)
		impl->switch_translation_count++;
	host_mutex_unlock(&impl->switch_trace_lock);
	return false;
}

static int activate_late_code_hook(
	kiki_cpu_t *cpu, kiki_cpu_hook_t *hook, uint32_t address)
{
	/* Hook registration now refreshes cached code in the CPU adapter. Retain
	 * this trace path's existing explicit five-byte span around the target
	 * instruction. Runtime trace enable holds BQL and quiesces syscall-parked
	 * executors; clone setup runs before the new CPU executes. */
	if (kiki_cpu_invalidate(cpu, address, 5u) == KIKI_CPU_OK)
		return 0;
	kiki_cpu_hook_remove_quiescent(hook);
	return -1;
}

static int install_switch_translate_hook(
	arm32_linux_thread_t *thread, int tracing_requested)
{
	if (!thread || !thread->process ||
	    !thread->process->switch_translate_address ||
	    (!tracing_requested &&
	     !thread->process->switch_channel_alias_count) ||
	    thread->switch_translate_hook_installed)
		return 0;
	if (kiki_cpu_hook_add_quiescent(
	        thread->cpu, KIKI_CPU_EVENT_INSTRUCTION, thread->process->switch_translate_address,
	        (uint64_t)(thread->process->switch_translate_address) + 1u, on_switch_translate_entry, thread,
	        &thread->switch_translate_hook) != KIKI_CPU_OK)
		return -1;
	if (activate_late_code_hook(
	        thread->cpu, thread->switch_translate_hook,
	        thread->process->switch_translate_address) != 0)
		return -1;
	thread->switch_translate_hook_installed = 1;
	return 0;
}

static void uninstall_switch_translate_hook(arm32_linux_thread_t *thread)
{
	if (!thread || !thread->switch_translate_hook_installed)
		return;
	kiki_cpu_hook_remove_quiescent(thread->switch_translate_hook);
	thread->switch_translate_hook_installed = 0;
}

static void record_switch_event(
	arm32_linux_impl_t *impl,
	const arm32_linux_switch_event_entry_t *observed)
{
	host_mutex_lock(&impl->switch_trace_lock);
	uint32_t index = impl->switch_event_write_index;
	arm32_linux_switch_event_entry_t *entry = &impl->switch_events[index];
	*entry = *observed;
	entry->sequence = impl->switch_event_total + 1u;
	uint64_t now = monotonic_nanoseconds();
	entry->uptime_us = now >= impl->diagnostic_epoch_ns
		? (now - impl->diagnostic_epoch_ns) / UINT64_C(1000) : 0;
	impl->switch_event_total++;
	impl->switch_event_write_index =
		(index + 1u) % ARM32_LINUX_SWITCH_EVENT_CAPACITY;
	if (impl->switch_event_count < ARM32_LINUX_SWITCH_EVENT_CAPACITY)
		impl->switch_event_count++;
	host_mutex_unlock(&impl->switch_trace_lock);
}

static bool on_switch_event_boundary(
	kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
	(void)event;
	uint64_t address = event->address;
	uint32_t size = event->size;
	(void)size;
	arm32_linux_thread_t *thread = (arm32_linux_thread_t *)user;
	arm32_linux_impl_t *impl = thread ? thread->process : NULL;
	if (!impl || address > UINT32_MAX)
		return false;

	arm32_linux_switch_event_entry_t observed;
	memset(&observed, 0, sizeof(observed));
	observed.instruction_address = (uint32_t)address;
	observed.tid = thread->tid;
	if (kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 14}, &observed.link_register,
	        sizeof(observed.link_register)) != KIKI_CPU_OK)
		return false;
	if (address == impl->switch_event_enqueue_address) {
		observed.kind = ARM32_LINUX_SWITCH_EVENT_ENQUEUE;
		if (kiki_cpu_read_register(
		        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 0}, &observed.entry_address,
		        sizeof(observed.entry_address)) !=
		        KIKI_CPU_OK ||
		    kiki_cpu_read_register(
		            cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 12}, &observed.edge_count,
		            sizeof(observed.edge_count)) != KIKI_CPU_OK)
			return false;
		if (kiki_cpu_read_memory(
		        cpu, (uint64_t)observed.entry_address + 0x10u, &observed.runtime_switch_id,
		        sizeof(uint16_t)) != KIKI_CPU_OK)
			return false;
	} else if (address == impl->switch_event_dispatch_address) {
		observed.kind = ARM32_LINUX_SWITCH_EVENT_DISPATCH;
		if (kiki_cpu_read_register(
		        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 4}, &observed.entry_address,
		        sizeof(observed.entry_address)) !=
		        KIKI_CPU_OK ||
		    kiki_cpu_read_register(
		            cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 7}, &observed.runtime_switch_id,
		            sizeof(observed.runtime_switch_id)) !=
		        KIKI_CPU_OK ||
		    kiki_cpu_read_register(
		            cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 1}, &observed.edge_count,
		            sizeof(observed.edge_count)) != KIKI_CPU_OK ||
		    kiki_cpu_read_register(
		            cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 5}, &observed.reconstructed_state,
		            sizeof(observed.reconstructed_state)) !=
		        KIKI_CPU_OK)
			return false;
	} else if (address == impl->switch_event_schedule_address) {
		observed.kind = ARM32_LINUX_SWITCH_EVENT_SCHEDULE;
		if (kiki_cpu_read_register(
		        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 4}, &observed.entry_address,
		        sizeof(observed.entry_address)) !=
		        KIKI_CPU_OK ||
		    kiki_cpu_read_register(
		            cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 7}, &observed.runtime_switch_id,
		            sizeof(observed.runtime_switch_id)) !=
		        KIKI_CPU_OK ||
		    kiki_cpu_read_register(
		            cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 5}, &observed.reconstructed_state,
		            sizeof(observed.reconstructed_state)) !=
		        KIKI_CPU_OK ||
		    kiki_cpu_read_register(
		            cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 0}, &observed.event_id,
		            sizeof(observed.event_id)) != KIKI_CPU_OK ||
		    kiki_cpu_read_register(
		            cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 1}, &observed.handler_address,
		            sizeof(observed.handler_address)) !=
		        KIKI_CPU_OK ||
		    kiki_cpu_read_register(
		            cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 2}, &observed.handler_flags,
		            sizeof(observed.handler_flags)) != KIKI_CPU_OK)
			return false;
		if (kiki_cpu_read_memory(
		        cpu, (uint64_t)observed.entry_address + 0x16u, &observed.edge_count,
		        sizeof(uint16_t)) != KIKI_CPU_OK)
			return false;
	} else {
		return false;
	}
	observed.entry_state_valid = kiki_cpu_read_memory(
	        cpu, (uint64_t)observed.entry_address + 0x18u, &observed.entry_state,
	        sizeof(uint8_t)) == KIKI_CPU_OK;
	record_switch_event(impl, &observed);
	return false;
}

static int install_switch_event_hooks(arm32_linux_thread_t *thread)
{
	if (!thread || !thread->process)
		return -1;
	arm32_linux_impl_t *impl = thread->process;
	if (impl->switch_event_enqueue_address &&
	    !thread->switch_event_enqueue_hook_installed) {
		if (kiki_cpu_hook_add_quiescent(
		        thread->cpu, KIKI_CPU_EVENT_INSTRUCTION, impl->switch_event_enqueue_address,
		        (uint64_t)(impl->switch_event_enqueue_address) + 1u, on_switch_event_boundary, thread,
		        &thread->switch_event_enqueue_hook) != KIKI_CPU_OK)
			return -1;
		if (activate_late_code_hook(
		        thread->cpu, thread->switch_event_enqueue_hook,
		        impl->switch_event_enqueue_address) != 0)
			return -1;
		thread->switch_event_enqueue_hook_installed = 1;
	}
	if (impl->switch_event_dispatch_address &&
	    !thread->switch_event_dispatch_hook_installed) {
		if (kiki_cpu_hook_add_quiescent(
		        thread->cpu, KIKI_CPU_EVENT_INSTRUCTION, impl->switch_event_dispatch_address,
		        (uint64_t)(impl->switch_event_dispatch_address) + 1u, on_switch_event_boundary, thread,
		        &thread->switch_event_dispatch_hook) != KIKI_CPU_OK)
			return -1;
		if (activate_late_code_hook(
		        thread->cpu, thread->switch_event_dispatch_hook,
		        impl->switch_event_dispatch_address) != 0)
			return -1;
		thread->switch_event_dispatch_hook_installed = 1;
	}
	if (impl->switch_event_schedule_address &&
	    !thread->switch_event_schedule_hook_installed) {
		if (kiki_cpu_hook_add_quiescent(
		        thread->cpu, KIKI_CPU_EVENT_INSTRUCTION, impl->switch_event_schedule_address,
		        (uint64_t)(impl->switch_event_schedule_address) + 1u, on_switch_event_boundary, thread,
		        &thread->switch_event_schedule_hook) != KIKI_CPU_OK)
			return -1;
		if (activate_late_code_hook(
		        thread->cpu, thread->switch_event_schedule_hook,
		        impl->switch_event_schedule_address) != 0)
			return -1;
		thread->switch_event_schedule_hook_installed = 1;
	}
	return 0;
}

static void uninstall_switch_event_hooks(arm32_linux_thread_t *thread)
{
	if (!thread) return;
	if (thread->switch_event_schedule_hook_installed) {
		kiki_cpu_hook_remove_quiescent(thread->switch_event_schedule_hook);
		thread->switch_event_schedule_hook_installed = 0;
	}
	if (thread->switch_event_dispatch_hook_installed) {
		kiki_cpu_hook_remove_quiescent(thread->switch_event_dispatch_hook);
		thread->switch_event_dispatch_hook_installed = 0;
	}
	if (thread->switch_event_enqueue_hook_installed) {
		kiki_cpu_hook_remove_quiescent(thread->switch_event_enqueue_hook);
		thread->switch_event_enqueue_hook_installed = 0;
	}
}

static void record_ball_device_event(
	arm32_linux_impl_t *impl,
	const arm32_linux_ball_device_event_entry_t *observed)
{
	host_mutex_lock(&impl->switch_trace_lock);
	uint32_t index = impl->ball_device_event_write_index;
	arm32_linux_ball_device_event_entry_t *entry =
		&impl->ball_device_events[index];
	*entry = *observed;
	entry->sequence = impl->ball_device_event_total + 1u;
	uint64_t now = monotonic_nanoseconds();
	entry->uptime_us = now >= impl->diagnostic_epoch_ns
		? (now - impl->diagnostic_epoch_ns) / UINT64_C(1000) : 0;
	impl->ball_device_event_total++;
	impl->ball_device_event_write_index =
		(index + 1u) % ARM32_LINUX_BALL_DEVICE_EVENT_CAPACITY;
	if (impl->ball_device_event_count <
	    ARM32_LINUX_BALL_DEVICE_EVENT_CAPACITY)
		impl->ball_device_event_count++;
	host_mutex_unlock(&impl->switch_trace_lock);
}

static int resolve_ball_device_object(
	kiki_cpu_t *cpu, arm32_linux_impl_t *impl, uint32_t device_index,
	uint32_t *object_address, uint32_t *callback_address)
{
	if (!impl->ball_device_table_address || !impl->ball_device_stride ||
	    device_index >= ARM32_LINUX_BALL_DEVICE_SLOT_CAPACITY ||
	    device_index < impl->ball_device_first ||
	    device_index > impl->ball_device_last)
		return -1;
	uint64_t row = (uint64_t)impl->ball_device_table_address +
		(uint64_t)device_index * impl->ball_device_stride;
	if (row > UINT32_MAX ||
	    row + impl->ball_device_object_offset > UINT32_MAX ||
	    row + 0x0cu > UINT32_MAX)
		return -1;
	uint32_t object = 0;
	uint32_t callback = 0;
	if (kiki_cpu_read_memory(
	        cpu, row + impl->ball_device_object_offset, &object, sizeof(object)) != KIKI_CPU_OK || !object)
		return -1;
	(void)kiki_cpu_read_memory(cpu, row + 0x0cu, &callback, sizeof(callback));
	*object_address = object;
	*callback_address = callback;
	return 0;
}

static bool on_ball_device_boundary(
	kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
	(void)event;
	uint64_t address = event->address;
	uint32_t size = event->size;
	(void)size;
	arm32_linux_thread_t *thread = (arm32_linux_thread_t *)user;
	arm32_linux_impl_t *impl = thread ? thread->process : NULL;
	if (!impl || address > UINT32_MAX)
		return false;

	arm32_linux_ball_device_event_entry_t observed;
	memset(&observed, 0, sizeof(observed));
	observed.instruction_address = (uint32_t)address;
	observed.tid = thread->tid;
	(void)kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 14}, &observed.link_register,
	        sizeof(observed.link_register));
	if (address == impl->ball_device_update_address) {
		observed.kind = ARM32_LINUX_BALL_DEVICE_EVENT_UPDATE;
		if (kiki_cpu_read_register(
		        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 0}, &observed.device_index,
		        sizeof(observed.device_index)) !=
		        KIKI_CPU_OK ||
		    kiki_cpu_read_register(
		            cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 1}, &observed.switch_state,
		            sizeof(observed.switch_state)) !=
		        KIKI_CPU_OK ||
		    kiki_cpu_read_register(
		            cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 2}, &observed.switch_id,
		            sizeof(observed.switch_id)) !=
		        KIKI_CPU_OK)
			return false;
		if (resolve_ball_device_object(
		        cpu, impl, observed.device_index,
		        &observed.object_address,
		        &observed.callback_address) == 0 &&
		    kiki_cpu_read_memory(cpu, (uint64_t)observed.object_address +
		            impl->ball_device_count_offset, &observed.count_before, sizeof(uint8_t)) == KIKI_CPU_OK) {
			observed.count_after = observed.count_before;
			observed.count_valid = 1;
			impl->ball_device_counts[observed.device_index] =
				(uint8_t)observed.count_before;
			impl->ball_device_count_valid[observed.device_index] = 1u;
		}
	} else if (address == impl->ball_device_increment_address ||
	           address == impl->ball_device_decrement_address) {
		observed.kind = address == impl->ball_device_increment_address
			? ARM32_LINUX_BALL_DEVICE_EVENT_INCREMENT
			: ARM32_LINUX_BALL_DEVICE_EVENT_DECREMENT;
		uint32_t new_count = 0;
		if (kiki_cpu_read_register(
		        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 5}, &observed.device_index,
		        sizeof(observed.device_index)) !=
		        KIKI_CPU_OK ||
		    kiki_cpu_read_register(
		            cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 9}, &observed.switch_id,
		            sizeof(observed.switch_id)) !=
		        KIKI_CPU_OK ||
		    kiki_cpu_read_register(
		            cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 11}, &observed.switch_state,
		            sizeof(observed.switch_state)) !=
		        KIKI_CPU_OK ||
		    kiki_cpu_read_register(
		            cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 4}, &observed.object_address,
		            sizeof(observed.object_address)) !=
		        KIKI_CPU_OK ||
		    kiki_cpu_read_register(
		            cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 3}, &new_count, sizeof(new_count)) != KIKI_CPU_OK)
			return false;
		if (resolve_ball_device_object(
		        cpu, impl, observed.device_index,
		        &observed.object_address,
		        &observed.callback_address) == 0 &&
		    kiki_cpu_read_memory(cpu, (uint64_t)observed.object_address +
		            impl->ball_device_count_offset, &observed.count_before, sizeof(uint8_t)) == KIKI_CPU_OK) {
			observed.count_after = new_count & 0xffu;
			observed.count_valid = 1;
			impl->ball_device_counts[observed.device_index] =
				(uint8_t)observed.count_before;
			impl->ball_device_count_valid[observed.device_index] = 1u;
		}
	} else {
		return false;
	}
	record_ball_device_event(impl, &observed);
	return false;
}

static bool on_ball_device_count_write(
	kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
	(void)event;
	uint64_t address = event->address;
	int size = (int)event->size;
	int64_t value = event->value;
	arm32_linux_thread_t *thread = (arm32_linux_thread_t *)user;
	arm32_linux_impl_t *impl = thread ? thread->process : NULL;
	if (!impl || size <= 0 || address > UINT32_MAX)
		return false;
	uint32_t device_index = 0;
	uint64_t last_address = address + (uint64_t)size - 1u;
	for (uint32_t index = impl->ball_device_first;
	     index <= impl->ball_device_last &&
	     index < ARM32_LINUX_BALL_DEVICE_SLOT_CAPACITY; index++) {
		uint32_t count_address =
			impl->ball_device_count_addresses[index];
		if (size != 1 && count_address &&
		    (uint64_t)count_address >= address &&
		    (uint64_t)count_address <= last_address)
			impl->ball_device_count_valid[index] = 0u;
		if (size == 1 && count_address == (uint32_t)address) {
			device_index = index;
			break;
		}
	}
	if (size != 1 || !device_index)
		return false;
	arm32_linux_ball_device_event_entry_t observed;
	memset(&observed, 0, sizeof(observed));
	observed.kind = ARM32_LINUX_BALL_DEVICE_EVENT_COUNT_WRITE;
	observed.tid = thread->tid;
	observed.device_index = device_index;
	observed.object_address =
		(uint32_t)address - impl->ball_device_count_offset;
	(void)kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_PC, 0}, &observed.instruction_address,
	        sizeof(observed.instruction_address));
	(void)kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 14}, &observed.link_register,
	        sizeof(observed.link_register));
	observed.callback_address =
		impl->ball_device_callback_addresses[device_index];
	observed.count_after = (uint32_t)value & 0xffu;
	if (impl->ball_device_count_valid[device_index]) {
		observed.count_before = impl->ball_device_counts[device_index];
		observed.count_valid = 1;
	}
	/* Memory hooks run inside the translated access path. Re-entering
	 * guest memory reads here can corrupt the active engine, so retain the last count
	 * sampled from a code hook (or hook installation) and advance that cache
	 * with the value the CPU is about to store. */
	impl->ball_device_counts[device_index] =
		(uint8_t)observed.count_after;
	impl->ball_device_count_valid[device_index] = 1u;
	record_ball_device_event(impl, &observed);
	return false;
}

static bool on_ball_device_callback(
	kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
	(void)event;
	uint64_t address = event->address;
	uint32_t size = event->size;
	(void)size;
	arm32_linux_thread_t *thread = (arm32_linux_thread_t *)user;
	arm32_linux_impl_t *impl = thread ? thread->process : NULL;
	if (!impl || address > UINT32_MAX)
		return false;
	uint32_t device_index = 0;
	for (uint32_t index = impl->ball_device_first;
	     index <= impl->ball_device_last &&
	     index < ARM32_LINUX_BALL_DEVICE_SLOT_CAPACITY; index++) {
		if (impl->ball_device_callback_addresses[index] ==
		    (uint32_t)address) {
			device_index = index;
			break;
		}
	}
	if (!device_index)
		return false;
	arm32_linux_ball_device_event_entry_t observed;
	memset(&observed, 0, sizeof(observed));
	observed.kind = ARM32_LINUX_BALL_DEVICE_EVENT_CALLBACK;
	observed.tid = thread->tid;
	observed.instruction_address = (uint32_t)address;
	observed.callback_address = (uint32_t)address;
	observed.device_index = device_index;
	(void)kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 14}, &observed.link_register,
	        sizeof(observed.link_register));
	(void)kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 0}, &observed.event_code, sizeof(observed.event_code));
	(void)kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 1}, &observed.switch_state,
	        sizeof(observed.switch_state));
	(void)kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 2}, &observed.switch_id, sizeof(observed.switch_id));
	uint32_t resolved_object = 0;
	uint32_t resolved_callback = 0;
	if (resolve_ball_device_object(
	        cpu, impl, device_index, &resolved_object,
	        &resolved_callback) == 0) {
		observed.object_address = resolved_object;
		if (kiki_cpu_read_memory(cpu, (uint64_t)resolved_object +
		            impl->ball_device_count_offset, &observed.count_before, sizeof(uint8_t)) == KIKI_CPU_OK) {
			observed.count_after = observed.count_before;
			observed.count_valid = 1;
			impl->ball_device_counts[device_index] =
				(uint8_t)observed.count_before;
			impl->ball_device_count_valid[device_index] = 1u;
		}
	}
	record_ball_device_event(impl, &observed);
	return false;
}

static int install_ball_device_count_write_hook(
	arm32_linux_thread_t *thread)
{
	if (!thread || !thread->process ||
	    thread->ball_device_count_write_hook_installed)
		return thread && thread->process ? 0 : -1;
	arm32_linux_impl_t *impl = thread->process;
	uint32_t first_address = UINT32_MAX;
	uint32_t last_address = 0;
	for (uint32_t index = impl->ball_device_first;
	     index <= impl->ball_device_last &&
	     index < ARM32_LINUX_BALL_DEVICE_SLOT_CAPACITY; index++) {
		uint32_t object = 0;
		uint32_t callback = 0;
		if (resolve_ball_device_object(
		        thread->cpu, impl, index, &object, &callback) != 0 ||
		    object > UINT32_MAX - impl->ball_device_count_offset)
			continue;
		uint32_t address = object + impl->ball_device_count_offset;
		impl->ball_device_count_addresses[index] = address;
		impl->ball_device_callback_addresses[index] = callback;
		uint8_t count = 0;
		if (kiki_cpu_read_memory(thread->cpu, address, &count, sizeof(count)) == KIKI_CPU_OK) {
			impl->ball_device_counts[index] = count;
			impl->ball_device_count_valid[index] = 1u;
		}
		if (address < first_address) first_address = address;
		if (address > last_address) last_address = address;
	}
	if (first_address == UINT32_MAX)
		return 0;
	uint32_t hook_first_address =
		first_address >= ARM32_LINUX_MAX_TRACKED_WRITE_WIDTH - 1u
		? first_address - (ARM32_LINUX_MAX_TRACKED_WRITE_WIDTH - 1u)
		: 0u;
	if (kiki_cpu_hook_add_quiescent(
	        thread->cpu, KIKI_CPU_EVENT_MEMORY_WRITE, hook_first_address, (uint64_t)(last_address) + 1u,
	        on_ball_device_count_write, thread, &thread->ball_device_count_write_hook) != KIKI_CPU_OK)
		return -1;
	thread->ball_device_count_write_hook_installed = 1;
	for (uint32_t index = impl->ball_device_first;
	     index <= impl->ball_device_last &&
	     index < ARM32_LINUX_BALL_DEVICE_SLOT_CAPACITY; index++) {
		uint32_t callback = impl->ball_device_callback_addresses[index];
		if (!callback || thread->ball_device_callback_hook_installed[index])
			continue;
		int duplicate = 0;
		for (uint32_t prior = impl->ball_device_first; prior < index; prior++)
			if (impl->ball_device_callback_addresses[prior] == callback)
				duplicate = 1;
		if (duplicate)
			continue;
		if (kiki_cpu_hook_add_quiescent(
		        thread->cpu, KIKI_CPU_EVENT_INSTRUCTION, callback, (uint64_t)(callback) + 1u,
		        on_ball_device_callback, thread, &thread->ball_device_callback_hooks[index]) != KIKI_CPU_OK)
			return -1;
		if (activate_late_code_hook(
		        thread->cpu, thread->ball_device_callback_hooks[index],
		        callback) != 0)
			return -1;
		thread->ball_device_callback_hook_installed[index] = 1;
	}
	return 0;
}

static int install_ball_device_hooks(arm32_linux_thread_t *thread)
{
	if (!thread || !thread->process)
		return -1;
	arm32_linux_impl_t *impl = thread->process;
	if (impl->ball_device_update_address &&
	    !thread->ball_device_update_hook_installed) {
		if (kiki_cpu_hook_add_quiescent(
		        thread->cpu, KIKI_CPU_EVENT_INSTRUCTION, impl->ball_device_update_address,
		        (uint64_t)(impl->ball_device_update_address) + 1u, on_ball_device_boundary, thread,
		        &thread->ball_device_update_hook) != KIKI_CPU_OK)
			return -1;
		if (activate_late_code_hook(
		        thread->cpu, thread->ball_device_update_hook,
		        impl->ball_device_update_address) != 0)
			return -1;
		thread->ball_device_update_hook_installed = 1;
	}
	if (impl->ball_device_increment_address &&
	    !thread->ball_device_increment_hook_installed) {
		if (kiki_cpu_hook_add_quiescent(
		        thread->cpu, KIKI_CPU_EVENT_INSTRUCTION, impl->ball_device_increment_address,
		        (uint64_t)(impl->ball_device_increment_address) + 1u, on_ball_device_boundary, thread,
		        &thread->ball_device_increment_hook) != KIKI_CPU_OK)
			return -1;
		if (activate_late_code_hook(
		        thread->cpu, thread->ball_device_increment_hook,
		        impl->ball_device_increment_address) != 0)
			return -1;
		thread->ball_device_increment_hook_installed = 1;
	}
	if (impl->ball_device_decrement_address &&
	    !thread->ball_device_decrement_hook_installed) {
		if (kiki_cpu_hook_add_quiescent(
		        thread->cpu, KIKI_CPU_EVENT_INSTRUCTION, impl->ball_device_decrement_address,
		        (uint64_t)(impl->ball_device_decrement_address) + 1u, on_ball_device_boundary, thread,
		        &thread->ball_device_decrement_hook) != KIKI_CPU_OK)
			return -1;
		if (activate_late_code_hook(
		        thread->cpu, thread->ball_device_decrement_hook,
		        impl->ball_device_decrement_address) != 0)
			return -1;
		thread->ball_device_decrement_hook_installed = 1;
	}
	return install_ball_device_count_write_hook(thread);
}

static void uninstall_ball_device_hooks(arm32_linux_thread_t *thread)
{
	if (!thread) return;
	for (uint32_t index = 0;
	     index < ARM32_LINUX_BALL_DEVICE_SLOT_CAPACITY; index++) {
		if (thread->ball_device_callback_hook_installed[index]) {
			kiki_cpu_hook_remove_quiescent(thread->ball_device_callback_hooks[index]);
			thread->ball_device_callback_hook_installed[index] = 0;
		}
	}
	if (thread->ball_device_count_write_hook_installed) {
		kiki_cpu_hook_remove_quiescent(thread->ball_device_count_write_hook);
		thread->ball_device_count_write_hook_installed = 0;
	}
	if (thread->ball_device_decrement_hook_installed) {
		kiki_cpu_hook_remove_quiescent(thread->ball_device_decrement_hook);
		thread->ball_device_decrement_hook_installed = 0;
	}
	if (thread->ball_device_increment_hook_installed) {
		kiki_cpu_hook_remove_quiescent(thread->ball_device_increment_hook);
		thread->ball_device_increment_hook_installed = 0;
	}
	if (thread->ball_device_update_hook_installed) {
		kiki_cpu_hook_remove_quiescent(thread->ball_device_update_hook);
		thread->ball_device_update_hook_installed = 0;
	}
}

static int guest_trace_add_offset(
	uint32_t base, int32_t offset, uint32_t width, uint32_t *address)
{
	if (!address || !width)
		return -1;
	int64_t candidate = (int64_t)(uint64_t)base + (int64_t)offset;
	if (candidate < 0 ||
	    candidate > (int64_t)(UINT32_MAX - (width - 1u)))
		return -1;
	*address = (uint32_t)candidate;
	return 0;
}

static uint32_t guest_trace_decode_little_endian(
	const uint8_t *bytes, uint32_t width)
{
	if (!bytes || (width != 1u && width != sizeof(uint32_t)))
		return 0;
	uint32_t value = bytes[0];
	if (width == sizeof(uint32_t))
		value |= (uint32_t)bytes[1] << 8u |
			(uint32_t)bytes[2] << 16u |
			(uint32_t)bytes[3] << 24u;
	return value;
}

static bool on_guest_trace_point(
	kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
	(void)event;
	uint64_t address = event->address;
	uint32_t size = event->size;
	(void)size;
	arm32_linux_thread_t *thread = (arm32_linux_thread_t *)user;
	arm32_linux_impl_t *impl = thread ? thread->process : NULL;
	if (!impl || address > UINT32_MAX)
		return false;
	uint32_t point_index = impl->guest_trace_point_count;
	for (uint32_t index = 0; index < impl->guest_trace_point_count; index++) {
		if (impl->guest_trace_point_addresses[index] == (uint32_t)address) {
			point_index = index;
			break;
		}
	}
	if (point_index >= impl->guest_trace_point_count)
		return false;
	if ((impl->guest_trace_point_mask & (UINT32_C(1) << point_index)) == 0u)
		return false;

	arm32_linux_guest_trace_entry_t observed;
	memset(&observed, 0, sizeof(observed));
	observed.tid = thread->tid;
	observed.point_index = point_index;
	observed.instruction_address = (uint32_t)address;
	const kiki_cpu_register_t register_ids[6] = {
		{KIKI_CPU_GPR, 0}, {KIKI_CPU_GPR, 1}, {KIKI_CPU_GPR, 2},
		{KIKI_CPU_GPR, 3}, {KIKI_CPU_GPR, 4}, {KIKI_CPU_GPR, 5},
	};
	for (uint32_t index = 0; index < 6u; index++)
		if (kiki_cpu_read_register(
		        cpu, register_ids[index], &observed.registers[index], sizeof(observed.registers[index])) !=
		    KIKI_CPU_OK)
			return false;
	if (kiki_cpu_read_register(
	        cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 14}, &observed.link_register,
	        sizeof(observed.link_register)) != KIKI_CPU_OK)
		return false;
	/* Count every exact PC hit, including failed read-only predicates. Keep
	 * guest-memory inspection out of the bounded event-ring critical section. */
	host_mutex_lock(&impl->switch_trace_lock);
	impl->guest_trace_point_hits[point_index]++;
	host_mutex_unlock(&impl->switch_trace_lock);
	uint32_t filter_mask =
		impl->guest_trace_point_register_filter_masks[point_index];
	if (filter_mask) {
		uint32_t filter_index = impl->guest_trace_point_register_filter_indices[
			point_index];
		uint32_t filter_value = impl->guest_trace_point_register_filter_values[
			point_index];
		if (filter_index >= ARM32_LINUX_GUEST_TRACE_REGISTER_COUNT ||
		    (observed.registers[filter_index] & filter_mask) != filter_value) {
			return false;
		}
	}
	uint32_t indirect_width =
		impl->guest_trace_point_indirect_filter_widths[point_index];
	if (indirect_width) {
		uint32_t indirect_base =
			impl->guest_trace_point_indirect_filter_bases[point_index];
		uint32_t base_value;
		if (indirect_base < ARM32_LINUX_GUEST_TRACE_REGISTER_COUNT)
			base_value = observed.registers[indirect_base];
		else if (indirect_base == ARM32_LINUX_GUEST_TRACE_REGISTER_COUNT) {
			if (kiki_cpu_read_register(
			        cpu, (kiki_cpu_register_t){KIKI_CPU_SP, 0}, &base_value, sizeof(base_value)) != KIKI_CPU_OK)
				return false;
		} else
			return false;
		uint32_t indirect_address;
		if (guest_trace_add_offset(
		        base_value,
		        impl->guest_trace_point_indirect_filter_offsets[point_index],
		        impl->guest_trace_point_indirect_filter_dereference_counts[
		                point_index]
				? sizeof(uint32_t) : indirect_width,
		        &indirect_address) != 0)
			return false;
		if (impl->guest_trace_point_indirect_filter_dereference_counts[
		        point_index]) {
			uint8_t pointer_bytes[sizeof(uint32_t)] = {0};
			if (kiki_cpu_read_memory(cpu, indirect_address, pointer_bytes, sizeof(pointer_bytes)) != KIKI_CPU_OK)
				return false;
			uint32_t pointer = guest_trace_decode_little_endian(
				pointer_bytes, sizeof(pointer_bytes));
			if (guest_trace_add_offset(
			        pointer,
			        impl->guest_trace_point_indirect_filter_pointee_offsets[
					point_index],
			        indirect_width, &indirect_address) != 0)
				return false;
		}
		uint8_t bytes[sizeof(uint32_t)] = {0};
		if (kiki_cpu_read_memory(cpu, indirect_address, bytes, indirect_width) != KIKI_CPU_OK)
			return false;
		uint32_t indirect_value =
			guest_trace_decode_little_endian(bytes, indirect_width);
		uint32_t indirect_mask =
			impl->guest_trace_point_indirect_filter_masks[point_index];
		uint32_t expected_value =
			impl->guest_trace_point_indirect_filter_values[point_index];
		if ((indirect_value & indirect_mask) != expected_value)
			return false;
	}

	host_mutex_lock(&impl->switch_trace_lock);
	uint32_t index = impl->guest_trace_write_index;
	observed.sequence = impl->guest_trace_total + 1u;
	uint64_t now = monotonic_nanoseconds();
	observed.uptime_us = now >= impl->diagnostic_epoch_ns
		? (now - impl->diagnostic_epoch_ns) / UINT64_C(1000) : 0;
	impl->guest_trace_events[index] = observed;
	impl->guest_trace_total++;
	impl->guest_trace_write_index =
		(index + 1u) % ARM32_LINUX_GUEST_TRACE_EVENT_CAPACITY;
	if (impl->guest_trace_event_count < ARM32_LINUX_GUEST_TRACE_EVENT_CAPACITY)
		impl->guest_trace_event_count++;
	host_mutex_unlock(&impl->switch_trace_lock);
	return false;
}

static int startup_read(void *user, uint32_t address, void *destination, size_t length)
{
    return kiki_cpu_read_memory((kiki_cpu_t *)user, address, destination, length) == KIKI_CPU_OK ? 0 : -1;
}

static bool on_startup_point(kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
    arm32_linux_thread_t *thread = user;
    arm32_linux_impl_t *impl = thread->process;
    unsigned point = 0;
    while (point < ARM32_LINUX_STARTUP_POINT_COUNT && impl->startup_addresses[point] != event->address) ++point;
    if (point == ARM32_LINUX_STARTUP_POINT_COUNT || !impl->startup_event) return false;
    uint32_t sp = 0, lr = 0;
    if (kiki_cpu_read_register(cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 13}, &sp, sizeof(sp)) != KIKI_CPU_OK ||
        kiki_cpu_read_register(cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 14}, &lr, sizeof(lr)) != KIKI_CPU_OK)
        point = ARM32_STARTUP_READ_FAILURE;
    if (impl->boot_profile)
        atomic_fetch_add_explicit(
            &impl->boot_profile->startup_hook_hits, 1u, memory_order_relaxed);
    impl->startup_event(impl->startup_user, point, thread->tid, sp, lr, startup_read, cpu);
    return false;
}

static void uninstall_startup_hooks(arm32_linux_thread_t *thread)
{
    for (unsigned i = 0; i < ARM32_LINUX_STARTUP_POINT_COUNT; ++i) {
        if (thread->startup_hooks[i]) kiki_cpu_hook_remove_quiescent(thread->startup_hooks[i]);
        thread->startup_hooks[i] = NULL;
    }
}

static void install_startup_hooks(arm32_linux_thread_t *thread)
{
    arm32_linux_impl_t *impl = thread->process;
    if (!impl->startup_event) return;
    for (unsigned i = 0; i < ARM32_LINUX_STARTUP_POINT_COUNT; ++i) {
        if (thread->startup_hooks[i]) continue;
        uint32_t address = impl->startup_addresses[i];
        if (!address || kiki_cpu_hook_add_quiescent(thread->cpu, KIKI_CPU_EVENT_INSTRUCTION,
                address, (uint64_t)address + 1, on_startup_point, thread, &thread->startup_hooks[i]) != KIKI_CPU_OK) {
            uninstall_startup_hooks(thread);
            impl->startup_event(impl->startup_user, ARM32_STARTUP_HOOK_FAILURE, thread->tid, 0, 0, NULL, NULL);
            return; /* Optional observation must never prevent the game running. */
        }
        if (activate_late_code_hook(thread->cpu, thread->startup_hooks[i], address)) {
            thread->startup_hooks[i] = NULL; /* activate removed this failed hook */
            uninstall_startup_hooks(thread);
            impl->startup_event(impl->startup_user, ARM32_STARTUP_HOOK_FAILURE, thread->tid, 0, 0, NULL, NULL);
            return;
        }
    }
}

static int install_guest_trace_hooks(arm32_linux_thread_t *thread)
{
	if (!thread || !thread->process)
		return -1;
	arm32_linux_impl_t *impl = thread->process;
	for (uint32_t index = 0; index < impl->guest_trace_point_count; index++) {
		if ((impl->guest_trace_point_mask & (UINT32_C(1) << index)) == 0u)
			continue;
		if (thread->guest_trace_hook_installed[index])
			continue;
		uint32_t address = impl->guest_trace_point_addresses[index];
		if (!address || kiki_cpu_hook_add_quiescent(
		        thread->cpu, KIKI_CPU_EVENT_INSTRUCTION, address, (uint64_t)(address) + 1u,
		        on_guest_trace_point, thread, &thread->guest_trace_hooks[index]) != KIKI_CPU_OK)
			return -1;
		if (activate_late_code_hook(
		        thread->cpu, thread->guest_trace_hooks[index],
		        address) != 0)
			return -1;
		thread->guest_trace_hook_installed[index] = 1;
	}
	return 0;
}

static void uninstall_guest_trace_hooks(arm32_linux_thread_t *thread)
{
	if (!thread)
		return;
	for (uint32_t index = 0;
	     index < ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY; index++) {
		if (!thread->guest_trace_hook_installed[index])
			continue;
		kiki_cpu_hook_remove_quiescent(thread->guest_trace_hooks[index]);
		thread->guest_trace_hook_installed[index] = 0;
	}
}

static int install_switch_diagnostic_hooks(arm32_linux_thread_t *thread)
{
	int translate_hook_was_installed =
		thread && thread->switch_translate_hook_installed;
	if (install_switch_translate_hook(thread, 1) != 0 ||
	    install_switch_event_hooks(thread) != 0 ||
	    install_ball_device_hooks(thread) != 0) {
		uninstall_ball_device_hooks(thread);
		uninstall_switch_event_hooks(thread);
		if (!translate_hook_was_installed)
			uninstall_switch_translate_hook(thread);
		return -1;
	}
	return 0;
}

static void uninstall_switch_diagnostic_hooks(arm32_linux_thread_t *thread)
{
	uninstall_ball_device_hooks(thread);
	uninstall_switch_event_hooks(thread);
	if (!thread || !thread->process ||
	    !thread->process->switch_channel_alias_count)
		uninstall_switch_translate_hook(thread);
}

static int32_t thread_dispatch(
	void *thread_pointer, kiki_cpu_t *cpu, uint32_t number,
	const uint32_t arguments[7], uint32_t pc, int *stop);

static void service_profile_dump(
	arm32_linux_thread_t *thread, uint64_t now, int final)
{
	arm32_service_profile_t *profile = thread->service_profile;
	if (!profile || !profile->started_ns ||
	    (!final && now - profile->started_ns < UINT64_C(5000000000)))
		return;
	for (unsigned i = 0; i <= ARM32_SERVICE_PROFILE_OTHER; ++i) {
		const arm32_service_profile_row_t *row = &profile->rows[i];
		if (!row->calls) continue;
		uint32_t number = i < 512u ? i :
			i < ARM32_SERVICE_PROFILE_OTHER ? 240u : UINT32_MAX;
		int operation = i >= 512u && i < ARM32_SERVICE_PROFILE_OTHER
			? (int)(i - 512u) : -1;
		fprintf(stderr, "[arm32-service] end_ns=%llu interval_ns=%llu tid=%u "
		        "syscall=%u futex_op=%d calls=%llu bql_ns=%llu body_ns=%llu "
		        "max_body_ns=%llu final=%d\n",
		        (unsigned long long)now,
		        (unsigned long long)(now - profile->started_ns), thread->tid,
		        number, operation, (unsigned long long)row->calls,
		        (unsigned long long)row->bql_ns,
		        (unsigned long long)row->body_ns,
		        (unsigned long long)row->max_body_ns, final);
	}
	memset(profile, 0, sizeof(*profile));
}

static void service_profile_record(
	arm32_linux_thread_t *thread, uint32_t number, uint32_t argument,
	uint64_t started, uint64_t locked, uint64_t finished)
{
	arm32_service_profile_t *profile = thread->service_profile;
	unsigned bucket = number < 512u ? number : ARM32_SERVICE_PROFILE_OTHER;
	if (number == 240u) {
		unsigned operation = argument & ARM32_FUTEX_CMD_MASK;
		bucket = operation < 16u ? 512u + operation : ARM32_SERVICE_PROFILE_OTHER;
	}
	if (!profile->started_ns) profile->started_ns = started;
	arm32_service_profile_row_t *row = &profile->rows[bucket];
	row->calls++;
	row->bql_ns += locked - started;
	uint64_t body = finished - locked;
	row->body_ns += body;
	if (body > row->max_body_ns) row->max_body_ns = body;
	service_profile_dump(thread, finished, 0);
}

/* Owning-engine-only diagnostic: count block entries by 4 KiB guest page.
 * These are execution counts, not CPU samples or ARM/Thumb instruction counts.
 * Bounded probing reports overflow rather than merging unrelated addresses. */
static void block_profile_record(arm32_block_profile_t *profile, uint32_t pc)
{
	uint32_t page = pc >> 12;
	uint32_t index = (page * UINT32_C(2654435761)) >> 20;
	profile->blocks++;
	for (unsigned probe = 0; probe < 8u; probe++) {
		arm32_block_profile_bucket_t *bucket =
			&profile->buckets[(index + probe) & (ARM32_BLOCK_PROFILE_BUCKETS - 1u)];
		if (!bucket->blocks || bucket->page == page) {
			bucket->page = page;
			bucket->blocks++;
			return;
		}
	}
	profile->spill++;
}

static void block_profile_dump(arm32_linux_thread_t *thread, uint64_t now)
{
	arm32_block_profile_t *profile = thread->block_profile;
	if (!profile)
		return;
	if (!profile->started_ns) {
		profile->started_ns = now;
		return;
	}
	if (now - profile->started_ns < UINT64_C(5000000000))
		return;
	fprintf(stderr, "[arm32-blocks] end_ns=%llu interval_ns=%llu tid=%u "
	        "blocks=%llu spill=%llu\n",
	        (unsigned long long)now,
	        (unsigned long long)(now - profile->started_ns), thread->tid,
	        (unsigned long long)profile->blocks, (unsigned long long)profile->spill);
	for (unsigned rank = 0; rank < 16u; rank++) {
		arm32_block_profile_bucket_t *top = NULL;
		for (unsigned index = 0; index < ARM32_BLOCK_PROFILE_BUCKETS; index++) {
			arm32_block_profile_bucket_t *bucket = &profile->buckets[index];
			if (bucket->blocks && (!top || bucket->blocks > top->blocks))
				top = bucket;
		}
		if (!top)
			break;
		fprintf(stderr, "[arm32-block-page] end_ns=%llu tid=%u page=%08x "
		        "blocks=%llu\n", (unsigned long long)now, thread->tid,
		        top->page << 12, (unsigned long long)top->blocks);
		top->blocks = 0;
	}
	memset(profile, 0, sizeof(*profile));
	profile->started_ns = now;
}

static bool on_execution_block(
	kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
	(void)event;
	uint64_t address = event->address;
	uint32_t size = event->size;
	(void)cpu;
	(void)address;
	(void)size;
	arm32_linux_thread_t *thread = (arm32_linux_thread_t *)user;
	if (!thread)
		return false;
	if (thread->block_profile)
		block_profile_record(thread->block_profile, (uint32_t)address);
	/* This callback runs on the engine's owning host thread. The shared signal
	 * covers both process stop and temporary memory-topology exclusion. */
	if (atomic_load_explicit(
	        &thread->process->execution_interrupt_requested,
	        memory_order_acquire) ||
	    (thread->execution_holds_bql &&
	     !thread->process->concurrent_execution &&
	     ++thread->slice_blocks >= ARM32_DEFAULT_BLOCK_SLICE))
		(void)kiki_cpu_stop(thread->cpu);
	return false;
}

/* ARM kuser helper page (Documentation/arm/kernel_user_helpers.rst). Static
 * ARMv5 glibc reaches TLS and atomics through fixed entry points in a
 * kernel-provided page at 0xffff0000. The user-mode CPU has no kernel
 * commpage, so we synthesize it. Each entry is a bare
 * `mov pc, lr` return; the instruction hook below performs the register/memory
 * effect in C before that return runs, reading each engine's own C13 TLS
 * register so the value stays per-thread-correct. */
#define ARM32_KUSER_PAGE_SIZE            0x1000u
#define ARM32_KUSER_MEMORY_BARRIER       0xffff0fa0u
#define ARM32_KUSER_CMPXCHG              0xffff0fc0u
#define ARM32_KUSER_GET_TLS              0xffff0fe0u
#define ARM32_KUSER_HELPER_VERSION_ADDR  0xffff0ffcu
#define ARM32_KUSER_HELPER_VERSION_VALUE 3u
#define ARM32_ARM_MOV_PC_LR              0xe1a0f00eu   /* mov pc, lr */
#define ARM32_CPSR_C_FLAG                0x20000000u

static bool on_kuser_helper(
	kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
	(void)event;
	uint64_t address = event->address;
	uint32_t size = event->size;
	(void)size;
	arm32_linux_thread_t *thread = (arm32_linux_thread_t *)user;
	if (address == ARM32_KUSER_GET_TLS) {
		uint32_t tls = 0;
		kiki_cpu_read_register(thread->cpu, (kiki_cpu_register_t){KIKI_CPU_TLS, 1}, &tls, sizeof(tls));
		kiki_cpu_write_register(thread->cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 0}, &tls, sizeof(tls));
		return false;
	}
	if (address == ARM32_KUSER_CMPXCHG) {
		uint32_t oldval = 0, newval = 0, pointer = 0, cpsr = 0;
		kiki_cpu_read_register(thread->cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 0}, &oldval, sizeof(oldval));
		kiki_cpu_read_register(thread->cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 1}, &newval, sizeof(newval));
		kiki_cpu_read_register(
			thread->cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 2}, &pointer, sizeof(pointer));
		kiki_cpu_read_register(thread->cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &cpsr, sizeof(cpsr));
		uint32_t result = 1u;
		bool stored = false;
		/* Lock-free host-atomic compare-and-swap on the shared guest RAM — the
		 * same mechanism spike2's exclusive monitor uses for STREX. A blocking
		 * mutex here deadlocked under concurrent execution. */
		if (kiki_cpu_atomic_cmpxchg32(cpu, pointer, oldval, newval,
		                                    &stored) == KIKI_CPU_OK) {
			result = stored ? 0u : 1u;
			if (stored)
				cpsr |= ARM32_CPSR_C_FLAG;
			else
				cpsr &= ~ARM32_CPSR_C_FLAG;
		} else {
			/* Refuse non-RAM or misaligned targets. A read/write fallback cannot
			 * be atomic with the lock-free path used by the other guest engines. */
			cpsr &= ~ARM32_CPSR_C_FLAG;
		}
		kiki_cpu_write_register(thread->cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 0}, &result, sizeof(result));
		kiki_cpu_write_register(thread->cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &cpsr, sizeof(cpsr));
		return false;
	}
	/* ARM32_KUSER_MEMORY_BARRIER: guest engines execute on separate host
	 * threads, so compiler and CPU ordering must be explicit. */
	atomic_thread_fence(memory_order_seq_cst);
	return false;
}

static int map_kuser_page(arm32_linux_thread_t *thread, const char **error)
{
	kiki_cpu_t *cpu = thread->cpu;
	if (!thread->process->shared_address_space ||
	    thread == thread->process->main_thread) {
		if (kiki_cpu_map_anonymous(
		        cpu, ARM32_KUSER_PAGE_BASE, ARM32_KUSER_PAGE_SIZE,
		        KIKI_CPU_READ | KIKI_CPU_EXEC) != KIKI_CPU_OK) {
			if (error) *error = "cannot map the ARM kuser helper page";
			return -1;
		}
		const uint32_t ret = ARM32_ARM_MOV_PC_LR;
		const uint32_t version = ARM32_KUSER_HELPER_VERSION_VALUE;
		if (kiki_cpu_write_memory(thread->cpu, ARM32_KUSER_MEMORY_BARRIER, &ret, sizeof(ret)) != KIKI_CPU_OK ||
		    kiki_cpu_write_memory(thread->cpu, ARM32_KUSER_CMPXCHG, &ret, sizeof(ret)) != KIKI_CPU_OK ||
		    kiki_cpu_write_memory(thread->cpu, ARM32_KUSER_GET_TLS, &ret, sizeof(ret)) != KIKI_CPU_OK ||
		    kiki_cpu_write_memory(
		        thread->cpu, ARM32_KUSER_HELPER_VERSION_ADDR, &version, sizeof(version)) != KIKI_CPU_OK) {
			if (error) *error = "cannot populate the ARM kuser helper page";
			return -1;
		}
	}
	thread->kuser_page_mapped = 1;
	if (kiki_cpu_hook_add_quiescent(
	        cpu, KIKI_CPU_EVENT_INSTRUCTION, ARM32_KUSER_MEMORY_BARRIER,
	        (uint64_t)(ARM32_KUSER_GET_TLS) + 1u, on_kuser_helper, thread,
	        &thread->kuser_hook) != KIKI_CPU_OK) {
		if (error) *error = "cannot install the ARM kuser helper hook";
		return -1;
	}
	thread->kuser_hook_installed = 1;
	return 0;
}

static void return_trampoline_fault(
	arm32_linux_thread_t *thread, uint32_t pc, kiki_cpu_status_t error)
{
	arm32_linux_impl_t *impl = thread->process;
	uint32_t cpsr = 0, instruction = 0;
	(void)kiki_cpu_read_register(thread->cpu,
		(kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &cpsr, sizeof(cpsr));
	(void)kiki_cpu_read_memory(thread->cpu, pc, &instruction, sizeof(instruction));
	thread->eabi.cpu_error = error;
	host_mutex_lock(&impl->state_lock);
	if (impl->fault_error == KIKI_CPU_OK) {
		impl->fault_tid = thread->tid;
		impl->fault_pc = pc;
		impl->fault_cpsr = cpsr;
		impl->fault_instruction = instruction;
		impl->fault_error = error;
	}
	request_process_stop_locked(impl);
	host_mutex_unlock(&impl->state_lock);
	wake_device_waiters_for_stop(impl, 1);
	(void)kiki_cpu_stop(thread->cpu);
}

static kiki_cpu_status_t read_return_frame_words(
	kiki_cpu_t *cpu, uint32_t address, uint32_t frame[2])
{
	/* read_memory is a privileged host copy. This replacement for guest POP
	 * must still require readable mappings for both the status and PC words. */
	kiki_cpu_status_t status = kiki_cpu_check_memory(cpu, address,
		2u * sizeof(frame[0]), KIKI_CPU_READ);
	return status == KIKI_CPU_OK
		? kiki_cpu_read_memory(cpu, address, frame, 2u * sizeof(frame[0])) : status;
}

/* Both private return sequences have already popped their saved registers and
 * skipped padding. SP now addresses the resume pointer; the preceding word is
 * saved CPSR. Restoring it in a hook preserves every guest register, including
 * the signal's saved r0 versus the timer callback's intentional r0 result.
 * Only application state can come from guest-writable memory. Privileged mode,
 * interrupt masks, endianness, Jazelle and reserved bits must remain unchanged.
 * Legacy callers retain their existing control baseline; this cannot change
 * it to a privileged mode. No host-only frame bookkeeping is needed across
 * nesting or checkpoints. */
static bool on_return_trampoline(
	kiki_cpu_t *cpu, const kiki_cpu_event_t *event, void *user)
{
	arm32_linux_thread_t *thread = (arm32_linux_thread_t *)user;
	uint32_t base = (uint32_t)thread->process->return_trampoline.base;
	if (event->pc != base + 8u &&
	    event->pc != base + ARM32_SIGNAL_TRAMPOLINE_OFFSET + 8u)
		return false;
	uint32_t sp = 0, cpsr = 0, frame[2];
	kiki_cpu_status_t status = kiki_cpu_read_register(cpu,
		(kiki_cpu_register_t){KIKI_CPU_SP, 0}, &sp, sizeof(sp));
	if (status == KIKI_CPU_OK)
		status = kiki_cpu_read_register(cpu,
			(kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &cpsr, sizeof(cpsr));
	if (status != KIKI_CPU_OK) goto failed;
	if ((sp & 3u) || sp < 4u || sp > UINT32_MAX - 4u) {
		status = KIKI_CPU_UNALIGNED;
		goto failed;
	}
	status = read_return_frame_words(cpu, sp - 4u, frame);
	if (status != KIKI_CPU_OK) goto failed;
	uint32_t application = ARM32_CPSR_APPLICATION | ARM32_CPSR_T;
	if (kiki_cpu_model(cpu) == KIKI_CPU_ARMV7)
		application |= ARM32_CPSR_IT;
	else
		application &= ~UINT32_C(0x000f0000); /* ARMv5 has no GE/IT fields. */
	uint32_t saved_cpsr = frame[0], resume = frame[1] & ~UINT32_C(1);
	uint32_t it = ((saved_cpsr >> 25) & 3u) | ((saved_cpsr >> 8) & 0xfcu);
	int thumb = (saved_cpsr & ARM32_CPSR_T) != 0;
	/* An active AL IT block may contain only Then slots, represented by one
	 * set bit in its low nibble. Other condition codes must be below AL. */
	uint32_t it_mask = it & 15u;
	if (((saved_cpsr ^ cpsr) & ~application) ||
	    (saved_cpsr & UINT32_C(0x01000000)) ||
	    (frame[1] & 1u) != (uint32_t)thumb ||
	    (it && (!thumb || kiki_cpu_model(cpu) != KIKI_CPU_ARMV7 ||
	            !it_mask || (it >> 4) == 15u ||
	            ((it >> 4) == 14u && (it_mask & (it_mask - 1u))))) ||
	    resume == event->pc) {
		status = KIKI_CPU_INVALID_ARGUMENT;
		goto failed;
	}
	if (!thumb && (resume & 3u)) {
		status = KIKI_CPU_UNALIGNED;
		goto failed;
	}
	sp += 4u;
	cpsr = (cpsr & ~application) | (saved_cpsr & application);
	status = kiki_cpu_write_register(cpu,
		(kiki_cpu_register_t){KIKI_CPU_SP, 0}, &sp, sizeof(sp));
	if (status == KIKI_CPU_OK)
		status = kiki_cpu_write_register(cpu,
			(kiki_cpu_register_t){KIKI_CPU_PC, 0}, &resume, sizeof(resume));
	/* Native PC writes can clear T, so authoritative status is written last. */
	if (status == KIKI_CPU_OK)
		status = kiki_cpu_write_register(cpu,
			(kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &cpsr, sizeof(cpsr));
	if (status == KIKI_CPU_OK) return false;
failed:
	return_trampoline_fault(thread, (uint32_t)event->pc, status);
	return false;
}

static int install_thread_hooks(arm32_linux_thread_t *thread, const char **error)
{
	if (arm32_eabi_cpu_install(&thread->eabi, thread->cpu, thread_dispatch,
	                       thread, error) != 0)
		return -1;
	/* Serialized execution still needs its cooperative block quota; explicit
	 * block profiling also needs a callback. Concurrent execution uses the
	 * owner's async stop boundary without a callback on every guest block. */
	if (!thread->process->slice_instructions &&
	    (!thread->process->concurrent_execution ||
	     thread->process->block_profile_enabled)) {
		if (kiki_cpu_hook_add_quiescent(
		        thread->cpu, KIKI_CPU_EVENT_BLOCK, 0, 0, on_execution_block, thread,
		        &thread->stop_hook) != KIKI_CPU_OK) {
			arm32_eabi_cpu_uninstall(&thread->eabi);
			if (error) *error = "cannot install ARM32 stop-boundary hook";
			return -1;
		}
		thread->stop_hook_installed = 1;
	}
	if (kiki_cpu_hook_add_quiescent(
	        thread->cpu, KIKI_CPU_EVENT_INVALID_INSTRUCTION, 0, 0, on_invalid_instruction, thread,
	        &thread->invalid_hook) != KIKI_CPU_OK) {
		if (thread->stop_hook_installed) {
			kiki_cpu_hook_remove_quiescent(thread->stop_hook);
			thread->stop_hook_installed = 0;
		}
		arm32_eabi_cpu_uninstall(&thread->eabi);
		if (error) *error = "cannot install ARM32 PMU compatibility hook";
		return -1;
	}
	thread->invalid_hook_installed = 1;
	if (kiki_cpu_hook_add_quiescent(
	        thread->cpu, KIKI_CPU_EVENT_MEMORY_FAULT, 0, 0, on_memory_fault, thread,
	        &thread->memory_fault_hook) != KIKI_CPU_OK) {
		kiki_cpu_hook_remove_quiescent(thread->invalid_hook);
		thread->invalid_hook_installed = 0;
		arm32_eabi_cpu_uninstall(&thread->eabi);
		if (error) *error = "cannot install ARM32 memory fault diagnostic hook";
		return -1;
	}
	thread->memory_fault_hook_installed = 1;
	uint32_t trampoline = (uint32_t)thread->process->return_trampoline.base;
	if (kiki_cpu_hook_add_quiescent(thread->cpu, KIKI_CPU_EVENT_INSTRUCTION,
	        trampoline + 8u, trampoline + ARM32_SIGNAL_TRAMPOLINE_OFFSET + 12u,
	        on_return_trampoline, thread, &thread->return_trampoline_hook) != KIKI_CPU_OK) {
		if (error) *error = "cannot install ARM32 signal/timer return hook";
		return -1;
	}
	thread->return_trampoline_hook_installed = 1;
	if (install_memory_write_trace_hook(thread) != 0) {
		if (error) *error = "cannot install ARM32 memory-write trace hook";
		return -1;
	}
	if (thread->process->proc_dispatch_address) {
		if (kiki_cpu_hook_add_quiescent(
		        thread->cpu, KIKI_CPU_EVENT_INSTRUCTION, thread->process->proc_dispatch_address,
		        (uint64_t)(thread->process->proc_dispatch_address) + 1u, on_proc_dispatch_entry, thread,
		        &thread->proc_dispatch_hook) != KIKI_CPU_OK) {
			if (error) *error =
				"cannot install ARM32 display-thread diagnostic hook";
			return -1;
		}
		thread->proc_dispatch_hook_installed = 1;
	}
	if (thread->process->debug_guest_call_address) {
		if (kiki_cpu_hook_add_quiescent(
		        thread->cpu, KIKI_CPU_EVENT_INSTRUCTION, thread->process->debug_guest_call_address,
		        (uint64_t)(thread->process->debug_guest_call_address) + 1u, on_debug_guest_call_boundary,
		        thread, &thread->debug_guest_call_hook) != KIKI_CPU_OK) {
			if (error) *error =
				"cannot install ARM32 debug guest-call boundary hook";
			return -1;
		}
		thread->debug_guest_call_hook_installed = 1;
	}
	if (install_radium_text_hooks(thread) != 0) {
		if (error) *error = "cannot install ARM32 display text hooks";
		return -1;
	}
    install_startup_hooks(thread);
	if (thread->process->guest_tracing &&
	    install_guest_trace_hooks(thread) != 0) {
		if (error) *error = "cannot install ARM32 guest trace hooks";
		return -1;
	}
	if (thread->process->switch_translation_tracing &&
	    install_switch_diagnostic_hooks(thread) != 0) {
		if (error) *error = "cannot install ARM32 switch-pipeline diagnostic hooks";
		return -1;
	}
	if (thread->process->switch_channel_alias_count &&
	    install_switch_translate_hook(thread, 0) != 0) {
		if (error) *error = "cannot install ARM32 switch-channel alias hook";
		return -1;
	}
	if (thread->process->kuser_helpers && !thread->kuser_page_mapped &&
	    map_kuser_page(thread, error) != 0)
		return -1;
	if (thread->process->block_profile_enabled && thread->stop_hook_installed &&
	    !thread->block_profile) {
		thread->block_profile = calloc(1, sizeof(*thread->block_profile));
		if (!thread->block_profile)
			fprintf(stderr, "[arm32-blocks] tid=%u unavailable=allocation\n",
			        thread->tid);
	}
	if (thread->process->service_profile_enabled && !thread->service_profile) {
		thread->service_profile = calloc(1, sizeof(*thread->service_profile));
		if (!thread->service_profile)
			fprintf(stderr, "[arm32-service] tid=%u unavailable=allocation\n",
			        thread->tid);
	}
	return 0;
}

static void uninstall_thread_hooks(arm32_linux_thread_t *thread)
{
	if (!thread) return;
	if (thread->return_trampoline_hook_installed) {
		kiki_cpu_hook_remove_quiescent(thread->return_trampoline_hook);
		thread->return_trampoline_hook_installed = 0;
	}
	if (thread->kuser_hook_installed) {
		kiki_cpu_hook_remove_quiescent(thread->kuser_hook);
		thread->kuser_hook_installed = 0;
	}
	uninstall_switch_diagnostic_hooks(thread);
	uninstall_switch_translate_hook(thread);
	uninstall_guest_trace_hooks(thread);
    uninstall_startup_hooks(thread);
	uninstall_radium_text_hooks(thread);
	if (thread->debug_guest_call_hook_installed) {
		kiki_cpu_hook_remove_quiescent(thread->debug_guest_call_hook);
		thread->debug_guest_call_hook_installed = 0;
	}
	if (thread->proc_dispatch_hook_installed) {
		kiki_cpu_hook_remove_quiescent(thread->proc_dispatch_hook);
		thread->proc_dispatch_hook_installed = 0;
	}
	uninstall_memory_write_trace_hook(thread);
	if (thread->memory_fault_hook_installed) {
		kiki_cpu_hook_remove_quiescent(thread->memory_fault_hook);
		thread->memory_fault_hook_installed = 0;
	}
	if (thread->invalid_hook_installed) {
		kiki_cpu_hook_remove_quiescent(thread->invalid_hook);
		thread->invalid_hook_installed = 0;
	}
	if (thread->stop_hook_installed) {
		kiki_cpu_hook_remove_quiescent(thread->stop_hook);
		thread->stop_hook_installed = 0;
	}
	arm32_eabi_cpu_uninstall(&thread->eabi);
	free(thread->read_scratch);
	thread->read_scratch = NULL;
	free(thread->block_profile);
	thread->block_profile = NULL;
	if (thread->service_profile) {
		/* Hook teardown is caller-serialized with this engine idle. */
		service_profile_dump(thread, monotonic_nanoseconds(), 1);
		free(thread->service_profile);
		thread->service_profile = NULL;
	}
}

static int reserve_process_memory_region_headroom(
	arm32_linux_impl_t *impl, kiki_cpu_t *cpu)
{
	/* Preflight the complete fresh-engine topology once. Per-region headroom
	 * checks would enumerate an ever-growing region list during every clone. */
	uint64_t required = 1u; /* timer trampoline */
	for (size_t index = 0; index < impl->fixed_region_count; index++) {
		const arm32_fixed_region_t *fixed = &impl->fixed_regions[index];
		const guest_mem_t *memory = fixed->region.memory;
		if (!memory || !memory->host || memory->size > UINT32_MAX)
			return -1;
		uint32_t runs = page_protection_run_count(
			(uint32_t)memory->size, fixed->page_protections);
		if (!runs)
			return -1;
		required += runs;
	}
	if (impl->heap_committed_size) {
		uint32_t heap_runs = page_protection_run_count(
			(uint32_t)impl->heap_committed_size, impl->heap_page_protections);
		if (!heap_runs)
			return -1;
		required += heap_runs;
	}
	for (int index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
		const arm32_mapping_t *mapping = &impl->mappings[index];
		if (!mapping->active) continue;
		uint32_t runs = page_protection_run_count(
			mapping->size, mapping->page_protections);
		if (!runs)
			return -1;
		required += runs;
	}
	return required <= UINT32_MAX &&
	       guest_cpu_has_region_headroom(cpu, (uint32_t)required) ? 0 : -1;
}

static int collect_initial_maps(
	kiki_cpu_mapping_t *entries, size_t *count, const guest_mem_t *memory,
	const uint8_t *pages)
{
	if (!memory || !memory->host || !pages || !memory->size)
		return -1;
	uint32_t page_count = (uint32_t)(memory->size / ARM32_PAGE_SIZE);
	for (uint32_t first = 0; first < page_count;) {
		uint32_t end = first + 1u;
		while (end < page_count && pages[end] == pages[first]) end++;
		if (*count >= ARM32_LINUX_CPU_REGION_BUDGET)
			return -1;
		size_t offset = (size_t)first * ARM32_PAGE_SIZE;
		entries[(*count)++] = (kiki_cpu_mapping_t){
			memory->base + offset,
			(size_t)(end - first) * ARM32_PAGE_SIZE, pages[first],
			(uint8_t *)memory->host + offset,
			memory->host_ram ? KIKI_CPU_MAPPING_HOST_RAM : 0,
		};
		first = end;
	}
	return 0;
}

static int attach_process_memory(arm32_linux_thread_t *thread)
{
	arm32_linux_impl_t *impl = thread->process;
	if (impl->shared_address_space)
		return 0;
	if (reserve_process_memory_region_headroom(impl, thread->cpu) != 0)
		return -1;
	kiki_cpu_mapping_t *entries = (kiki_cpu_mapping_t *)calloc(
		ARM32_LINUX_CPU_REGION_BUDGET, sizeof(*entries));
	if (!entries)
		return -1;
	int result = -1;
	size_t count = 0;
	for (size_t index = 0; index < impl->fixed_region_count; index++) {
		const arm32_fixed_region_t *fixed = &impl->fixed_regions[index];
		const guest_mem_t *memory = fixed->region.memory;
		if (collect_initial_maps(
		        entries, &count, memory, fixed->page_protections) != 0)
			goto finished;
	}
	if (!impl->return_trampoline.host ||
	    count >= ARM32_LINUX_CPU_REGION_BUDGET)
		goto finished;
	entries[count++] = (kiki_cpu_mapping_t){
		impl->return_trampoline.base, impl->return_trampoline.size,
		KIKI_CPU_READ | KIKI_CPU_EXEC, impl->return_trampoline.host,
		impl->return_trampoline.host_ram ? KIKI_CPU_MAPPING_HOST_RAM : 0,
	};
	if (impl->heap_committed_size) {
		guest_mem_t heap_view = impl->heap;
		heap_view.size = impl->heap_committed_size;
		if (collect_initial_maps(
		        entries, &count, &heap_view, impl->heap_page_protections) != 0)
			goto finished;
	}
	for (int index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
		arm32_mapping_t *mapping = &impl->mappings[index];
		if (!mapping->active) continue;
		if (collect_initial_maps(
		        entries, &count, &mapping->memory,
		        mapping->page_protections) != 0)
			goto finished;
	}
	/* The child is idle and unpublished. Preserve each backing/permission run
	 * while constructing one address view instead of rebuilding it per run. */
	result = kiki_cpu_map_batch(thread->cpu, entries, count) == KIKI_CPU_OK
		? 0 : -1;
finished:
	free(entries);
	return result;
}

static int copy_u32_register(
	kiki_cpu_t *source, kiki_cpu_t *destination, kiki_cpu_register_t reg)
{
	uint32_t value = 0;
	return kiki_cpu_read_register(source, reg, &value, sizeof(value)) == KIKI_CPU_OK &&
	       kiki_cpu_write_register(destination, reg, &value, sizeof(value)) == KIKI_CPU_OK ? 0 : -1;
}

static int copy_u64_register(
	kiki_cpu_t *source, kiki_cpu_t *destination, kiki_cpu_register_t reg)
{
	uint64_t value = 0;
	return kiki_cpu_read_register(source, reg, &value, sizeof(value)) == KIKI_CPU_OK &&
	       kiki_cpu_write_register(destination, reg, &value, sizeof(value)) == KIKI_CPU_OK ? 0 : -1;
}

static int copy_clone_registers(
	arm32_linux_thread_t *child, kiki_cpu_t *parent_cpu,
	uint32_t resume_pc, uint32_t child_stack, uint32_t flags, uint32_t tls,
	int legacy_syscall_thumb)
{
	static const kiki_cpu_register_t gp_registers[] = {
		{KIKI_CPU_GPR, 0}, {KIKI_CPU_GPR, 1}, {KIKI_CPU_GPR, 2}, {KIKI_CPU_GPR, 3},
		{KIKI_CPU_GPR, 4}, {KIKI_CPU_GPR, 5}, {KIKI_CPU_GPR, 6}, {KIKI_CPU_GPR, 7},
		{KIKI_CPU_GPR, 8}, {KIKI_CPU_GPR, 9}, {KIKI_CPU_GPR, 10}, {KIKI_CPU_GPR, 11},
		{KIKI_CPU_GPR, 12}, {KIKI_CPU_GPR, 14},
	};
	static const kiki_cpu_register_t vfp_registers[] = {
		{KIKI_CPU_VECTOR64, 0}, {KIKI_CPU_VECTOR64, 1}, {KIKI_CPU_VECTOR64, 2}, {KIKI_CPU_VECTOR64, 3},
		{KIKI_CPU_VECTOR64, 4}, {KIKI_CPU_VECTOR64, 5}, {KIKI_CPU_VECTOR64, 6}, {KIKI_CPU_VECTOR64, 7},
		{KIKI_CPU_VECTOR64, 8}, {KIKI_CPU_VECTOR64, 9}, {KIKI_CPU_VECTOR64, 10}, {KIKI_CPU_VECTOR64, 11},
		{KIKI_CPU_VECTOR64, 12}, {KIKI_CPU_VECTOR64, 13}, {KIKI_CPU_VECTOR64, 14}, {KIKI_CPU_VECTOR64, 15},
		{KIKI_CPU_VECTOR64, 16}, {KIKI_CPU_VECTOR64, 17}, {KIKI_CPU_VECTOR64, 18}, {KIKI_CPU_VECTOR64, 19},
		{KIKI_CPU_VECTOR64, 20}, {KIKI_CPU_VECTOR64, 21}, {KIKI_CPU_VECTOR64, 22}, {KIKI_CPU_VECTOR64, 23},
		{KIKI_CPU_VECTOR64, 24}, {KIKI_CPU_VECTOR64, 25}, {KIKI_CPU_VECTOR64, 26}, {KIKI_CPU_VECTOR64, 27},
		{KIKI_CPU_VECTOR64, 28}, {KIKI_CPU_VECTOR64, 29}, {KIKI_CPU_VECTOR64, 30}, {KIKI_CPU_VECTOR64, 31},
	};
	/* CPSR selects the banked user register set; copy it before SP/LR. Neutral
	 * SVC callbacks already expose architectural T. Only the legacy direct
	 * dispatch entry may need its separately recovered Thumb resume state. */
	uint32_t parent_cpsr = 0;
	if (kiki_cpu_read_register(
		parent_cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &parent_cpsr,
		sizeof(parent_cpsr)) != KIKI_CPU_OK)
		return -1;
	if (legacy_syscall_thumb)
		parent_cpsr |= 0x20u;
	child->start_thumb = (parent_cpsr & 0x20u) != 0;
	if (kiki_cpu_write_register(
		child->cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &parent_cpsr,
		sizeof(parent_cpsr)) != KIKI_CPU_OK)
		return -1;
	for (size_t index = 0; index < sizeof(gp_registers) / sizeof(gp_registers[0]); index++)
		if (copy_u32_register(parent_cpu, child->cpu, gp_registers[index]) != 0)
			return -1;
	if (kiki_cpu_model(parent_cpu) == KIKI_CPU_ARMV5TE) {
		/* ARM926 has no architectural FP state. Without the optional
		 * legacy clone extension, retain the child's initial FP defaults. */
		const kiki_cpu_legacy_extensions_t *extensions =
			kiki_cpu_legacy_extensions_get(parent_cpu);
		if (extensions && extensions->copy_arm926_fp &&
		    extensions->copy_arm926_fp(parent_cpu, child->cpu) != KIKI_CPU_OK)
			return -1;
	} else {
		for (size_t index = 0; index < sizeof(vfp_registers) / sizeof(vfp_registers[0]); index++)
			if (copy_u64_register(parent_cpu, child->cpu, vfp_registers[index]) != 0)
				return -1;
		if (copy_u32_register(parent_cpu, child->cpu,
		        (kiki_cpu_register_t){KIKI_CPU_FP_STATUS, 0}) != 0 ||
		    copy_u32_register(parent_cpu, child->cpu,
		        (kiki_cpu_register_t){KIKI_CPU_FP_ENABLE, 0}) != 0)
			return -1;
	}

	uint32_t zero = 0;
	uint32_t child_pc = resume_pc & ~UINT32_C(1);
	if (kiki_cpu_write_register(
		child->cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 0}, &zero, sizeof(zero)) != KIKI_CPU_OK ||
	    kiki_cpu_write_register(
	        child->cpu, (kiki_cpu_register_t){KIKI_CPU_SP, 0}, &child_stack,
	        sizeof(child_stack)) != KIKI_CPU_OK ||
	    kiki_cpu_write_register(
	        child->cpu, (kiki_cpu_register_t){KIKI_CPU_PC, 0}, &child_pc,
	        sizeof(child_pc)) != KIKI_CPU_OK ||
	    kiki_cpu_write_register(
	        child->cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &parent_cpsr,
	        sizeof(parent_cpsr)) != KIKI_CPU_OK)
		return -1;
	/* CPU state is authoritative even if a checkpoint parks this child before
	 * its first slice. Do not leave T dependent on native PC-write behavior. */
	/* An engine may have belonged to another pthread. Inherit both TLS
	 * registers, then apply SETTLS, rather than retaining its previous TLS. */
	if (kiki_cpu_model(parent_cpu) == KIKI_CPU_ARMV7 &&
	    (copy_u32_register(parent_cpu, child->cpu,
	        (kiki_cpu_register_t){KIKI_CPU_TLS, 0}) != 0 ||
	     copy_u32_register(parent_cpu, child->cpu,
	        (kiki_cpu_register_t){KIKI_CPU_TLS, 1}) != 0))
		return -1;
	if ((flags & ARM32_CLONE_SETTLS) &&
	    kiki_cpu_write_register(child->cpu,
	        (kiki_cpu_register_t){KIKI_CPU_TLS, 1}, &tls, sizeof(tls)) != KIKI_CPU_OK)
		return -1;
	child->start_pc = resume_pc;
	return 0;
}

static int process_stopping(arm32_linux_impl_t *impl)
{
	host_mutex_lock(&impl->state_lock);
	int stopping = impl->stop_requested;
	host_mutex_unlock(&impl->state_lock);
	return stopping;
}

static int checkpoint_requested(arm32_linux_impl_t *impl)
{
	return impl && atomic_load_explicit(
		&impl->checkpoint_requested, memory_order_acquire);
}

static int checkpoint_park_thread(arm32_linux_thread_t *thread)
{
	arm32_linux_impl_t *impl = thread->process;
	if (!checkpoint_requested(impl))
		return 0;
	host_mutex_lock(&impl->state_lock);
	thread->checkpoint_parked = 1;
	signal_execution_state_locked(impl);
	impl->execution_waiters++;
	while (checkpoint_requested(impl) && !impl->stop_requested &&
	       !thread->checkpoint_retire)
		(void)host_cond_timedwait(
			&impl->execution_cond, &impl->state_lock, 10u);
	impl->execution_waiters--;
	int retire = thread->checkpoint_retire;
	thread->checkpoint_parked = 0;
	signal_execution_state_locked(impl);
	host_mutex_unlock(&impl->state_lock);
	return retire ? -1 : 0;
}

/* Host pause parks each guest worker at a slice boundary. A checkpoint
 * request releases the park so the worker reaches checkpoint_park_thread;
 * the caller then loops and parks here again until resume or stop. Returns
 * nonzero when the worker waited, so the caller re-checks every gate. */
static int pause_park_thread(arm32_linux_thread_t *thread)
{
	arm32_linux_impl_t *impl = thread->process;
	if (!execution_pause_requested(impl))
		return 0;
	host_mutex_lock(&impl->state_lock);
	int waited = 0;
	if (impl->execution_paused && !impl->stop_requested &&
	    !checkpoint_requested(impl)) {
		impl->execution_waiters++;
		while (impl->execution_paused && !impl->stop_requested &&
		       !checkpoint_requested(impl)) {
			waited = 1;
			(void)host_cond_timedwait(
				&impl->execution_cond, &impl->state_lock, 10u);
		}
		impl->execution_waiters--;
	}
	host_mutex_unlock(&impl->state_lock);
	return waited;
}

static void futex_clear_tid_and_wake(arm32_linux_thread_t *thread)
{
	arm32_linux_impl_t *impl = thread->process;
	if (!thread->clear_tid || !impl->futex_sync_initialized)
		return;
	bql_lock(impl, __func__, 0, UINT32_MAX, 0);
	host_mutex_lock(&impl->futex_lock);
	if (guest_futex_write_word_cpu(thread->cpu, thread->clear_tid, 0u) == 0)
		(void)futex_wake_with_dependency_trace_locked(
			impl, thread, UINT32_MAX, thread->clear_tid, 1u,
			ARM32_FUTEX_BITSET_MATCH_ANY);
	host_mutex_unlock(&impl->futex_lock);
	bql_unlock(impl);
}

static void finish_thread(arm32_linux_thread_t *thread)
{
	arm32_linux_impl_t *impl = thread->process;
	arm32_boot_ff_wakes_t wakes = {0, 0};
	futex_clear_tid_and_wake(thread);
	host_mutex_lock(&impl->state_lock);
	thread->done = 1;
	thread->reapable = 1;
	thread->bql_wait_started_ns = 0;
	thread->timed_wait_kind = ARM32_TIMED_WAIT_NONE;
	thread->timed_wait_deadline_ns = 0u;
	thread->timed_wait_cond = NULL;
	set_thread_state_locked(
		thread, ARM32_LINUX_THREAD_DONE,
		ARM32_LINUX_THREAD_WAIT_NONE);
	boot_clock_maybe_advance_locked(impl, thread, &wakes);
	host_mutex_unlock(&impl->state_lock);
	if (wakes.wake_futex || wakes.wake_uart)
		boot_clock_flush_external_wakes(impl, &wakes);
}

static void retire_checkpoint_thread(arm32_linux_thread_t *thread)
{
	host_mutex_lock(&thread->process->state_lock);
	thread->done = 1;
	thread->reapable = 1;
	thread->bql_wait_started_ns = 0;
	set_thread_state_locked(
		thread, ARM32_LINUX_THREAD_DONE,
		ARM32_LINUX_THREAD_WAIT_NONE);
	signal_execution_state_locked(thread->process);
	host_mutex_unlock(&thread->process->state_lock);
}

static int checkpoint_restart_syscall(
	kiki_cpu_t *cpu, const arm32_checkpoint_thread_t *saved);

static void run_thread(arm32_linux_thread_t *thread)
{
	arm32_linux_impl_t *impl = thread->process;
	uint32_t pc = thread->start_pc;
	/* A newly cloned thread needs start_pc bit zero to recover the execution
	 * state that a post-SVC context can omit. A thread rebuilt from a
	 * checkpoint already has an authoritative saved CPSR and PC, so applying
	 * the original clone-entry state there can decode a restored ARM PC as
	 * Thumb and corrupt guest execution before the next slice boundary. */
	int first_slice = thread->checkpoint_context_restored ? 0 : 1;
	thread->checkpoint_context_restored = 0;
	int checkpoint_retired = 0;
	thread->run_error = KIKI_CPU_OK;
	for (;;) {
		if (checkpoint_park_thread(thread) != 0) {
			checkpoint_retired = 1;
			break;
		}
		if (pause_park_thread(thread))
			continue;
		int concurrent = impl->concurrent_execution;
		if (!concurrent) {
			thread_begin_bql_wait(thread);
			lock_guest_execution(impl, thread, __func__, UINT32_MAX, 0);
			thread_acquired_bql(thread);
			thread->execution_holds_bql = 1;
		} else {
			host_mutex_lock(&impl->state_lock);
			set_thread_state_locked(
				thread, ARM32_LINUX_THREAD_RUNNABLE,
				ARM32_LINUX_THREAD_WAIT_NONE);
			host_mutex_unlock(&impl->state_lock);
			thread->execution_holds_bql = 0;
			if (execution_enter(thread) != 0)
				break;
		}
		if (process_stopping(impl) || thread->done) {
			if (thread->execution_active)
				execution_leave(thread);
			if (thread->execution_holds_bql) {
				thread->execution_holds_bql = 0;
				bql_unlock(impl);
			}
			break;
		}
		/* A pause that arrived while this worker waited for the BQL or for
		 * admission must stop it before the next slice. */
		if (execution_pause_requested(impl) && !checkpoint_requested(impl)) {
			if (thread->execution_active)
				execution_leave(thread);
			if (thread->execution_holds_bql) {
				thread->execution_holds_bql = 0;
				bql_unlock(impl);
			}
			continue;
		}
		/* If a checkpoint interruption unwound a blocking syscall and the
		 * checkpoint was subsequently refused (so capture never ran), replay
		 * the interrupted SVC transparently before executing guest code. A
		 * requeued futex waiter wakes with 0 instead of replaying against the
		 * stale pre-requeue address so a wake at the requeue target is never lost. */
		arm32_checkpoint_thread_t refused_restart = {0};
		int replay_refused_syscall = 0;
		int refused_futex_requeued = 0;
		host_mutex_lock(&impl->state_lock);
		if (thread->checkpoint_syscall_restart_pending &&
		    !checkpoint_requested(impl) && !impl->stop_requested) {
			refused_restart.checkpoint_syscall_number =
				thread->checkpoint_syscall_number;
			memcpy(
				refused_restart.checkpoint_syscall_arguments,
				thread->checkpoint_syscall_arguments,
				sizeof(refused_restart.checkpoint_syscall_arguments));
			refused_restart.checkpoint_syscall_resume_pc =
				thread->checkpoint_syscall_resume_pc;
			refused_restart.checkpoint_syscall_thumb =
				thread->checkpoint_syscall_thumb;
			refused_futex_requeued = thread->checkpoint_futex_requeued;
			thread->checkpoint_syscall_restart_pending = 0;
			thread->checkpoint_futex_requeued = 0;
			replay_refused_syscall = 1;
		}
		host_mutex_unlock(&impl->state_lock);
		if (replay_refused_syscall) {
			if (refused_futex_requeued) {
				uint32_t zero = 0u;
				(void)kiki_cpu_write_register(
					thread->cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 0},
					&zero, sizeof(zero));
			} else {
				(void)checkpoint_restart_syscall(thread->cpu, &refused_restart);
			}
		}
		/* The engine context is authoritative at every slice boundary. A
		 * checkpoint restore can replace PC while this native worker remains
		 * alive, so retaining the future PC in a host-stack local would resume
		 * after the restored point instead of at it. */
		(void)kiki_cpu_read_register(thread->cpu, (kiki_cpu_register_t){KIKI_CPU_PC, 0}, &pc, sizeof(pc));
		uint32_t cpsr = 0;
		(void)kiki_cpu_read_register(
			thread->cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &cpsr, sizeof(cpsr));
		/* An ELF Thumb entry carries state in bit zero even if a preceding
		 * register read has not yet reflected CPSR.T. On later slices the CPU
		 * returns an even PC, so recover Thumb state from CPSR.T. */
		uint32_t begin = pc |
			(((first_slice && thread->start_thumb) || (cpsr & 0x20u)) ? 1u : 0u);
		uint64_t slice_started_ns = monotonic_nanoseconds();
		host_mutex_lock(&impl->state_lock);
		if (!thread->first_run_ns)
			thread->first_run_ns = slice_started_ns;
		host_mutex_unlock(&impl->state_lock);
		thread->slice_blocks = 0;
		kiki_cpu_run_t run = {begin, 0, 0, impl->slice_instructions};
		thread->eabi.cpu_error = KIKI_CPU_OK;
		thread->run_error = kiki_cpu_execute(thread->cpu, &run);
		if (thread->run_error == KIKI_CPU_OK && thread->eabi.cpu_error != KIKI_CPU_OK)
			thread->run_error = thread->eabi.cpu_error;
		if (concurrent)
			execution_leave(thread);
		uint64_t slice_finished_ns = monotonic_nanoseconds();
		first_slice = 0;
		(void)kiki_cpu_read_register(thread->cpu, (kiki_cpu_register_t){KIKI_CPU_PC, 0}, &pc, sizeof(pc));
		if (thread->run_error != KIKI_CPU_OK)
			capture_memory_fault_context(thread);
		host_mutex_lock(&impl->state_lock);
		thread->last_pc = thread->current_pc;
		thread->current_pc = pc;
		thread->slice_count++;
		thread->last_slice_ns = slice_finished_ns - slice_started_ns;
		if (thread->last_slice_ns > thread->max_slice_ns)
			thread->max_slice_ns = thread->last_slice_ns;
		thread->last_run_ns = slice_finished_ns;
		if (thread->run_error == KIKI_CPU_OK &&
		    impl->fault_error != KIKI_CPU_OK)
			thread->run_error = impl->fault_error;
		host_mutex_unlock(&impl->state_lock);
		int yield_for_bql_waiter = 0;
		if (thread->execution_holds_bql) {
			yield_for_bql_waiter = bql_waiter_pending(impl, thread);
			thread->execution_holds_bql = 0;
			bql_unlock(impl);
		}
		if (thread->run_error != KIKI_CPU_OK) {
			uint32_t stopped_cpsr = 0, instruction = 0;
			(void)kiki_cpu_read_register(
				thread->cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &stopped_cpsr,
				sizeof(stopped_cpsr));
			(void)kiki_cpu_read_memory(thread->cpu, pc, &instruction, sizeof(instruction));
			host_mutex_lock(&impl->state_lock);
			if (impl->fault_error == KIKI_CPU_OK) {
				impl->fault_tid = thread->tid;
				impl->fault_pc = pc;
				impl->fault_cpsr = stopped_cpsr;
				impl->fault_instruction = instruction;
				impl->fault_error = thread->run_error;
			}
			request_process_stop_locked(impl);
			host_mutex_unlock(&impl->state_lock);
			wake_device_waiters_for_stop(impl, 1);
			break;
		}
		if (thread->done)
			break;
		/* The BQL is already released here; the guest's own device writes pace
		 * it (the DAC and DMD block until the hardware takes the data). */
		if (yield_for_bql_waiter)
			host_sleep_us(50);
		else
			host_thread_yield();
	}
	if (checkpoint_retired)
		retire_checkpoint_thread(thread);
	else
		finish_thread(thread);
}

static void child_thread_entry(void *argument)
{
	run_thread((arm32_linux_thread_t *)argument);
}

static void init_thread_fast_counters(arm32_linux_thread_t *thread)
{
	if (!thread)
		return;
	atomic_init(&thread->fast_syscall_count, 0u);
	atomic_init(&thread->fast_futex_wake_count, 0u);
	atomic_init(&thread->fast_futex_other_count, 0u);
}

/* Called with impl->state_lock held. Transfers a retiring or detached thread's
 * fast-syscall count exactly once so pooled or re-scanned records never
 * double-count. */
static void transfer_thread_fast_counters_locked(
	arm32_linux_impl_t *impl, arm32_linux_thread_t *thread)
{
	if (!impl || !thread)
		return;
	impl->reaped_fast_syscall_count += atomic_exchange_explicit(
		&thread->fast_syscall_count, 0u, memory_order_relaxed);
}

/* Called with impl->state_lock held. */
static uint64_t arm32_total_syscalls_locked(const arm32_linux_impl_t *impl)
{
	uint64_t total = impl->syscall_count + impl->reaped_fast_syscall_count;
	for (const arm32_linux_thread_t *thread = impl->threads;
	     thread; thread = thread->next) {
		total += atomic_load_explicit(
			&thread->fast_syscall_count, memory_order_relaxed);
	}
	return total;
}

static void unlink_child(arm32_linux_impl_t *impl, arm32_linux_thread_t *child)
{
	host_mutex_lock(&impl->state_lock);
	arm32_linux_thread_t **cursor = &impl->threads;
	while (*cursor && *cursor != child) cursor = &(*cursor)->next;
	if (*cursor == child) {
		*cursor = child->next;
		transfer_thread_fast_counters_locked(impl, child);
		set_thread_state_locked(child, 0, ARM32_LINUX_THREAD_WAIT_NONE);
		if (impl->thread_count) impl->thread_count--;
	}
	host_mutex_unlock(&impl->state_lock);
}

static void clone_profile_step(
	arm32_linux_impl_t *impl, unsigned phase, uint64_t *started)
{
	if (!impl || !impl->topology_profile_enabled)
		return;
	uint64_t finished = monotonic_nanoseconds();
	impl->clone_profile_ns[phase] += finished - *started;
	*started = finished;
}

static void destroy_child_profiled(
	arm32_linux_thread_t *child, arm32_linux_impl_t *profile)
{
	if (!child) return;
	uint64_t started = profile ? monotonic_nanoseconds() : 0;
	uninstall_thread_hooks(child);
	clone_profile_step(profile, 6, &started);
	if (child->owns_cpu)
		kiki_cpu_destroy(child->cpu);
	child->cpu = NULL;
	clone_profile_step(profile, 8, &started);
	if (child->futex_waiter.cond_initialized)
		host_cond_destroy(&child->futex_waiter.cond);
	if (child->io_cond_initialized)
		host_cond_destroy(&child->io_cond);
	free(child);
}

static void destroy_child(arm32_linux_thread_t *child)
{
	destroy_child_profiled(child, NULL);
}

static void reap_finished_children(
	arm32_linux_impl_t *impl, const arm32_linux_thread_t *current)
{
	arm32_linux_thread_t *detached = NULL;
	host_mutex_lock(&impl->state_lock);
	arm32_linux_thread_t **cursor = &impl->threads;
	while (*cursor) {
		arm32_linux_thread_t *child = *cursor;
		if (child == current || child->is_main || !child->reapable ||
		    (current && child->pooled)) {
			cursor = &child->next;
			continue;
		}
		*cursor = child->next;
		transfer_thread_fast_counters_locked(impl, child);
		set_thread_state_locked(child, 0, ARM32_LINUX_THREAD_WAIT_NONE);
		if (child->pooled)
			impl->pooled_engines--;
		else if (impl->thread_count)
			impl->thread_count--;
		child->next = detached;
		detached = child;
	}
	host_mutex_unlock(&impl->state_lock);
	/* Only clone's BQL-serialized reaping contributes to its nested profile. */
	arm32_linux_impl_t *profile = current && impl->topology_profile_enabled
		? impl : NULL;
	while (detached) {
		arm32_linux_thread_t *next = detached->next;
		uint64_t started = profile ? monotonic_nanoseconds() : 0;
		if (detached->host_thread) {
			host_thread_join(detached->host_thread);
			detached->host_thread = NULL;
		}
		clone_profile_step(profile, 5, &started);
		/* Keep the stable hook user pointer and its mapped CPU together. The
		 * host thread is already joined and clear_tid/futex cleanup finished.
		 * NULL current is checkpoint maintenance: drain the cache completely.
		 * ARM926's legacy FP defaults are intentionally kept on fresh engines. */
		if (current && kiki_cpu_model(impl->main_thread->cpu) == KIKI_CPU_ARMV7 &&
		    impl->pooled_engines < ARM32_ENGINE_POOL_MAX &&
		    impl->thread_count + impl->pooled_engines < ARM32_LINUX_THREAD_MAX) {
			if (detached->service_profile) {
				service_profile_dump(detached, monotonic_nanoseconds(), 1);
				memset(detached->service_profile, 0, sizeof(*detached->service_profile));
			}
			host_mutex_lock(&impl->state_lock);
			detached->pooled = 1;
			detached->tid = 0;
			detached->next = impl->threads;
			impl->threads = detached;
			impl->pooled_engines++;
			host_mutex_unlock(&impl->state_lock);
		} else {
			destroy_child_profiled(detached, profile);
		}
		detached = next;
	}
}

static arm32_linux_thread_t *acquire_pooled_child(arm32_linux_impl_t *impl)
{
	arm32_linux_thread_t *child = NULL;
	host_mutex_lock(&impl->state_lock);
	for (arm32_linux_thread_t **cursor = &impl->threads; *cursor;
	     cursor = &(*cursor)->next) {
		if ((*cursor)->pooled) {
			child = *cursor;
			*cursor = child->next;
			transfer_thread_fast_counters_locked(impl, child);
			impl->pooled_engines--;
			impl->reused_engines++;
			break;
		}
	}
	host_mutex_unlock(&impl->state_lock);
	if (!child) return NULL;
	child->next = NULL;
	child->pooled = 0;
	memset(&child->tid, 0,
	       sizeof(*child) - offsetof(arm32_linux_thread_t, tid));
	init_thread_fast_counters(child);
	if (child->block_profile)
		memset(child->block_profile, 0, sizeof(*child->block_profile));
	if (child->service_profile)
		memset(child->service_profile, 0, sizeof(*child->service_profile));
	host_cond_destroy(&child->futex_waiter.cond);
	memset(&child->futex_waiter, 0, sizeof(child->futex_waiter));
	host_cond_init(&child->futex_waiter.cond);
	child->futex_waiter.cond_initialized = 1;
	child->eabi.syscall_count = 0;
	child->eabi.last_interrupt = child->eabi.last_number = child->eabi.last_pc = 0;
	memset(child->eabi.last_arguments, 0, sizeof(child->eabi.last_arguments));
	child->eabi.cpu_error = KIKI_CPU_OK;
	(void)kiki_cpu_clear_exclusive(child->cpu);
	return child;
}

enum {
	ARM32_CHECKPOINT_REGION_FIXED = 1,
	ARM32_CHECKPOINT_REGION_HEAP = 2,
	ARM32_CHECKPOINT_REGION_MAPPING = 3,
};

static void checkpoint_error(const char **error, const char *message)
{
	if (error)
		*error = message;
}

static int checkpoint_begin(
	arm32_linux_impl_t *impl, const char **error)
{
	uint64_t started_ms = host_now_ms();
	int owns_topology = 0;
	host_mutex_lock(&impl->state_lock);
	if (impl->uart_write_preflight_users) {
		host_mutex_unlock(&impl->state_lock);
		checkpoint_error(error, "cannot checkpoint with UART write preflight in progress");
		return -1;
	}
	for (arm32_linux_thread_t *thread = impl->threads; thread;
	     thread = thread->next)
		thread->checkpoint_resume_thumb_pending = 0;
	atomic_store_explicit(
		&impl->checkpoint_requested, 1, memory_order_release);
	boot_ff_disarm_locked(impl, "checkpoint");
	request_execution_interrupt_locked(impl);
	host_cond_broadcast(&impl->execution_cond);
	signal_io_state_locked(impl);
	signal_timed_state_waiters_locked(impl);
	signal_timer_state_locked(impl);
	host_mutex_unlock(&impl->state_lock);
	if (impl->futex_sync_initialized) {
		host_mutex_lock(&impl->futex_lock);
		guest_futex_broadcast_all_locked(&impl->futex_table);
		host_mutex_unlock(&impl->futex_lock);
	}
	if (impl->uart_sync_initialized) {
		host_mutex_lock(&impl->uart_lock);
		host_cond_broadcast(&impl->uart_ready);
		host_cond_broadcast(&impl->node_request_space);
		host_mutex_unlock(&impl->uart_lock);
	}
	host_mutex_lock(&impl->state_lock);
	for (;;) {
		if (impl->uart_write_preflight_users) goto refused;
		int all_parked = 1;
		for (arm32_linux_thread_t *thread = impl->threads; thread;
		     thread = thread->next) {
			if (!thread->done && !thread->reapable &&
			    !thread->checkpoint_parked) {
				all_parked = 0;
				break;
			}
		}
		if (all_parked)
			break;
		if (impl->stop_requested ||
		    host_now_ms() - started_ms >=
		        ARM32_CHECKPOINT_PARK_TIMEOUT_MS)
			goto refused;
		impl->execution_waiters++;
		(void)host_cond_timedwait(
			&impl->execution_cond, &impl->state_lock, 10u);
		impl->execution_waiters--;
	}
	impl->topology_exclusive = 1;
	owns_topology = 1;
	while (impl->active_executors) {
		if (impl->uart_write_preflight_users) goto refused;
		if (impl->stop_requested ||
		    host_now_ms() - started_ms >=
		        ARM32_CHECKPOINT_PARK_TIMEOUT_MS)
			goto refused;
		impl->execution_waiters++;
		(void)host_cond_timedwait(
			&impl->execution_cond, &impl->state_lock, 10u);
		impl->execution_waiters--;
	}
	host_mutex_unlock(&impl->state_lock);
	bql_lock(impl, __func__, 0, UINT32_MAX, 0);
	return 0;

refused:
	if (owns_topology) impl->topology_exclusive = 0;
	atomic_store_explicit(
		&impl->checkpoint_requested, 0, memory_order_release);
	atomic_store_explicit(
		&impl->execution_interrupt_requested,
		(impl->stop_requested || impl->topology_exclusive ||
		 impl->execution_paused) ? 1 : 0, memory_order_release);
	signal_execution_state_locked(impl);
	int stopping = impl->stop_requested;
	int pending_uart = impl->uart_write_preflight_users != 0;
	host_mutex_unlock(&impl->state_lock);
	checkpoint_error(
		error,
		stopping
			? "cannot checkpoint a stopping ARM32 guest"
			: pending_uart ? "cannot checkpoint with UART write preflight in progress"
			: "timed out waiting for ARM32 checkpoint safepoint");
	return -1;
}

static void checkpoint_end(arm32_linux_impl_t *impl)
{
	bql_unlock(impl);
	host_mutex_lock(&impl->state_lock);
	atomic_store_explicit(
		&impl->checkpoint_requested, 0, memory_order_release);
	impl->topology_exclusive = 0;
	atomic_store_explicit(
		&impl->execution_interrupt_requested,
		(impl->stop_requested || impl->execution_paused) ? 1 : 0,
		memory_order_release);
	signal_execution_state_locked(impl);
	host_mutex_unlock(&impl->state_lock);
}

void arm32_linux_checkpoint_destroy(
	arm32_linux_checkpoint_t *checkpoint)
{
	if (!checkpoint)
		return;
	for (uint32_t index = 0; index < checkpoint->thread_count; index++)
		if (checkpoint->threads[index].context)
			(void)kiki_cpu_state_destroy(checkpoint->threads[index].context);
	for (uint32_t index = 0; index < checkpoint->region_count; index++) {
		if (checkpoint->regions[index].kind ==
		        ARM32_CHECKPOINT_REGION_MAPPING &&
		    checkpoint->regions[index].backing &&
		    checkpoint->regions[index].backing_retained) {
			arm32_mapping_t retained = {0};
			retained.backing =
				(arm32_mapping_backing_t *)
					checkpoint->regions[index].backing;
			release_mapping_backing(&retained);
		}
		free(checkpoint->regions[index].page_protections);
		free(checkpoint->regions[index].page_present);
	}
	for (uint32_t fd = 0; fd < ARM32_LINUX_FD_MAX; fd++) {
		free(checkpoint->fds[fd].http_request);
		free(checkpoint->fds[fd].http_response);
		free(checkpoint->fds[fd].gl_response);
	}
	for (uint32_t index = 0;
	     index < checkpoint->local_stream_count; index++)
		for (uint32_t side = 0; side < 2u; side++)
			free(checkpoint->local_streams[index].incoming[side].expanded);
	free(checkpoint->regions);
	free(checkpoint->page_addresses);
	free(checkpoint->page_hosts);
	free(checkpoint->page_data);
	free(checkpoint);
}

static int checkpoint_copy_region_topology(
	arm32_checkpoint_region_t *destination,
	uint32_t kind,
	uint32_t index,
	uint32_t base,
	uint32_t size,
	void *host,
	const void *backing,
	const uint8_t *page_protections,
	const uint8_t *page_present)
{
	if (!destination || !size || (size & (ARM32_PAGE_SIZE - 1u)) ||
	    !host || !page_protections)
		return -1;
	uint32_t page_count = size / ARM32_PAGE_SIZE;
	memset(destination, 0, sizeof(*destination));
	destination->kind = kind;
	destination->index = index;
	destination->base = base;
	destination->size = size;
	destination->host = host;
	destination->backing = backing;
	destination->page_count = page_count;
	destination->page_protections =
		(uint8_t *)malloc(page_count);
	if (!destination->page_protections)
		return -1;
	memcpy(
		destination->page_protections, page_protections, page_count);
	if (page_present) {
		destination->page_present = (uint8_t *)malloc(page_count);
		if (!destination->page_present)
			return -1;
		memcpy(destination->page_present, page_present, page_count);
	}
	return 0;
}

static int checkpoint_capture_regions(
	arm32_linux_impl_t *impl,
	arm32_linux_checkpoint_t *checkpoint,
	const char **error)
{
	uint32_t active_mappings = 0;
	for (uint32_t index = 0; index < ARM32_LINUX_MAP_MAX; index++)
		if (impl->mappings[index].active)
			active_mappings++;
	uint64_t region_count =
		(uint64_t)impl->fixed_region_count + 1u + active_mappings;
	if (region_count > UINT32_MAX) {
		checkpoint_error(error, "checkpoint region count overflow");
		return -1;
	}
	checkpoint->regions = (arm32_checkpoint_region_t *)calloc(
		(size_t)region_count, sizeof(*checkpoint->regions));
	if (!checkpoint->regions) {
		checkpoint_error(error, "cannot allocate checkpoint region topology");
		return -1;
	}
	checkpoint->region_count = (uint32_t)region_count;

	uint32_t region = 0;
	for (size_t index = 0; index < impl->fixed_region_count; index++) {
		const arm32_fixed_region_t *fixed = &impl->fixed_regions[index];
		if (checkpoint_copy_region_topology(
		        &checkpoint->regions[region++],
		        ARM32_CHECKPOINT_REGION_FIXED, (uint32_t)index,
		        fixed->region.memory->base,
		        (uint32_t)fixed->region.memory->size,
		        fixed->region.memory->host, fixed->region.memory,
		        fixed->page_protections, NULL) != 0) {
			checkpoint_error(
				error, "cannot copy checkpoint fixed-region topology");
			return -1;
		}
	}
	if (checkpoint_copy_region_topology(
	        &checkpoint->regions[region++],
	        ARM32_CHECKPOINT_REGION_HEAP, 0,
	        impl->heap.base, (uint32_t)impl->heap.size,
	        impl->heap.host, &impl->heap,
	        impl->heap_page_protections, NULL) != 0) {
		checkpoint_error(error, "cannot copy checkpoint heap topology");
		return -1;
	}
	checkpoint->regions[region - 1u].committed_pages =
		(uint32_t)(impl->heap_committed_size / ARM32_PAGE_SIZE);
	for (uint32_t index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
		const arm32_mapping_t *mapping = &impl->mappings[index];
		if (!mapping->active)
			continue;
		if (checkpoint_copy_region_topology(
		        &checkpoint->regions[region++],
		        ARM32_CHECKPOINT_REGION_MAPPING, index,
		        mapping->base, mapping->size,
		        mapping->memory.host, mapping->backing,
		        mapping->page_protections,
		        mapping->page_present) != 0) {
			checkpoint_error(
				error, "cannot copy checkpoint mmap topology");
			return -1;
		}
		retain_mapping_backing(mapping->backing);
		checkpoint->regions[region - 1u].backing_retained = 1u;
	}

	uint64_t captured_pages = 0;
	for (uint32_t item = 0; item < checkpoint->region_count; item++) {
		const arm32_checkpoint_region_t *source =
			&checkpoint->regions[item];
		const arm32_mapping_backing_t *mapping_backing =
			source->kind == ARM32_CHECKPOINT_REGION_MAPPING
				? (const arm32_mapping_backing_t *)source->backing
				: NULL;
		int capture_readonly =
			(mapping_backing && !mapping_backing->file_backed) ||
			source->kind == ARM32_CHECKPOINT_REGION_HEAP;
		uint32_t limit_pages = source->kind == ARM32_CHECKPOINT_REGION_HEAP
			? source->committed_pages : source->page_count;
		for (uint32_t page = 0; page < limit_pages; page++)
			if (((source->page_protections[page] & KIKI_CPU_WRITE) ||
			     capture_readonly) &&
			    (!source->page_present ||
			     source->page_present[page]))
				captured_pages++;
	}
	if (captured_pages > UINT32_MAX ||
	    captured_pages > SIZE_MAX / ARM32_PAGE_SIZE) {
		checkpoint_error(error, "checkpoint captured-page count overflow");
		return -1;
	}
	checkpoint->writable_page_count = (uint32_t)captured_pages;
	size_t page_bytes = (size_t)captured_pages * ARM32_PAGE_SIZE;
	if (captured_pages) {
		checkpoint->page_addresses = (uint32_t *)malloc(
			(size_t)captured_pages *
			sizeof(*checkpoint->page_addresses));
		checkpoint->page_hosts = (void **)malloc(
			(size_t)captured_pages * sizeof(*checkpoint->page_hosts));
		checkpoint->page_data = (uint8_t *)malloc(page_bytes);
		if (!checkpoint->page_addresses || !checkpoint->page_hosts ||
		    !checkpoint->page_data) {
			checkpoint_error(
				error, "cannot allocate checkpoint writable pages");
			return -1;
		}
	}
	uint32_t output_page = 0;
	for (uint32_t item = 0; item < checkpoint->region_count; item++) {
		const arm32_checkpoint_region_t *source =
			&checkpoint->regions[item];
		const arm32_mapping_backing_t *mapping_backing =
			source->kind == ARM32_CHECKPOINT_REGION_MAPPING
				? (const arm32_mapping_backing_t *)source->backing
				: NULL;
		int capture_readonly =
			(mapping_backing && !mapping_backing->file_backed) ||
			source->kind == ARM32_CHECKPOINT_REGION_HEAP;
		uint32_t limit_pages = source->kind == ARM32_CHECKPOINT_REGION_HEAP
			? source->committed_pages : source->page_count;
		for (uint32_t page = 0; page < limit_pages; page++) {
			if ((!(source->page_protections[page] & KIKI_CPU_WRITE) &&
			     !capture_readonly) ||
			    (source->page_present && !source->page_present[page]))
				continue;
			size_t offset = (size_t)page * ARM32_PAGE_SIZE;
			void *host = (uint8_t *)source->host + offset;
			checkpoint->page_addresses[output_page] =
				source->base + (uint32_t)offset;
			checkpoint->page_hosts[output_page] = host;
			memcpy(
				checkpoint->page_data +
					(size_t)output_page * ARM32_PAGE_SIZE,
				host, ARM32_PAGE_SIZE);
			output_page++;
		}
	}
	checkpoint->payload_bytes += page_bytes;
	checkpoint->payload_bytes +=
		(uint64_t)captured_pages *
		(sizeof(*checkpoint->page_addresses) +
		 sizeof(*checkpoint->page_hosts));
	return 0;
}

static int checkpoint_capture_threads(
	arm32_linux_impl_t *impl,
	arm32_linux_checkpoint_t *checkpoint,
	const char **error)
{
	uint32_t count = 0;
	for (arm32_linux_thread_t *thread = impl->threads; thread;
	     thread = thread->next) {
		if (count >= ARM32_LINUX_THREAD_MAX) {
			checkpoint_error(error, "checkpoint thread capacity exceeded");
			return -1;
		}
		if (thread->done || thread->reapable || !thread->cpu) {
			checkpoint_error(
				error, "checkpoint encountered a non-live guest thread");
			return -1;
		}
		arm32_checkpoint_thread_t *destination =
			&checkpoint->threads[count];
		/* Include a partially captured state in failure-path destruction. */
		checkpoint->thread_count = count + 1u;
		if (kiki_cpu_state_create(thread->cpu, &destination->context) != KIKI_CPU_OK ||
		    kiki_cpu_state_capture(thread->cpu, destination->context) != KIKI_CPU_OK) {
			checkpoint_error(
				error, "cannot capture a guest CPU checkpoint context");
			return -1;
		}
		destination->cpu = thread->cpu;
		destination->tid = thread->tid;
		destination->clear_tid = thread->clear_tid;
		destination->robust_list = thread->robust_list;
		destination->scheduler_policy = thread->scheduler_policy;
		destination->scheduler_priority = thread->scheduler_priority;
		destination->start_pc = thread->start_pc;
		destination->start_thumb = thread->start_thumb;
		uint32_t resume_pc = 0;
		uint32_t resume_cpsr = 0;
		if (kiki_cpu_read_register(
			thread->cpu, (kiki_cpu_register_t){KIKI_CPU_PC, 0}, &resume_pc,
			sizeof(resume_pc)) != KIKI_CPU_OK ||
		    kiki_cpu_read_register(
		        thread->cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &resume_cpsr,
		        sizeof(resume_cpsr)) !=
		        KIKI_CPU_OK) {
			checkpoint_error(
				error, "cannot read the checkpoint guest execution state");
			return -1;
		}
		if (thread->checkpoint_syscall_restart_pending &&
		    (resume_pc & ~UINT32_C(1)) ==
			    (thread->checkpoint_syscall_resume_pc &
			     ~UINT32_C(1))) {
			destination->checkpoint_syscall_number =
				thread->checkpoint_syscall_number;
			memcpy(
				destination->checkpoint_syscall_arguments,
				thread->checkpoint_syscall_arguments,
				sizeof(destination->checkpoint_syscall_arguments));
			destination->checkpoint_syscall_resume_pc =
				thread->checkpoint_syscall_resume_pc;
			destination->checkpoint_syscall_thumb =
				thread->checkpoint_syscall_thumb;
			destination->checkpoint_syscall_restart_pending = 1;
		}
		thread->checkpoint_syscall_restart_pending = 0;
		thread->checkpoint_futex_requeued = 0;
	/* Some post-SVC contexts omit CPSR.T. Restore it only if the
	 * checkpoint stopped this exact Thumb interrupt. An unrelated ARM
	 * block can later reuse the same PC. */
		destination->resume_thumb =
			thread->checkpoint_resume_thumb_pending &&
			(resume_cpsr & UINT32_C(0x20)) == 0 &&
			(resume_pc & ~UINT32_C(1)) ==
				(thread->checkpoint_resume_pc & ~UINT32_C(1));
		thread->checkpoint_resume_thumb_pending = 0;
		destination->current_pc = thread->current_pc;
		destination->last_pc = thread->last_pc;
		destination->last_syscall = thread->last_syscall;
		destination->is_main = thread->is_main;
		memcpy(destination->name, thread->name, sizeof(destination->name));
		count++;
		checkpoint->thread_count = count;
	}
	if (!count || count != impl->thread_count) {
		checkpoint_error(error, "checkpoint guest-thread topology is unstable");
		return -1;
	}
	checkpoint->payload_bytes +=
		(uint64_t)count * kiki_cpu_state_size(checkpoint->threads[0].context);
	return 0;
}

static int checkpoint_restart_syscall(
	kiki_cpu_t *cpu, const arm32_checkpoint_thread_t *saved)
{
	static const kiki_cpu_register_t syscall_argument_registers[] = {
		{KIKI_CPU_GPR, 0}, {KIKI_CPU_GPR, 1}, {KIKI_CPU_GPR, 2}, {KIKI_CPU_GPR, 3},
		{KIKI_CPU_GPR, 4}, {KIKI_CPU_GPR, 5}, {KIKI_CPU_GPR, 6},
	};
	uint32_t resume_pc = saved->checkpoint_syscall_resume_pc;
	int thumb = saved->checkpoint_syscall_thumb;
	uint32_t instruction_size = thumb ? 2u : 4u;
	uint32_t normalized_resume_pc = resume_pc & ~UINT32_C(1);
	if (normalized_resume_pc < instruction_size)
		return -1;
	uint32_t syscall_pc = normalized_resume_pc - instruction_size;
	uint32_t syscall_entry_pc =
		syscall_pc | (thumb ? UINT32_C(1) : UINT32_C(0));
	uint32_t cpsr = 0;
	if (kiki_cpu_read_register(
		cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &cpsr, sizeof(cpsr)) != KIKI_CPU_OK)
		return -1;
	if (thumb)
		cpsr |= UINT32_C(0x20);
	else
		cpsr &= ~UINT32_C(0x20);
	for (size_t argument = 0;
	     argument < sizeof(syscall_argument_registers) /
			sizeof(syscall_argument_registers[0]);
	     argument++)
		if (kiki_cpu_write_register(
			cpu, syscall_argument_registers[argument], &saved->checkpoint_syscall_arguments[argument],
			sizeof(saved->checkpoint_syscall_arguments[argument])) != KIKI_CPU_OK)
			return -1;
	return kiki_cpu_write_register(
		cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 7}, &saved->checkpoint_syscall_number,
		sizeof(saved->checkpoint_syscall_number)) == KIKI_CPU_OK &&
		       kiki_cpu_write_register(
		           cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &cpsr, sizeof(cpsr)) == KIKI_CPU_OK &&
		       kiki_cpu_write_register(
		           cpu, (kiki_cpu_register_t){KIKI_CPU_PC, 0}, &syscall_entry_pc,
		           sizeof(syscall_entry_pc)) == KIKI_CPU_OK
		       ? 0 : -1;
}

static int checkpoint_find_local_stream(
	const arm32_linux_checkpoint_t *checkpoint,
	const arm32_local_stream_pair_t *pair)
{
	for (uint32_t index = 0; index < checkpoint->local_stream_count; index++)
		if (checkpoint->local_streams[index].identity == pair)
			return (int)index;
	return -1;
}

static int checkpoint_copy_local_stream_buffer(
	arm32_local_stream_buffer_t *destination,
	const arm32_local_stream_buffer_t *source,
	uint64_t *payload_bytes)
{
	if (!destination || !source || source->size >
	        local_stream_buffer_capacity(source) ||
	    source->head >= local_stream_buffer_capacity(source))
		return -1;
	*destination = *source;
	destination->expanded = NULL;
	if (!source->expanded)
		return 0;
	if (source->capacity <= ARM32_SOCKET_BUFFER_CAPACITY)
		return -1;
	destination->expanded = (uint8_t *)malloc(source->capacity);
	if (!destination->expanded)
		return -1;
	memcpy(destination->expanded, source->expanded, source->capacity);
	if (payload_bytes)
		*payload_bytes += source->capacity;
	return 0;
}

static int checkpoint_capture_local_stream(
	arm32_linux_checkpoint_t *checkpoint,
	arm32_local_stream_pair_t *pair,
	const char **error)
{
	int stream_index = checkpoint_find_local_stream(checkpoint, pair);
	if (stream_index >= 0)
		return stream_index;
	if (!pair || checkpoint->local_stream_count >=
	        ARM32_LINUX_FD_MAX / 2u) {
		checkpoint_error(
			error, "checkpoint local-stream capacity exceeded");
		return -1;
	}
	stream_index = (int)checkpoint->local_stream_count++;
	arm32_checkpoint_local_stream_t *saved =
		&checkpoint->local_streams[stream_index];
	saved->identity = pair;
	for (uint32_t side = 0; side < 2u; side++) {
		saved->references[side] = pair->endpoints[side].references;
		saved->status_flags[side] = pair->endpoints[side].status_flags;
		saved->shutdown[side] = pair->endpoints[side].shutdown;
		saved->sides[side] = pair->endpoints[side].side;
		if (checkpoint_copy_local_stream_buffer(
		        &saved->incoming[side], &pair->incoming[side],
		        &checkpoint->payload_bytes) != 0) {
			checkpoint_error(
				error, "cannot copy checkpoint local-stream buffer");
			return -1;
		}
	}
	return stream_index;
}

static int checkpoint_capture_fds(
	arm32_linux_impl_t *impl,
	arm32_linux_checkpoint_t *checkpoint,
	const char **error)
{
	memcpy(
		checkpoint->eventfds, impl->eventfds,
		sizeof(checkpoint->eventfds));
	checkpoint->agent_service_stream_index = -1;
	checkpoint->agent_startup = impl->agent_startup;
	/* Time spent holding a checkpoint is not receiver progress. */
	if (checkpoint->agent_startup.deadline_ms) {
		uint64_t now = guest_monotonic_ms(impl);
		uint64_t deadline = checkpoint->agent_startup.deadline_ms;
		if (deadline <= now)
			checkpoint->agent_startup = (arm32_agent_startup_t){0};
		else
			checkpoint->agent_startup.deadline_ms = deadline - now;
	}
	for (uint32_t fd = 0; fd < ARM32_LINUX_FD_MAX; fd++) {
		const arm32_fd_t *source = &impl->fds[fd];
		arm32_checkpoint_fd_t *destination = &checkpoint->fds[fd];
		destination->type = source->type;
		destination->file = source->file;
		destination->directory = source->directory;
		destination->eventfd = source->eventfd;
		destination->local_stream = source->local_stream;
		destination->flags = source->flags;
		destination->descriptor_flags = source->descriptor_flags;
		destination->inode = source->inode;
		destination->mode = source->mode;
		destination->file_origin = HOST_FS_NONE;
		destination->eventfd_index = -1;
		destination->local_stream_index = -1;
		for (uint32_t pending = 0;
		     pending < ARM32_SOCKET_BACKLOG_CAPACITY; pending++)
			destination->socket_pending_indices[pending] = -1;
		destination->file_position = -1;
		destination->socket_shutdown = source->socket_shutdown;
		destination->socket_bound = source->socket_bound;
		destination->socket_listening = source->socket_listening;
		destination->socket_domain = source->socket_domain;
		destination->socket_name_length = source->socket_name_length;
		destination->socket_pending_head = source->socket_pending_head;
		destination->socket_pending_size = source->socket_pending_size;
		destination->socket_send_buffer = source->socket_send_buffer;
		destination->socket_receive_buffer = source->socket_receive_buffer;
		destination->socket_local_address_length =
			source->socket_local_address_length;
		destination->socket_peer_address_length =
			source->socket_peer_address_length;
		memcpy(
			destination->socket_name, source->socket_name,
			sizeof(destination->socket_name));
		memcpy(
			destination->socket_local_address,
			source->socket_local_address,
			sizeof(destination->socket_local_address));
		memcpy(
			destination->socket_peer_address,
			source->socket_peer_address,
			sizeof(destination->socket_peer_address));
		memcpy(
			destination->guest_path, source->guest_path,
			sizeof(destination->guest_path));
		if (source->type == FD_HOST_FILE && source->file) {
			destination->file_position = fd_stream_tell(source);
			destination->file_metadata = source->file_metadata;
			if (destination->file_position < 0) {
				checkpoint_error(
					error, "cannot capture a guest file position");
				return -1;
			}
			host_metadata_t metadata;
			enum host_fs_origin origin = HOST_FS_NONE;
			char host[ARM32_LINUX_PATH_MAX];
			if (resolve_existing(
			        impl, source->guest_path, host, sizeof(host),
			        &metadata, &origin) != 0) {
				char relative[ARM32_LINUX_PATH_MAX];
				if (mutable_state_relative(
				        source->guest_path, relative,
				        sizeof(relative)) != 0)
					return -1;
				origin = HOST_FS_STATE;
			}
			destination->file_origin = (int32_t)origin;
		}
		if (source->type == FD_HOST_DIRECTORY && source->directory) {
			if (source->directory->position > source->directory->count) {
				checkpoint_error(
					error, "invalid guest directory cursor state");
				return -1;
			}
			destination->directory_count =
				source->directory->count;
			destination->directory_position =
				source->directory->position;
		}
		if (source->type == FD_HOST_DIRECTORY) {
			host_metadata_t metadata;
			enum host_fs_origin origin = HOST_FS_NONE;
			char host[ARM32_LINUX_PATH_MAX];
			if (resolve_existing(
			        impl, source->guest_path, host, sizeof(host),
			        &metadata, &origin) != 0)
				return -1;
			destination->file_origin = (int32_t)origin;
		}
		if (source->type == FD_EVENTFD && source->eventfd) {
			ptrdiff_t event_index =
				source->eventfd - impl->eventfds;
			if (event_index < 0 ||
			    event_index >= ARM32_LINUX_FD_MAX)
				return -1;
			destination->eventfd_index = (int32_t)event_index;
		}
		if (source->type == FD_HTTP_STREAM) {
			if (source->http_request_length > ARM32_HTTP_REQUEST_CAPACITY ||
			    (source->http_request_length && !source->http_request) ||
			    source->http_response_length > ARM32_HTTP_RESPONSE_CAPACITY ||
			    source->http_response_offset > source->http_response_length ||
			    (source->http_response_length && !source->http_response) ||
			    (!source->http_response_ready &&
			     (source->http_response_length ||
			      source->http_response_offset))) {
				checkpoint_error(error, "invalid loopback HTTP descriptor state");
				return -1;
			}
			if (source->socket_local_address_length >
			        sizeof(source->socket_local_address) ||
			    source->socket_peer_address_length >
			        sizeof(source->socket_peer_address)) {
				checkpoint_error(error, "invalid loopback HTTP socket address");
				return -1;
			}
			destination->http_response_ready =
				source->http_response_ready;
			if (source->http_request_length) {
				destination->http_request =
					(uint8_t *)malloc(source->http_request_length);
				if (!destination->http_request) {
					checkpoint_error(error, "cannot copy loopback HTTP request");
					return -1;
				}
				memcpy(
					destination->http_request, source->http_request,
					source->http_request_length);
				destination->http_request_length =
					source->http_request_length;
				checkpoint->payload_bytes += source->http_request_length;
			}
			if (source->http_response_length) {
				destination->http_response =
					(uint8_t *)malloc(source->http_response_length);
				if (!destination->http_response) {
					checkpoint_error(error, "cannot copy loopback HTTP response");
					return -1;
				}
				memcpy(
					destination->http_response, source->http_response,
					source->http_response_length);
				destination->http_response_length =
					source->http_response_length;
				destination->http_response_offset =
					source->http_response_offset;
				checkpoint->payload_bytes += source->http_response_length;
			}
		}
		if (source->gl_response_length) {
			if (!source->gl_response ||
			    source->gl_response_offset >
			        source->gl_response_length) {
				checkpoint_error(
					error, "invalid pending GL checkpoint response");
				return -1;
			}
			destination->gl_response =
				(uint8_t *)malloc(source->gl_response_length);
			if (!destination->gl_response) {
				checkpoint_error(
					error, "cannot copy pending GL checkpoint response");
				return -1;
			}
			memcpy(
				destination->gl_response, source->gl_response,
				source->gl_response_length);
			destination->gl_response_length =
				source->gl_response_length;
			destination->gl_response_offset =
				source->gl_response_offset;
			checkpoint->payload_bytes += source->gl_response_length;
		}
		if (source->type == FD_LOCAL_STREAM && source->local_stream &&
		    source->local_stream->pair) {
			int stream_index = checkpoint_capture_local_stream(
				checkpoint, source->local_stream->pair, error);
			if (stream_index < 0)
				return -1;
			destination->local_stream_index = stream_index;
			destination->local_stream_side = source->local_stream->side;
		}
		if (source->type == FD_LOCAL_SOCKET) {
			if (source->socket_pending_head >=
			        ARM32_SOCKET_BACKLOG_CAPACITY ||
			    source->socket_pending_size >
			        ARM32_SOCKET_BACKLOG_CAPACITY ||
			    source->socket_name_length > sizeof(source->socket_name)) {
				checkpoint_error(error, "invalid local listener state");
				return -1;
			}
			for (uint32_t pending = 0;
			     pending < ARM32_SOCKET_BACKLOG_CAPACITY; pending++) {
				arm32_local_stream_endpoint_t *endpoint =
					source->socket_pending[pending];
				if (!endpoint)
					continue;
				if (!endpoint->pair || endpoint->side > 1u) {
					checkpoint_error(
						error, "invalid pending local connection");
					return -1;
				}
				int stream_index = checkpoint_capture_local_stream(
					checkpoint, endpoint->pair, error);
				if (stream_index < 0)
					return -1;
				destination->socket_pending_indices[pending] =
					stream_index;
				destination->socket_pending_sides[pending] =
					endpoint->side;
			}
		}
	}
	if (impl->agent_service_endpoint) {
		if (!impl->agent_service_endpoint->pair ||
		    impl->agent_service_endpoint->side > 1u) {
			checkpoint_error(error, "invalid conagent stream state");
			return -1;
		}
		checkpoint->agent_service_stream_index =
			checkpoint_capture_local_stream(
				checkpoint, impl->agent_service_endpoint->pair, error);
		if (checkpoint->agent_service_stream_index < 0)
			return -1;
		checkpoint->agent_service_stream_side =
			impl->agent_service_endpoint->side;
	}
	memcpy(
		checkpoint->vfs_cwd, impl->vfs.cwd,
		sizeof(checkpoint->vfs_cwd));
	memcpy(
		checkpoint->vfs_mutable_modes, impl->vfs.mutable_modes,
		sizeof(checkpoint->vfs_mutable_modes));
	checkpoint->payload_bytes +=
		sizeof(checkpoint->eventfds) +
		sizeof(checkpoint->fds) +
		(uint64_t)checkpoint->local_stream_count *
			sizeof(checkpoint->local_streams[0]);
	return 0;
}

static void checkpoint_capture_kernel_scalars(
	arm32_linux_impl_t *impl,
	arm32_linux_checkpoint_t *checkpoint)
{
	checkpoint->brk_current = impl->brk_current;
	checkpoint->mmap_cursor = impl->mmap_cursor;
	checkpoint->next_tid = impl->next_tid;
	checkpoint->random_state = impl->random_state;
	checkpoint->fake_cycle_counter = impl->fake_cycle_counter;
	checkpoint->creation_mask = impl->creation_mask;
	memcpy(
		checkpoint->signal_handlers, impl->signal_handlers,
		sizeof(checkpoint->signal_handlers));
	checkpoint->pending_signals = atomic_load_explicit(
		&impl->pending_signals, memory_order_acquire);
	checkpoint->guest_monotonic_nanoseconds =
		guest_monotonic_nanoseconds(impl);
	checkpoint->guest_realtime_nanoseconds =
		guest_realtime_nanoseconds(impl);
	checkpoint->audio_tid = 0;
	checkpoint->timer = impl->timer;
	uint64_t now = checkpoint->guest_monotonic_nanoseconds;
	checkpoint->timer_remaining_nanoseconds =
		impl->timer.armed &&
		impl->timer.next_deadline_nanoseconds > now
			? impl->timer.next_deadline_nanoseconds - now : 0;
	memcpy(
		checkpoint->uart_termios, impl->uart_termios,
		sizeof(checkpoint->uart_termios));
	checkpoint->uart_modem_bits = impl->uart_modem_bits;
	memcpy(
		checkpoint->uart_serial, impl->uart_serial,
		sizeof(checkpoint->uart_serial));
	memcpy(
		checkpoint->vfs_cwd, impl->vfs.cwd,
		sizeof(checkpoint->vfs_cwd));
	memcpy(
		checkpoint->vfs_mutable_modes, impl->vfs.mutable_modes,
		sizeof(checkpoint->vfs_mutable_modes));
}

int arm32_linux_checkpoint_create(
	arm32_linux_t *linux,
	arm32_linux_checkpoint_t **out_checkpoint,
	arm32_linux_checkpoint_extension_fn extension,
	void *extension_user,
	const char **error)
{
	if (error)
		*error = NULL;
	if (!linux || !out_checkpoint) {
		checkpoint_error(error, "invalid ARM32 checkpoint request");
		return -1;
	}
	*out_checkpoint = NULL;
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->main_thread) {
		checkpoint_error(error, "ARM32 guest is not running");
		return -1;
	}
	arm32_linux_checkpoint_t *checkpoint =
		(arm32_linux_checkpoint_t *)calloc(1, sizeof(*checkpoint));
	if (!checkpoint) {
		checkpoint_error(error, "cannot allocate ARM32 checkpoint");
		return -1;
	}
	checkpoint->owner = impl;

	if (checkpoint_begin(impl, error) != 0) {
		arm32_linux_checkpoint_destroy(checkpoint);
		return -1;
	}
	reap_finished_children(impl, NULL);
	int result = 0;
	if (impl->stop_requested || impl->fault_error != KIKI_CPU_OK) {
		checkpoint_error(error, "cannot checkpoint a stopping ARM32 guest");
		result = -1;
	} else if (impl->debug_guest_call.state != ARM32_DEBUG_GUEST_CALL_IDLE) {
		checkpoint_error(
			error, "cannot checkpoint an in-flight diagnostic guest call");
		result = -1;
	} else if (checkpoint_capture_threads(
		           impl, checkpoint, error) != 0 ||
	           checkpoint_capture_regions(
		           impl, checkpoint, error) != 0 ||
	           checkpoint_capture_fds(
		           impl, checkpoint, error) != 0) {
		result = -1;
	} else {
		checkpoint_capture_kernel_scalars(impl, checkpoint);
		if (extension && extension(extension_user, 0) != 0) {
			checkpoint_error(
				error, "host-device checkpoint capture failed");
			result = -1;
		}
	}
	checkpoint_end(impl);

	if (result != 0) {
		arm32_linux_checkpoint_destroy(checkpoint);
		return -1;
	}
	*out_checkpoint = checkpoint;
	return 0;
}

static int checkpoint_stable_region_matches(
	const arm32_linux_impl_t *impl,
	const arm32_checkpoint_region_t *saved)
{
	const guest_mem_t *memory = NULL;
	const uint8_t *protections = NULL;
	const void *backing = NULL;
	if (saved->kind == ARM32_CHECKPOINT_REGION_FIXED) {
		if (saved->index >= impl->fixed_region_count)
			return 0;
		const arm32_fixed_region_t *fixed =
			&impl->fixed_regions[saved->index];
		memory = fixed->region.memory;
		protections = fixed->page_protections;
		backing = memory;
	} else if (saved->kind == ARM32_CHECKPOINT_REGION_HEAP) {
		if (saved->index != 0 || saved->committed_pages > saved->page_count)
			return 0;
		memory = &impl->heap;
		protections = impl->heap_page_protections;
		backing = &impl->heap;
	} else {
		return 0;
	}
	if (!memory || memory->base != saved->base ||
	    memory->size != saved->size || memory->host != saved->host ||
	    backing != saved->backing || !protections)
		return 0;
	return 1;
}

static int checkpoint_validate_stable_regions(
	const arm32_linux_impl_t *impl,
	const arm32_linux_checkpoint_t *checkpoint)
{
	uint32_t stable_regions = 0;
	for (uint32_t index = 0; index < checkpoint->region_count; index++) {
		const arm32_checkpoint_region_t *saved =
			&checkpoint->regions[index];
		if (saved->kind == ARM32_CHECKPOINT_REGION_MAPPING)
			continue;
		stable_regions++;
		if (!checkpoint_stable_region_matches(impl, saved))
			return -1;
	}
	return stable_regions == impl->fixed_region_count + 1u ? 0 : -1;
}

static void checkpoint_release_prepared_mappings(
	arm32_mapping_t *prepared)
{
	if (!prepared)
		return;
	for (uint32_t index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
		arm32_mapping_t *mapping = &prepared[index];
		if (!mapping->active)
			continue;
		release_mapping_backing(mapping);
		free(mapping->page_protections);
		free(mapping->page_present);
		memset(mapping, 0, sizeof(*mapping));
	}
}

static int checkpoint_prepare_mappings(
	const arm32_linux_checkpoint_t *checkpoint,
	arm32_mapping_t *prepared)
{
	if (!checkpoint || !prepared)
		return -1;
	for (uint32_t region = 0; region < checkpoint->region_count; region++) {
		const arm32_checkpoint_region_t *saved =
			&checkpoint->regions[region];
		if (saved->kind != ARM32_CHECKPOINT_REGION_MAPPING)
			continue;
		if (saved->index >= ARM32_LINUX_MAP_MAX ||
		    prepared[saved->index].active || !saved->backing ||
		    !saved->page_protections || !saved->page_present ||
		    !saved->size ||
		    saved->page_count != saved->size / ARM32_PAGE_SIZE)
			return -1;
		arm32_mapping_t *mapping = &prepared[saved->index];
		arm32_mapping_backing_t *backing =
			(arm32_mapping_backing_t *)saved->backing;
		memset(mapping, 0, sizeof(*mapping));
		if (set_mapping_view(
		        mapping, backing, saved->base, saved->size) != 0)
			return -1;
		mapping->page_protections =
			(uint8_t *)malloc(saved->page_count);
		mapping->page_present =
			(uint8_t *)malloc(saved->page_count);
		if (!mapping->page_protections ||
		    !mapping->page_present) {
			free(mapping->page_protections);
			free(mapping->page_present);
			memset(mapping, 0, sizeof(*mapping));
			return -1;
		}
		memcpy(
			mapping->page_protections,
			saved->page_protections, saved->page_count);
		memcpy(
			mapping->page_present,
			saved->page_present, saved->page_count);
		for (uint32_t page = 0; page < saved->page_count; page++)
			if (mapping->page_present[page])
				mapping->present_page_count++;
		mapping->protection_edits_since_compaction = 0;
		mapping->active = 1;
		retain_mapping_backing(backing);
	}
	return 0;
}

static int checkpoint_attach_restored_memory(
	arm32_linux_impl_t *impl, arm32_linux_thread_t *thread)
{
	if (reserve_process_memory_region_headroom(impl, thread->cpu) != 0)
		return -1;
	for (size_t index = 0; index < impl->fixed_region_count; index++) {
		const arm32_fixed_region_t *fixed =
			&impl->fixed_regions[index];
		if (attach_memory_with_page_protections(
		        thread->cpu, fixed->region.memory,
		        fixed->page_protections) != 0)
			return -1;
	}
	if (impl->heap_committed_size) {
		guest_mem_t heap_view = impl->heap;
		heap_view.size = impl->heap_committed_size;
		if (attach_memory_with_page_protections(
		        thread->cpu, &heap_view,
		        impl->heap_page_protections) != 0)
			return -1;
	}
	for (uint32_t index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
		const arm32_mapping_t *mapping = &impl->mappings[index];
		if (!mapping->active)
			continue;
		if (attach_memory_with_page_protections(
		        thread->cpu, &mapping->memory,
		        mapping->page_protections) != 0)
			return -1;
	}
	return 0;
}

static int checkpoint_restore_region_topology(
	arm32_linux_impl_t *impl,
	const arm32_linux_checkpoint_t *checkpoint,
	arm32_mapping_t *prepared)
{
	for (arm32_linux_thread_t *thread = impl->threads; thread;
	     thread = thread->next) {
		for (uint32_t index = 0; index < ARM32_LINUX_MAP_MAX;
		     index++) {
			const arm32_mapping_t *mapping =
				&impl->mappings[index];
			if (mapping->active &&
			    clear_mapping_view_from_engine(
				    thread->cpu, mapping->base,
				    mapping->size) != 0)
				return -1;
		}
		for (size_t index = 0; index < impl->fixed_region_count;
		     index++) {
			const guest_mem_t *memory =
				impl->fixed_regions[index].region.memory;
			if (clear_mapping_view_from_engine(
			        thread->cpu, memory->base,
			        (uint32_t)memory->size) != 0)
				return -1;
		}
		if (impl->heap_committed_size &&
		    clear_mapping_view_from_engine(
		        thread->cpu, impl->heap.base,
		        (uint32_t)impl->heap_committed_size) != 0)
			return -1;
		if (impl->shared_address_space)
			break;
	}
	for (uint32_t index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
		arm32_mapping_t *mapping = &impl->mappings[index];
		if (!mapping->active)
			continue;
		release_mapping_backing(mapping);
		free(mapping->page_protections);
		free(mapping->page_present);
		memset(mapping, 0, sizeof(*mapping));
	}
	for (uint32_t region = 0; region < checkpoint->region_count; region++) {
		const arm32_checkpoint_region_t *saved =
			&checkpoint->regions[region];
		if (saved->kind == ARM32_CHECKPOINT_REGION_FIXED) {
			memcpy(
				impl->fixed_regions[saved->index]
					.page_protections,
				saved->page_protections,
				saved->page_count);
		} else if (saved->kind ==
		           ARM32_CHECKPOINT_REGION_HEAP) {
			size_t target_committed =
				(size_t)saved->committed_pages * ARM32_PAGE_SIZE;
			if (guest_mem_set_committed(&impl->heap, target_committed) != 0)
				return -1;
			impl->heap_committed_size = target_committed;
			memcpy(
				impl->heap_page_protections,
				saved->page_protections,
				saved->page_count);
		}
	}
	for (uint32_t index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
		if (!prepared[index].active)
			continue;
		impl->mappings[index] = prepared[index];
		memset(&prepared[index], 0, sizeof(prepared[index]));
	}
	for (arm32_linux_thread_t *thread = impl->threads; thread;
	     thread = thread->next) {
		if (checkpoint_attach_restored_memory(impl, thread) != 0)
			return -1;
		if (impl->shared_address_space)
			break;
	}
	return 0;
}

static void checkpoint_release_prepared_threads(
	const arm32_linux_checkpoint_t *checkpoint,
	arm32_linux_thread_t **prepared,
	uint8_t *owned)
{
	if (!prepared)
		return;
	for (uint32_t index = 0; index < checkpoint->thread_count; index++) {
		if (owned[index] && prepared[index])
			destroy_child(prepared[index]);
		prepared[index] = NULL;
		owned[index] = 0;
	}
}

static int checkpoint_prepare_threads(
	arm32_linux_impl_t *impl,
	const arm32_linux_checkpoint_t *checkpoint,
	arm32_linux_thread_t **prepared,
	uint8_t *owned,
	const char **error)
{
	uint32_t main_count = 0;
	for (uint32_t index = 0; index < checkpoint->thread_count; index++) {
		const arm32_checkpoint_thread_t *saved =
			&checkpoint->threads[index];
		if (saved->is_main) {
			main_count++;
			if (!impl->main_thread ||
			    impl->main_thread->tid != saved->tid) {
				checkpoint_error(
					error, "checkpoint main guest thread changed");
				return -1;
			}
			prepared[index] = impl->main_thread;
			continue;
		}
		arm32_linux_thread_t *thread =
			(arm32_linux_thread_t *)calloc(1, sizeof(*thread));
		if (!thread) {
			checkpoint_error(
				error, "cannot allocate restored guest thread");
			return -1;
		}
		prepared[index] = thread;
		owned[index] = 1;
		thread->process = impl;
		thread->tid = saved->tid;
		thread->last_syscall = UINT32_MAX;
		thread->checkpoint_context_restored = 1;
		init_thread_fast_counters(thread);
		host_cond_init(&thread->futex_waiter.cond);
		thread->futex_waiter.cond_initialized = 1;
		host_cond_init(&thread->io_cond);
		thread->io_cond_initialized = 1;
		if (kiki_cpu_create_model(impl->cpu_domain, KIKI_CPU_ARMV7,
		        &thread->cpu) != KIKI_CPU_OK) {
			checkpoint_error(error, "cannot open a restored guest CPU engine");
			return -1;
		}
		thread->owns_cpu = 1;

		const char *setup_error = NULL;
		if (install_thread_hooks(thread, &setup_error) != 0) {
			checkpoint_error(error, setup_error ? setup_error :
				"cannot configure a restored guest CPU engine");
			return -1;
		}
	}
	if (main_count != 1u) {
		checkpoint_error(
			error, "checkpoint has an invalid main guest thread");
		return -1;
	}
	return 0;
}

static void checkpoint_reuse_current_threads(
	arm32_linux_impl_t *impl,
	const arm32_linux_checkpoint_t *checkpoint,
	arm32_linux_thread_t **prepared,
	uint8_t *owned)
{
	for (uint32_t index = 0; index < checkpoint->thread_count; index++) {
		const arm32_checkpoint_thread_t *saved =
			&checkpoint->threads[index];
		if (saved->is_main)
			continue;
		for (arm32_linux_thread_t *thread = impl->threads; thread;
		     thread = thread->next) {
			if (thread->done || thread->reapable ||
			    thread->tid != saved->tid ||
			    thread->cpu != saved->cpu)
				continue;
			if (owned[index] && prepared[index])
				destroy_child(prepared[index]);
			prepared[index] = thread;
			owned[index] = 0;
			break;
		}
	}
}

static int checkpoint_attach_prepared_threads(
	arm32_linux_impl_t *impl,
	const arm32_linux_checkpoint_t *checkpoint,
	arm32_linux_thread_t **prepared,
	const uint8_t *owned)
{
	for (uint32_t index = 0; index < checkpoint->thread_count; index++) {
		if (!owned[index])
			continue;
		if (!prepared[index] ||
		    attach_process_memory(prepared[index]) != 0)
			return -1;
	}
	return 0;
}

static void checkpoint_retire_current_children(
	arm32_linux_impl_t *impl,
	const arm32_linux_checkpoint_t *checkpoint,
	arm32_linux_thread_t **prepared)
{
	host_mutex_lock(&impl->state_lock);
	for (arm32_linux_thread_t *thread = impl->threads; thread;
	     thread = thread->next) {
		int retained = thread->is_main;
		for (uint32_t index = 0;
		     !retained && index < checkpoint->thread_count; index++)
			retained = prepared[index] == thread;
		if (!retained)
			thread->checkpoint_retire = 1;
	}
	signal_execution_state_locked(impl);
	host_mutex_unlock(&impl->state_lock);

	/* Retiring workers are parked outside the process BQL. Release it while
	 * joining so they can observe the retirement request without running guest
	 * code or applying clear_tid/futex exit side effects to restored memory. */
	bql_unlock(impl);
	for (arm32_linux_thread_t *thread = impl->threads; thread;
	     thread = thread->next) {
		if (thread->checkpoint_retire && thread->host_thread) {
			host_thread_join(thread->host_thread);
			thread->host_thread = NULL;
		}
	}
	bql_lock(impl, __func__, 0, UINT32_MAX, 0);

	arm32_linux_thread_t *detached = NULL;
	arm32_linux_thread_t *retained_head = NULL;
	arm32_linux_thread_t *retained_tail = NULL;
	uint32_t retained_count = 0;
	host_mutex_lock(&impl->state_lock);
	arm32_linux_thread_t *thread = impl->threads;
	while (thread) {
		arm32_linux_thread_t *next = thread->next;
		thread->next = NULL;
		if (thread->checkpoint_retire) {
			transfer_thread_fast_counters_locked(impl, thread);
			set_thread_state_locked(
				thread, 0, ARM32_LINUX_THREAD_WAIT_NONE);
			thread->next = detached;
			detached = thread;
		} else {
			if (!retained_head)
				retained_head = thread;
			else
				retained_tail->next = thread;
			retained_tail = thread;
			retained_count++;
		}
		thread = next;
	}
	impl->threads = retained_head;
	impl->thread_count = retained_count;
	host_mutex_unlock(&impl->state_lock);
	while (detached) {
		arm32_linux_thread_t *next = detached->next;
		destroy_child(detached);
		detached = next;
	}
}

static int checkpoint_install_prepared_threads(
	arm32_linux_impl_t *impl,
	const arm32_linux_checkpoint_t *checkpoint,
	arm32_linux_thread_t **prepared,
	uint8_t *owned)
{
	arm32_linux_thread_t *head = NULL;
	arm32_linux_thread_t *tail = NULL;
	host_mutex_lock(&impl->state_lock);
	impl->runnable_threads = 0;
	impl->waiting_threads = 0;
	impl->done_threads = 0;
	for (uint32_t index = 0; index < checkpoint->thread_count; index++) {
		arm32_linux_thread_t *thread = prepared[index];
		if (!thread) {
			host_mutex_unlock(&impl->state_lock);
			return -1;
		}
		thread->next = NULL;
		thread->done = 0;
		thread->reapable = 0;
		thread->checkpoint_retire = 0;
		thread->diagnostic_state = ARM32_LINUX_THREAD_RUNNABLE;
		thread->diagnostic_wait_reason =
			ARM32_LINUX_THREAD_WAIT_NONE;
		impl->runnable_threads++;
		if (!head)
			head = thread;
		else
			tail->next = thread;
		tail = thread;
		if (!checkpoint->threads[index].is_main)
			owned[index] = 0;
	}
	impl->threads = head;
	impl->thread_count = checkpoint->thread_count;
	if (impl->thread_count > impl->thread_high_water)
		impl->thread_high_water = impl->thread_count;
	host_mutex_unlock(&impl->state_lock);
	return 0;
}

static int checkpoint_start_restored_children(
	arm32_linux_impl_t *impl)
{
	for (arm32_linux_thread_t *thread = impl->threads; thread;
	     thread = thread->next) {
		if (thread->is_main || thread->host_thread)
			continue;
		host_thread_error_t thread_error;
		thread->host_thread = host_thread_create_with_error(
			child_thread_entry, thread, &thread_error);
		if (!thread->host_thread)
			return -1;
	}
	return 0;
}

static void checkpoint_release_prepared_fds(
	arm32_fd_t *prepared,
	arm32_local_stream_pair_t **local_streams)
{
	if (prepared) {
		for (uint32_t fd = 0; fd < ARM32_LINUX_FD_MAX; fd++) {
			if (prepared[fd].type == FD_HOST_FILE &&
			    prepared[fd].file)
				fclose(prepared[fd].file);
			else if (prepared[fd].type == FD_HOST_DIRECTORY &&
			         prepared[fd].directory)
				destroy_directory(prepared[fd].directory);
			else if (prepared[fd].type == FD_HTTP_STREAM)
				release_http_stream(&prepared[fd]);
			release_gl_response(&prepared[fd]);
		}
		free(prepared);
	}
	if (local_streams) {
		for (uint32_t index = 0;
		     index < ARM32_LINUX_FD_MAX / 2u; index++) {
			if (local_streams[index]) {
				free(local_streams[index]->incoming[0].expanded);
				free(local_streams[index]->incoming[1].expanded);
			}
			free(local_streams[index]);
		}
	}
}

static void checkpoint_trace_reconciliation(
	const arm32_linux_impl_t *impl,
	const arm32_linux_checkpoint_t *checkpoint)
{
	if (!checkpoint_trace_enabled())
		return;
	for (uint32_t index = 0; index < checkpoint->thread_count; index++) {
		const arm32_checkpoint_thread_t *saved =
			&checkpoint->threads[index];
		int reused = 0;
		for (const arm32_linux_thread_t *thread = impl->threads;
		     thread; thread = thread->next)
			if (!thread->done && !thread->reapable &&
			    thread->tid == saved->tid &&
			    thread->cpu == saved->cpu) {
				reused = 1;
				break;
			}
		fprintf(
			stderr,
			"[arm32-checkpoint] thread tid=%u name=%s action=%s\n",
			saved->tid, saved->name,
			reused ? "reuse" : "rebuild");
	}
	for (uint32_t fd = 0; fd < ARM32_LINUX_FD_MAX; fd++) {
		const arm32_fd_t *current = &impl->fds[fd];
		const arm32_checkpoint_fd_t *saved =
			&checkpoint->fds[fd];
		if (current->type == saved->type &&
		    strcmp(current->guest_path, saved->guest_path) == 0)
			continue;
		fprintf(
			stderr,
			"[arm32-checkpoint] fd=%u current=%d:%s saved=%d:%s\n",
			fd, current->type, current->guest_path,
			saved->type, saved->guest_path);
	}
}

static FILE *checkpoint_open_saved_file(
	arm32_linux_impl_t *impl,
	const arm32_checkpoint_fd_t *saved, kiki_host_fs_extent_t *extent)
{
	memset(extent, 0, sizeof(*extent));
	uint32_t access_mode = saved->flags & 3u;
	const char *mode = access_mode == 0 ? "rb" : "r+b";
	if (saved->file_origin == HOST_FS_STATE) {
		char relative[ARM32_LINUX_PATH_MAX];
		if (mutable_state_relative(
		        saved->guest_path, relative,
		        sizeof(relative)) != 0)
			return NULL;
		return kiki_host_fs_open(
			&impl->vfs.state_fs, relative, 0, mode);
	}
	if (saved->file_origin != HOST_FS_GAME &&
	    saved->file_origin != HOST_FS_SYSROOT)
		return NULL;
	return open_existing(
		impl, saved->guest_path,
		(enum host_fs_origin)saved->file_origin, mode, extent);
}

static int checkpoint_restore_local_stream_buffer(
	arm32_local_stream_buffer_t *destination,
	const arm32_local_stream_buffer_t *saved)
{
	if (!destination || !saved ||
	    saved->size > local_stream_buffer_capacity(saved) ||
	    saved->head >= local_stream_buffer_capacity(saved))
		return -1;
	*destination = *saved;
	destination->expanded = NULL;
	if (!saved->expanded)
		return 0;
	if (saved->capacity <= ARM32_SOCKET_BUFFER_CAPACITY)
		return -1;
	destination->expanded = (uint8_t *)malloc(saved->capacity);
	if (!destination->expanded)
		return -1;
	memcpy(destination->expanded, saved->expanded, saved->capacity);
	return 0;
}

static int checkpoint_prepare_fds(
	arm32_linux_impl_t *impl,
	const arm32_linux_checkpoint_t *checkpoint,
	arm32_fd_t **out_prepared,
	arm32_local_stream_pair_t **local_streams,
	const char **error)
{
	arm32_fd_t *prepared = (arm32_fd_t *)calloc(
		ARM32_LINUX_FD_MAX, sizeof(*prepared));
	if (!prepared) {
		checkpoint_error(
			error, "cannot allocate restored descriptor table");
		return -1;
	}
	*out_prepared = prepared;
	if ((checkpoint->agent_service_stream_index >= 0 &&
	     (checkpoint->agent_service_stream_index >=
	          (int32_t)checkpoint->local_stream_count ||
	      checkpoint->agent_service_stream_side > 1u)) ||
	    checkpoint->agent_service_stream_index < -1) {
		checkpoint_error(error, "invalid checkpoint conagent stream");
		return -1;
	}
	for (uint32_t index = 0;
	     index < checkpoint->local_stream_count; index++) {
		const arm32_checkpoint_local_stream_t *saved =
			&checkpoint->local_streams[index];
		arm32_local_stream_pair_t *pair =
			(arm32_local_stream_pair_t *)calloc(1, sizeof(*pair));
		if (!pair) {
			checkpoint_error(
				error, "cannot allocate restored local stream");
			return -1;
		}
		local_streams[index] = pair;
		for (uint32_t side = 0; side < 2u; side++) {
			pair->endpoints[side].pair = pair;
			pair->endpoints[side].references =
				saved->references[side];
			pair->endpoints[side].status_flags =
				saved->status_flags[side];
			pair->endpoints[side].side = saved->sides[side];
			pair->endpoints[side].shutdown = saved->shutdown[side];
			if (checkpoint_restore_local_stream_buffer(
			        &pair->incoming[side], &saved->incoming[side]) != 0) {
				checkpoint_error(
					error, "cannot restore local-stream buffer");
				return -1;
			}
		}
	}
	for (uint32_t fd = 0; fd < ARM32_LINUX_FD_MAX; fd++) {
		const arm32_checkpoint_fd_t *saved =
			&checkpoint->fds[fd];
		arm32_fd_t *destination = &prepared[fd];
		destination->type = saved->type;
		destination->flags = saved->flags;
		destination->descriptor_flags =
			saved->descriptor_flags;
		destination->inode = saved->inode;
		destination->mode = saved->mode;
		destination->socket_shutdown = saved->socket_shutdown;
		destination->socket_bound = saved->socket_bound;
		destination->socket_listening = saved->socket_listening;
		destination->socket_domain = saved->socket_domain;
		destination->socket_name_length = saved->socket_name_length;
		destination->socket_pending_head = saved->socket_pending_head;
		destination->socket_pending_size = saved->socket_pending_size;
		destination->socket_send_buffer = saved->socket_send_buffer;
		destination->socket_receive_buffer = saved->socket_receive_buffer;
		destination->socket_local_address_length =
			saved->socket_local_address_length;
		destination->socket_peer_address_length =
			saved->socket_peer_address_length;
		memcpy(
			destination->socket_name, saved->socket_name,
			sizeof(destination->socket_name));
		memcpy(
			destination->socket_local_address,
			saved->socket_local_address,
			sizeof(destination->socket_local_address));
		memcpy(
			destination->socket_peer_address,
			saved->socket_peer_address,
			sizeof(destination->socket_peer_address));
		memcpy(
			destination->guest_path, saved->guest_path,
			sizeof(destination->guest_path));
		switch (saved->type) {
		case FD_HOST_FILE:
			/* Host files cannot alias in this kernel: sys_dup rejects owned
			 * host streams, F_DUPFD/dup2 are unsupported, and clone threads
			 * share this one table. Reopening per slot therefore preserves
			 * every representable open-file topology. */
			destination->file = checkpoint_open_saved_file(
				impl, saved, &destination->file_extent);
			destination->file_metadata = saved->file_metadata;
			if (!destination->file ||
			    fd_stream_seek(
				    destination, saved->file_position, SEEK_SET) != 0) {
				checkpoint_error(
					error, "cannot reopen a checkpoint guest file");
				return -1;
			}
			break;
		case FD_HOST_DIRECTORY:
			if (open_directory(
			        impl, saved->guest_path,
			        (enum host_fs_origin)saved->file_origin,
			        &destination->directory) != 0 ||
			    !destination->directory) {
				checkpoint_error(
					error, "cannot reopen a checkpoint guest directory");
				return -1;
			}
			if (saved->directory_position >
			    saved->directory_count) {
				checkpoint_error(
					error, "invalid checkpoint guest directory cursor");
				return -1;
			}
			while (destination->directory->count <
			       saved->directory_count) {
				int32_t materialized =
					guest_vfs_directory_materialize_next(
						destination->directory);
				if (materialized <= 0) {
					checkpoint_error(
						error,
						"cannot restore a checkpoint guest directory cursor");
					return -1;
				}
			}
			destination->directory->position =
				saved->directory_position;
			break;
		case FD_STDIN:
			destination->file = stdin;
			break;
		case FD_STDOUT:
			destination->file = stdout;
			break;
		case FD_STDERR:
			destination->file = stderr;
			break;
		case FD_EVENTFD:
			if (saved->eventfd_index < 0 ||
			    saved->eventfd_index >= ARM32_LINUX_FD_MAX) {
				checkpoint_error(
					error, "invalid checkpoint event descriptor");
				return -1;
			}
			break;
		case FD_HTTP_STREAM:
			if (saved->http_request_length > ARM32_HTTP_REQUEST_CAPACITY ||
			    (saved->http_request_length && !saved->http_request) ||
			    saved->http_response_length > ARM32_HTTP_RESPONSE_CAPACITY ||
			    saved->http_response_offset > saved->http_response_length ||
			    (saved->http_response_length && !saved->http_response) ||
			    (!saved->http_response_ready &&
			     (saved->http_response_length || saved->http_response_offset)) ||
			    saved->socket_local_address_length >
			        sizeof(saved->socket_local_address) ||
			    saved->socket_peer_address_length >
			        sizeof(saved->socket_peer_address)) {
				checkpoint_error(error, "invalid checkpoint loopback HTTP descriptor");
				return -1;
			}
			if (saved->http_request_length) {
				destination->http_request =
					(uint8_t *)malloc(saved->http_request_length);
				if (!destination->http_request) {
					checkpoint_error(error, "cannot restore loopback HTTP request");
					return -1;
				}
				memcpy(
					destination->http_request, saved->http_request,
					saved->http_request_length);
				destination->http_request_length =
					saved->http_request_length;
			}
			if (saved->http_response_length) {
				destination->http_response =
					(uint8_t *)malloc(saved->http_response_length);
				if (!destination->http_response) {
					checkpoint_error(error, "cannot restore loopback HTTP response");
					return -1;
				}
				memcpy(
					destination->http_response, saved->http_response,
					saved->http_response_length);
				destination->http_response_length =
					saved->http_response_length;
				destination->http_response_offset =
					saved->http_response_offset;
			}
			destination->http_response_ready =
				saved->http_response_ready;
			break;
		case FD_LOCAL_STREAM:
			if (saved->local_stream_index < 0 ||
			    saved->local_stream_index >=
			        (int32_t)checkpoint->local_stream_count ||
			    saved->local_stream_side > 1u ||
			    !local_streams[saved->local_stream_index]) {
				checkpoint_error(
					error, "invalid checkpoint local-stream descriptor");
				return -1;
			}
			destination->local_stream =
				&local_streams[saved->local_stream_index]
					->endpoints[saved->local_stream_side];
			break;
		case FD_LOCAL_SOCKET:
			if (saved->socket_pending_head >=
			        ARM32_SOCKET_BACKLOG_CAPACITY ||
			    saved->socket_pending_size >
			        ARM32_SOCKET_BACKLOG_CAPACITY ||
			    saved->socket_name_length > sizeof(saved->socket_name)) {
				checkpoint_error(
					error, "invalid checkpoint local listener");
				return -1;
			}
			for (uint32_t pending = 0;
			     pending < ARM32_SOCKET_BACKLOG_CAPACITY; pending++) {
				int32_t stream_index =
					saved->socket_pending_indices[pending];
				if (stream_index < 0)
					continue;
				if (stream_index >=
				        (int32_t)checkpoint->local_stream_count ||
				    saved->socket_pending_sides[pending] > 1u ||
				    !local_streams[stream_index]) {
					checkpoint_error(
						error, "invalid checkpoint pending connection");
					return -1;
				}
				destination->socket_pending[pending] =
					&local_streams[stream_index]->endpoints[
						saved->socket_pending_sides[pending]];
			}
			break;
		default:
			break;
		}
	}
	return 0;
}

static int checkpoint_prepare_gl_responses(
	const arm32_linux_checkpoint_t *checkpoint,
	uint8_t **replacements)
{
	for (uint32_t fd = 0; fd < ARM32_LINUX_FD_MAX; fd++) {
		replacements[fd] = NULL;
		size_t length = checkpoint->fds[fd].gl_response_length;
		if (!length)
			continue;
		replacements[fd] = (uint8_t *)malloc(length);
		if (!replacements[fd]) {
			for (uint32_t prior = 0; prior < fd; prior++)
				free(replacements[prior]);
			return -1;
		}
		memcpy(
			replacements[fd], checkpoint->fds[fd].gl_response,
			length);
	}
	return 0;
}

static void checkpoint_release_gl_responses(
	uint8_t **replacements)
{
	for (uint32_t fd = 0; fd < ARM32_LINUX_FD_MAX; fd++)
		free(replacements[fd]);
}

static int checkpoint_restore_fds(
	arm32_linux_impl_t *impl,
	const arm32_linux_checkpoint_t *checkpoint,
	arm32_fd_t *prepared,
	arm32_local_stream_pair_t **local_streams,
	uint8_t **gl_replacements)
{
	/* Slots 0..2 are immutable standard streams: sys_close is a no-op there,
	 * allocation starts at 3, and dup2 is unsupported. They never carry an
	 * owned object that this replacement could leak. */
	for (uint32_t fd = 3; fd < ARM32_LINUX_FD_MAX; fd++)
		if (impl->fds[fd].type != FD_UNUSED &&
		    sys_close(impl, (int)fd) != 0)
			return -1;
	release_local_stream(impl->agent_service_endpoint);
	impl->agent_service_endpoint = NULL;
	memcpy(
		impl->eventfds, checkpoint->eventfds,
		sizeof(checkpoint->eventfds));
	for (uint32_t fd = 0; fd < ARM32_LINUX_FD_MAX; fd++) {
		const arm32_checkpoint_fd_t *saved = &checkpoint->fds[fd];
		impl->fds[fd] = prepared[fd];
		memset(&prepared[fd], 0, sizeof(prepared[fd]));
		if (saved->type == FD_EVENTFD)
			impl->fds[fd].eventfd =
				&impl->eventfds[saved->eventfd_index];
		impl->fds[fd].gl_response = gl_replacements[fd];
		impl->fds[fd].gl_response_length =
			saved->gl_response_length;
		impl->fds[fd].gl_response_offset =
			saved->gl_response_offset;
		gl_replacements[fd] = NULL;
	}
	impl->agent_startup = checkpoint->agent_startup;
	if (impl->agent_startup.deadline_ms)
		impl->agent_startup.deadline_ms +=
			checkpoint->guest_monotonic_nanoseconds / UINT64_C(1000000);
	arm32_local_stream_pair_t *agent_pair =
		checkpoint->agent_service_stream_index >= 0
			? local_streams[checkpoint->agent_service_stream_index]
			: NULL;
	for (uint32_t index = 0;
	     index < checkpoint->local_stream_count; index++)
		local_streams[index] = NULL;
	if (agent_pair)
		impl->agent_service_endpoint =
			&agent_pair->endpoints[
				checkpoint->agent_service_stream_side];
	memcpy(
		impl->vfs.cwd, checkpoint->vfs_cwd,
		sizeof(checkpoint->vfs_cwd));
	memcpy(
		impl->vfs.mutable_modes, checkpoint->vfs_mutable_modes,
		sizeof(checkpoint->vfs_mutable_modes));
	return 0;
}

static int checkpoint_restore_execution(
	arm32_linux_impl_t *impl,
	const arm32_linux_checkpoint_t *checkpoint)
{
	for (uint32_t page = 0;
	     page < checkpoint->writable_page_count; page++)
		memcpy(
			checkpoint->page_hosts[page],
			checkpoint->page_data +
				(size_t)page * ARM32_PAGE_SIZE,
			ARM32_PAGE_SIZE);

	uint32_t index = 0;
	for (arm32_linux_thread_t *thread = impl->threads; thread;
	     thread = thread->next, index++) {
		if (index >= checkpoint->thread_count)
			return -1;
		const arm32_checkpoint_thread_t *saved =
			&checkpoint->threads[index];
		if (thread->tid != saved->tid ||
		    thread->is_main != saved->is_main ||
		    kiki_cpu_state_restore(thread->cpu, saved->context, 0) != KIKI_CPU_OK)
			return -1;
		if (saved->checkpoint_syscall_restart_pending) {
			if (checkpoint_restart_syscall(thread->cpu, saved) != 0)
				return -1;
		} else if (saved->resume_thumb) {
			uint32_t restored_cpsr = 0;
			if (kiki_cpu_read_register(
				thread->cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &restored_cpsr,
				sizeof(restored_cpsr)) !=
			        KIKI_CPU_OK)
				return -1;
			restored_cpsr |= 0x20u;
			if (kiki_cpu_write_register(
				thread->cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &restored_cpsr,
				sizeof(restored_cpsr)) !=
			        KIKI_CPU_OK)
				return -1;
		}
		if (kiki_cpu_flush(thread->cpu) != KIKI_CPU_OK)
			return -1;
		(void)kiki_cpu_clear_exclusive(thread->cpu);
		thread->clear_tid = saved->clear_tid;
		thread->robust_list = saved->robust_list;
		thread->scheduler_policy = saved->scheduler_policy;
		thread->scheduler_priority = saved->scheduler_priority;
		thread->start_pc = saved->start_pc;
		thread->start_thumb = saved->start_thumb;
		thread->current_pc = saved->current_pc;
		thread->last_pc = saved->last_pc;
		thread->last_syscall = saved->last_syscall;
		memcpy(thread->name, saved->name, sizeof(thread->name));
		thread->run_error = KIKI_CPU_OK;
	}
	if (index != checkpoint->thread_count)
		return -1;
	impl->brk_current = checkpoint->brk_current;
	impl->mmap_cursor = checkpoint->mmap_cursor;
	impl->next_tid = checkpoint->next_tid;
	impl->random_state = checkpoint->random_state;
	impl->fake_cycle_counter = checkpoint->fake_cycle_counter;
	impl->creation_mask = checkpoint->creation_mask;
	memcpy(
		impl->signal_handlers, checkpoint->signal_handlers,
		sizeof(impl->signal_handlers));
	atomic_store_explicit(
		&impl->pending_signals, checkpoint->pending_signals,
		memory_order_release);
	impl->guest_monotonic_origin_host_ns =
		guest_clock_host_nanoseconds(impl);
	impl->guest_monotonic_origin_value_ns =
		checkpoint->guest_monotonic_nanoseconds;
	impl->guest_realtime_origin_host_ns =
		impl->guest_monotonic_origin_host_ns;
	impl->guest_realtime_origin_value_ns =
		checkpoint->guest_realtime_nanoseconds;
	impl->timer = checkpoint->timer;
	impl->timer.next_deadline_nanoseconds =
		impl->timer.armed
			? checkpoint->guest_monotonic_nanoseconds +
				checkpoint->timer_remaining_nanoseconds
			: 0;
	memcpy(
		impl->uart_termios, checkpoint->uart_termios,
		sizeof(checkpoint->uart_termios));
	impl->uart_modem_bits = checkpoint->uart_modem_bits;
	memcpy(
		impl->uart_serial, checkpoint->uart_serial,
		sizeof(checkpoint->uart_serial));
	impl->last_guest_cpu = NULL;
	impl->dispatch_cpu = NULL;
	impl->dispatch_thread = NULL;
	return 0;
}

static void checkpoint_mark_fatal(
	arm32_linux_impl_t *impl)
{
	host_mutex_lock(&impl->state_lock);
	if (impl->fault_error == KIKI_CPU_OK)
		impl->fault_error = KIKI_CPU_BACKEND_ERROR;
	request_process_stop_locked(impl);
	host_mutex_unlock(&impl->state_lock);
	wake_device_waiters_for_stop(impl, 1);
}

int arm32_linux_checkpoint_restore(
	arm32_linux_t *linux,
	const arm32_linux_checkpoint_t *checkpoint,
	arm32_linux_checkpoint_extension_fn extension,
	void *extension_user,
	const char **error)
{
	if (error)
		*error = NULL;
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !checkpoint || checkpoint->owner != impl) {
		checkpoint_error(
			error, "checkpoint belongs to a different ARM32 session");
		return -1;
	}
	uint8_t *gl_replacements[ARM32_LINUX_FD_MAX];
	if (checkpoint_prepare_gl_responses(
	        checkpoint, gl_replacements) != 0) {
		checkpoint_error(
			error, "cannot allocate restored GL response state");
		return -1;
	}
	arm32_mapping_t *prepared_mappings =
		(arm32_mapping_t *)calloc(
			ARM32_LINUX_MAP_MAX, sizeof(*prepared_mappings));
	if (!prepared_mappings ||
	    checkpoint_prepare_mappings(
		    checkpoint, prepared_mappings) != 0) {
		checkpoint_release_prepared_mappings(prepared_mappings);
		free(prepared_mappings);
		checkpoint_release_gl_responses(gl_replacements);
		checkpoint_error(
			error, "cannot prepare checkpoint guest mappings");
		return -1;
	}
	arm32_linux_thread_t *prepared_threads[ARM32_LINUX_THREAD_MAX] = {0};
	uint8_t prepared_thread_owned[ARM32_LINUX_THREAD_MAX] = {0};
	arm32_fd_t *prepared_fds = NULL;
	arm32_local_stream_pair_t
		*prepared_local_streams[ARM32_LINUX_FD_MAX / 2u] = {0};

	if (checkpoint_begin(impl, error) != 0) {
		checkpoint_release_prepared_threads(
			checkpoint, prepared_threads,
			prepared_thread_owned);
		checkpoint_release_prepared_mappings(prepared_mappings);
		free(prepared_mappings);
		checkpoint_release_gl_responses(gl_replacements);
		return -1;
	}
	/* CPU domain membership changes share the BQL with clone and reaping.
	 * Prepare and release detached CPUs only while every guest is parked. */
	reap_finished_children(impl, NULL);
	if (checkpoint_prepare_threads(
	        impl, checkpoint, prepared_threads,
	        prepared_thread_owned, error) != 0) {
		checkpoint_release_prepared_threads(
			checkpoint, prepared_threads,
			prepared_thread_owned);
		checkpoint_release_prepared_mappings(prepared_mappings);
		free(prepared_mappings);
		checkpoint_release_gl_responses(gl_replacements);
		checkpoint_end(impl);
		return -1;
	}
	checkpoint_trace_reconciliation(impl, checkpoint);
	checkpoint_reuse_current_threads(
		impl, checkpoint, prepared_threads,
		prepared_thread_owned);
	int result = 0;
	if (impl->stop_requested || impl->fault_error != KIKI_CPU_OK) {
		checkpoint_error(error, "cannot restore a stopping ARM32 guest");
		result = -1;
	} else if (impl->debug_guest_call.state !=
	           ARM32_DEBUG_GUEST_CALL_IDLE) {
		checkpoint_error(
			error, "cannot restore during a diagnostic guest call");
		result = -1;
	} else if (checkpoint_validate_stable_regions(
		           impl, checkpoint) != 0) {
		checkpoint_error(
			error, "checkpoint fixed guest-memory identity changed");
		result = -1;

	} else if (checkpoint_prepare_fds(
		           impl, checkpoint, &prepared_fds,
		           prepared_local_streams, error) != 0) {
		result = -1;
	} else if (checkpoint_attach_prepared_threads(
		           impl, checkpoint, prepared_threads,
		           prepared_thread_owned) != 0) {
		checkpoint_error(
			error, "cannot attach current memory to restored guest threads");
		result = -1;
	} else {
		/* Every failure beyond this irreversible topology boundary must stop
		 * the process and return -2 so the public API cannot expose a
		 * partially restored guest. */
        if (impl->startup_event)
            impl->startup_event(impl->startup_user, ARM32_STARTUP_RESTORE, 0, 0, 0, NULL, NULL);
		checkpoint_retire_current_children(
			impl, checkpoint, prepared_threads);
		if (checkpoint_install_prepared_threads(
		        impl, checkpoint, prepared_threads,
		        prepared_thread_owned) != 0 ||
		    checkpoint_restore_region_topology(
		        impl, checkpoint, prepared_mappings) != 0 ||
		    checkpoint_restore_fds(
		        impl, checkpoint, prepared_fds,
		        prepared_local_streams, gl_replacements) != 0 ||
		    checkpoint_restore_execution(
		        impl, checkpoint) != 0 ||
		    (extension && extension(extension_user, 1) != 0) ||
		    checkpoint_start_restored_children(impl) != 0) {
			checkpoint_error(
				error, "checkpoint restore failed after mutation");
			checkpoint_mark_fatal(impl);
			result = -2;
		}
	}
	checkpoint_release_prepared_threads(
		checkpoint, prepared_threads,
		prepared_thread_owned);
	checkpoint_end(impl);
	checkpoint_release_prepared_fds(
		prepared_fds, prepared_local_streams);
	checkpoint_release_prepared_mappings(prepared_mappings);
	free(prepared_mappings);
	checkpoint_release_gl_responses(gl_replacements);
	return result;
}

uint32_t arm32_linux_checkpoint_thread_count(
	const arm32_linux_checkpoint_t *checkpoint)
{
	return checkpoint ? checkpoint->thread_count : 0;
}

uint32_t arm32_linux_checkpoint_page_count(
	const arm32_linux_checkpoint_t *checkpoint)
{
	return checkpoint ? checkpoint->writable_page_count : 0;
}

uint64_t arm32_linux_checkpoint_payload_bytes(
	const arm32_linux_checkpoint_t *checkpoint)
{
	return checkpoint ? checkpoint->payload_bytes : 0;
}

static int32_t fail_clone(
	arm32_linux_thread_t *parent, const uint32_t arguments[7],
	uint32_t pc, uint32_t stage, uint32_t guest_errno,
	int32_t host_error, uint32_t native_error)
{
	arm32_linux_impl_t *impl = parent->process;
	host_mutex_lock(&impl->state_lock);
	impl->clone_attempts++;
	impl->clone_failures++;
	if (stage < ARM32_LINUX_CLONE_FAILURE_STAGE_CAPACITY)
		impl->clone_failure_counts[stage]++;
	impl->last_clone_failure_sequence = impl->clone_failures;
	impl->last_clone_syscall_sequence = parent->current_syscall_sequence;
	impl->last_clone_parent_tid = parent->tid;
	impl->last_clone_pc = pc;
	impl->last_clone_stage = stage;
	impl->last_clone_guest_errno = guest_errno;
	impl->last_clone_host_error = host_error;
	impl->last_clone_native_error = native_error;
	impl->last_clone_thread_count = impl->thread_count;
	memcpy(impl->last_clone_arguments, arguments,
	       sizeof(impl->last_clone_arguments));
	host_mutex_unlock(&impl->state_lock);
	return -(int32_t)guest_errno;
}

static int32_t sys_clone(
	arm32_linux_thread_t *parent,
	const uint32_t arguments[7], uint32_t resume_pc)
{
	arm32_linux_impl_t *impl = parent->process;
	uint64_t profile_started = impl->topology_profile_enabled
		? monotonic_nanoseconds() : 0;
	/* A reapable child has completed clear_tid/futex handling and no longer needs
	 * the process BQL. Reclaim completed lifetimes before enforcing the live
	 * thread ceiling; retaining the newest completed record until the next clone
	 * keeps scheduler diagnostics useful to in-process observers. */
	reap_finished_children(impl, parent);
	clone_profile_step(impl, 0, &profile_started);
	uint32_t flags = arguments[0];
	uint32_t child_stack = arguments[1];
	uint32_t parent_tidptr = arguments[2];
	uint32_t tls = arguments[3];
	uint32_t child_tidptr = arguments[4];
	if (clone_trace_matches(impl, parent->tid)) {
		uint32_t emitted = impl->clone_trace_emitted++;
		if (emitted < 128u) {
			uint32_t lr = 0;
			(void)kiki_cpu_read_register(
				parent->cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 14}, &lr, sizeof(lr));
			fprintf(stderr,
			        "[arm32-clone] tid=%u pc=%08x lr=%08x flags=%08x "
			        "stack=%08x parent_tid=%08x tls=%08x child_tid=%08x\n",
			        parent->tid, resume_pc, lr, flags, child_stack,
			        parent_tidptr, tls, child_tidptr);
		} else if (emitted == 128u) {
			fprintf(stderr,
			        "[arm32-clone] trace limit reached; suppressing further entries\n");
		}
	}
	if ((flags & (ARM32_CLONE_VM | ARM32_CLONE_THREAD)) !=
	    (ARM32_CLONE_VM | ARM32_CLONE_THREAD))
		return fail_clone(
			parent, arguments, resume_pc,
			ARM32_LINUX_CLONE_FAILURE_UNSUPPORTED_FLAGS,
			L_ENOSYS, 0, 0);
	if (!(flags & ARM32_CLONE_SIGHAND) || !child_stack || (child_stack & 7u))
		return fail_clone(
			parent, arguments, resume_pc,
			ARM32_LINUX_CLONE_FAILURE_INVALID_ARGUMENT,
			L_EINVAL, 0, 0);
	host_mutex_lock(&impl->state_lock);
	int stopping = impl->stop_requested;
	uint32_t observed_threads = impl->thread_count;
	host_mutex_unlock(&impl->state_lock);
	if (stopping)
		return fail_clone(
			parent, arguments, resume_pc,
			ARM32_LINUX_CLONE_FAILURE_STOPPING,
			L_EAGAIN, 0, 0);
	if (observed_threads >= ARM32_LINUX_THREAD_MAX)
		return fail_clone(
			parent, arguments, resume_pc,
			ARM32_LINUX_CLONE_FAILURE_THREAD_CAPACITY,
			L_EAGAIN, 0, 0);
	uint32_t ignored;
	if ((flags & ARM32_CLONE_PARENT_SETTID) &&
	    guest_read(impl, parent_tidptr, &ignored, sizeof(ignored)) != 0)
		return fail_clone(
			parent, arguments, resume_pc,
			ARM32_LINUX_CLONE_FAILURE_PARENT_TID_READ,
			L_EFAULT, 0, 0);
	if ((flags & (ARM32_CLONE_CHILD_SETTID | ARM32_CLONE_CHILD_CLEARTID)) &&
	    guest_read(impl, child_tidptr, &ignored, sizeof(ignored)) != 0)
		return fail_clone(
			parent, arguments, resume_pc,
			ARM32_LINUX_CLONE_FAILURE_CHILD_TID_READ,
			L_EFAULT, 0, 0);

	arm32_linux_thread_t *child = kiki_cpu_model(parent->cpu) == KIKI_CPU_ARMV7
		? acquire_pooled_child(impl) : NULL;
	int reused = child != NULL;
	if (!child)
		child = (arm32_linux_thread_t *)calloc(1, sizeof(*child));
	if (!child)
		return fail_clone(
			parent, arguments, resume_pc,
			ARM32_LINUX_CLONE_FAILURE_CHILD_ALLOCATION,
			L_ENOMEM, 0, 0);
	child->process = impl;
	child->scheduler_policy = parent->scheduler_policy;
	child->scheduler_priority = parent->scheduler_priority;
	child->last_syscall = UINT32_MAX;
	memcpy(child->name, parent->name, sizeof(child->name));
	kiki_cpu_status_t open_result = KIKI_CPU_OK;
	if (!reused) {
		init_thread_fast_counters(child);
		host_cond_init(&child->futex_waiter.cond);
		child->futex_waiter.cond_initialized = 1;
		host_cond_init(&child->io_cond);
		child->io_cond_initialized = 1;
		open_result = kiki_cpu_create_model(
			impl->cpu_domain, KIKI_CPU_ARMV7, &child->cpu);
	}
	if (open_result != KIKI_CPU_OK) {
		destroy_child(child);
		/* The published clone diagnostics retain native engine error codes. */
		return fail_clone(parent, arguments, resume_pc,
			ARM32_LINUX_CLONE_FAILURE_ENGINE_OPEN, L_ENOMEM,
			(int32_t)kiki_cpu_legacy_diagnostic_error(open_result), 0);
	}
	child->owns_cpu = 1;

	const char *setup_error = NULL;
	clone_profile_step(impl, 1, &profile_started);
	if (!reused && attach_process_memory(child) != 0) {
		destroy_child(child);
		return fail_clone(
			parent, arguments, resume_pc,
			ARM32_LINUX_CLONE_FAILURE_MEMORY_ATTACH,
			L_ENOMEM, 0, 0);
	}
	clone_profile_step(impl, 2, &profile_started);
	if (!reused && install_thread_hooks(child, &setup_error) != 0) {
		destroy_child(child);
		return fail_clone(
			parent, arguments, resume_pc,
			ARM32_LINUX_CLONE_FAILURE_HOOK_INSTALL,
			L_ENOMEM, 0, 0);
	}
	if (copy_clone_registers(
	        child, parent->cpu, resume_pc, child_stack, flags, tls,
	        parent->legacy_syscall_thumb) != 0) {
		destroy_child(child);
		return fail_clone(
			parent, arguments, resume_pc,
			ARM32_LINUX_CLONE_FAILURE_REGISTER_COPY,
			L_ENOMEM, 0, 0);
	}

	host_mutex_lock(&impl->state_lock);
	child->tid = impl->next_tid++;
	if (flags & ARM32_CLONE_CHILD_CLEARTID)
		child->clear_tid = child_tidptr;
	child->next = impl->threads;
	impl->threads = child;
	impl->thread_count++;
	if (impl->thread_count > impl->thread_high_water)
		impl->thread_high_water = impl->thread_count;
	child->current_pc = child->start_pc;
	set_thread_state_locked(
		child, ARM32_LINUX_THREAD_RUNNABLE,
		ARM32_LINUX_THREAD_WAIT_NONE);
	host_mutex_unlock(&impl->state_lock);

	uint32_t failure_stage = ARM32_LINUX_CLONE_FAILURE_NONE;
	if ((flags & ARM32_CLONE_PARENT_SETTID) &&
	    guest_write(impl, parent_tidptr, &child->tid, sizeof(child->tid)) != 0) {
		failure_stage = ARM32_LINUX_CLONE_FAILURE_PARENT_TID_WRITE;
		goto failed_after_link;
	}
	if ((flags & ARM32_CLONE_CHILD_SETTID) &&
	    guest_write(impl, child_tidptr, &child->tid, sizeof(child->tid)) != 0) {
		failure_stage = ARM32_LINUX_CLONE_FAILURE_CHILD_TID_WRITE;
		goto failed_after_link;
	}
	clone_profile_step(impl, 3, &profile_started);
	host_thread_error_t thread_error;
	child->host_thread = host_thread_create_with_error(
		child_thread_entry, child, &thread_error);
	if (!child->host_thread) {
		failure_stage = ARM32_LINUX_CLONE_FAILURE_HOST_THREAD_CREATE;
		goto failed_after_link;
	}
	host_mutex_lock(&impl->state_lock);
	impl->clone_attempts++;
	impl->successful_clones++;
	host_mutex_unlock(&impl->state_lock);
	clone_profile_step(impl, 4, &profile_started);
	return (int32_t)child->tid;

failed_after_link:
	{
		uint32_t zero = 0;
		if (flags & ARM32_CLONE_PARENT_SETTID)
			(void)guest_write(impl, parent_tidptr, &zero, sizeof(zero));
		if (flags & ARM32_CLONE_CHILD_SETTID)
			(void)guest_write(impl, child_tidptr, &zero, sizeof(zero));
	}
	unlink_child(impl, child);
	destroy_child(child);
	return fail_clone(
		parent, arguments, resume_pc, failure_stage, L_EAGAIN,
		failure_stage == ARM32_LINUX_CLONE_FAILURE_HOST_THREAD_CREATE
			? thread_error.error_code : 0,
		failure_stage == ARM32_LINUX_CLONE_FAILURE_HOST_THREAD_CREATE
			? thread_error.native_error_code : 0);
}

static int32_t sys_sched_get_priority(uint32_t policy, int maximum)
{
	/* Linux's conventional userspace-visible ranges. Kiki does not map guest
	 * priorities onto host threads; these calls only query the policy. */
	switch (policy) {
	case 0: /* SCHED_OTHER */
	case 3: /* SCHED_BATCH */
	case 5: /* SCHED_IDLE */
		return 0;
	case 1: /* SCHED_FIFO */
	case 2: /* SCHED_RR */
		return maximum ? 99 : 1;
	default:
		return -L_EINVAL;
	}
}

static arm32_linux_thread_t *find_live_thread(
	arm32_linux_impl_t *impl, uint32_t tid)
{
	for (arm32_linux_thread_t *thread = impl->threads;
	     thread; thread = thread->next)
		if (thread->tid == tid && !thread->done)
			return thread;
	return NULL;
}

/* Argument rules for tkill/tgkill, kept pure so the regression test can cover
 * them without standing up a guest thread.
 *
 * Only SIGABRT is implemented, because only SIGABRT is proven: it is how
 * glibc's abort() and its assertion failures reach the kernel, and it is the
 * exact call an aborting guest makes. Every other non-zero signal is reported
 * unsupported rather than acknowledged -- returning success for a signal this
 * kernel cannot deliver would be a silent lie. Jessie's pthread cancellation
 * rides on tgkill(SIGCANCEL), so a false success would let pthread_cancel()
 * report that it cancelled a thread which in fact keeps running, and hang a
 * later join. */
arm32_tgkill_action_t arm32_tgkill_classify(
	int is_tgkill, int32_t tgid, int32_t tid, int32_t signal, uint32_t pid)
{
	if (tid <= 0 || signal < 0 || signal > 64)
		return ARM32_TGKILL_INVALID;
	/* Linux rejects tgid <= 0 for tgkill. tkill carries no thread-group id at
	 * all, so the two are dispatched with a separate flag instead of an in-band
	 * sentinel: a guest may legitimately pass -1 to tgkill and must be rejected
	 * rather than silently treated as tkill. */
	if (is_tgkill) {
		if (tgid <= 0)
			return ARM32_TGKILL_INVALID;
		if ((uint32_t)tgid != pid)
			return ARM32_TGKILL_NO_SUCH_GROUP;
	}
	if (signal == 0)
		return ARM32_TGKILL_EXISTENCE;
	if (signal == 6) /* SIGABRT */
		return ARM32_TGKILL_TERMINATE;
	return ARM32_TGKILL_UNSUPPORTED;
}

static int signal_trace_enabled(void)
{
	static int cached = -1;
	if (cached < 0) {
		const char *value = kiki_diagnostic_getenv("KIKI_ARM32_SIGNAL_TRACE");
		cached = (value && *value && strcmp(value, "0") != 0) ? 1 : 0;
	}
	return cached;
}

static uint32_t syscall_resume_cpsr(
	arm32_linux_impl_t *impl, uint32_t cpsr);

/* Run a guest signal handler on the way out of a completed syscall.
 *
 * Linux delivers a pending signal at kernel exit, and this is the emulator's
 * equivalent boundary: the syscall has already produced `syscall_result`, so
 * nothing is interrupted and no restart is owed. The interrupted registers and
 * the post-SVC resume address are pushed to the guest stack and the handler is
 * entered with the signal-return trampoline as its return address; that
 * trampoline restores r0 from the frame, so the syscall result survives the
 * handler. The signal number is returned to the SVC hook, which writes it into
 * r0 -- exactly the `void handler(int)` argument the handler expects. */
static int32_t deliver_guest_signal_at_syscall(
	arm32_linux_impl_t *impl, uint32_t signal_number, uint32_t handler,
	uint32_t syscall_return_pc, int32_t syscall_result)
{
	static const kiki_cpu_register_t saved_registers[] = {
		{KIKI_CPU_GPR, 1}, {KIKI_CPU_GPR, 2}, {KIKI_CPU_GPR, 3},
		{KIKI_CPU_GPR, 12}, {KIKI_CPU_GPR, 14},
	};
	uint32_t cpsr = 0, stack = 0;
	uint32_t frame[8] = {0};
	/* The cached impl->timer.trampoline_address is only populated by
	 * timer_create. Signal delivery is also valid before any timer is created,
	 * so use the unconditional return-trampoline mapping directly. */
	if (!impl->dispatch_thread || !impl->return_trampoline.host ||
	    kiki_cpu_read_register(
	        impl->dispatch_thread->cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &cpsr,
	        sizeof(cpsr)) != KIKI_CPU_OK ||
	    kiki_cpu_read_register(
	        impl->dispatch_thread->cpu, (kiki_cpu_register_t){KIKI_CPU_SP, 0}, &stack,
	        sizeof(stack)) != KIKI_CPU_OK ||
	    stack < sizeof(frame))
		return -L_ENOSYS;
	frame[0] = (uint32_t)syscall_result;
	for (size_t index = 0;
	     index < sizeof(saved_registers) / sizeof(saved_registers[0]);
	     index++)
		if (kiki_cpu_read_register(
			impl->dispatch_thread->cpu, saved_registers[index], &frame[index + 1],
			sizeof(frame[index + 1])) != KIKI_CPU_OK)
			return -L_ENOSYS;
	frame[6] = syscall_resume_cpsr(impl, cpsr);
	frame[7] = (syscall_return_pc & ~UINT32_C(1)) |
		((frame[6] & ARM32_CPSR_T) ? 1u : 0u);
	stack -= (uint32_t)sizeof(frame);
	if (guest_write(impl, stack, frame, sizeof(frame)) != 0)
		return -L_EFAULT;
	cpsr = (cpsr & ~(ARM32_CPSR_T | ARM32_CPSR_IT)) |
		((handler & 1u) ? ARM32_CPSR_T : 0u);
	uint32_t handler_pc = handler & ~UINT32_C(1);
	uint32_t trampoline = (uint32_t)impl->return_trampoline.base +
	                      ARM32_SIGNAL_TRAMPOLINE_OFFSET;
	if (kiki_cpu_write_register(
	        impl->dispatch_thread->cpu, (kiki_cpu_register_t){KIKI_CPU_SP, 0}, &stack,
	        sizeof(stack)) != KIKI_CPU_OK ||
	    kiki_cpu_write_register(
	        impl->dispatch_thread->cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 14}, &trampoline,
	        sizeof(trampoline)) != KIKI_CPU_OK ||
	    kiki_cpu_write_register(
	        impl->dispatch_thread->cpu, (kiki_cpu_register_t){KIKI_CPU_PC, 0}, &handler_pc,
	        sizeof(handler_pc)) != KIKI_CPU_OK ||
	    kiki_cpu_write_register(
	        impl->dispatch_thread->cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &cpsr,
	        sizeof(cpsr)) != KIKI_CPU_OK)
		return -L_ENOSYS;
	return (int32_t)signal_number;
}

/* Consume one pending signal, if any, at a syscall boundary. Returns the value
 * the syscall should report: the signal number when a handler was entered
 * (the SVC hook writes it into r0 as the handler argument), otherwise the
 * syscall's own result unchanged. */
static int32_t deliver_pending_signal(
	arm32_linux_impl_t *impl, uint32_t pc, int32_t syscall_result)
{
	host_mutex_lock(&impl->state_lock);
	uint64_t pending = atomic_load_explicit(
		&impl->pending_signals, memory_order_relaxed);
	uint32_t signal_number = 0, handler = 0;
	for (uint32_t candidate = 1; candidate < ARM32_SIGNAL_COUNT; candidate++) {
		uint64_t bit = UINT64_C(1) << (candidate - 1u);
		if (!(pending & bit))
			continue;
		signal_number = candidate;
		handler = impl->signal_handlers[candidate];
		atomic_store_explicit(
			&impl->pending_signals, pending & ~bit,
			memory_order_release);
		break;
	}
	host_mutex_unlock(&impl->state_lock);
	if (!signal_number || handler <= 1u)
		return syscall_result;
	if (signal_trace_enabled())
		fprintf(stderr, "[kiki-signal] deliver sig=%u handler=%08x\n",
		        signal_number, handler);
	int32_t delivered = deliver_guest_signal_at_syscall(
		impl, signal_number, handler, pc, syscall_result);
	return delivered < 0 ? syscall_result : delivered;
}

/* Mark a signal for delivery at the next syscall boundary. */
static int raise_guest_signal(arm32_linux_impl_t *impl, uint32_t signal_number)
{
	if (signal_number == 0 || signal_number >= ARM32_SIGNAL_COUNT)
		return -1;
	host_mutex_lock(&impl->state_lock);
	uint32_t handler = impl->signal_handlers[signal_number];
	if (handler > 1u) {
		uint64_t pending = atomic_load_explicit(
			&impl->pending_signals, memory_order_relaxed);
		atomic_store_explicit(
			&impl->pending_signals,
			pending | (UINT64_C(1) << (signal_number - 1u)),
			memory_order_release);
	}
	host_mutex_unlock(&impl->state_lock);
	if (signal_trace_enabled())
		fprintf(stderr, "[kiki-signal] raise sig=%u handler=%08x\n",
		        signal_number, handler);
	return handler > 1u ? 0 : -1;
}

/* tkill(tid, sig) and tgkill(tgid, tid, sig). Leaving these unimplemented
 * turned a guest abort into "unsupported ARM Linux syscall 268" and blamed the
 * emulator for a game fault. */
static int32_t sys_tgkill(
	arm32_linux_impl_t *impl, arm32_linux_thread_t *thread, int is_tgkill,
	int32_t tgid, int32_t tid, int32_t signal, uint32_t pc, int *stop)
{
	arm32_tgkill_action_t action = arm32_tgkill_classify(
		is_tgkill, tgid, tid, signal, impl->pid);
	if (action == ARM32_TGKILL_INVALID)
		return -L_EINVAL;
	if (action == ARM32_TGKILL_NO_SUCH_GROUP)
		return -L_ESRCH;
	host_mutex_lock(&impl->state_lock);
	if (!find_live_thread(impl, (uint32_t)tid)) {
		host_mutex_unlock(&impl->state_lock);
		return -L_ESRCH;
	}
	if (action == ARM32_TGKILL_EXISTENCE) {
		host_mutex_unlock(&impl->state_lock);
		return 0;
	}
	if (action == ARM32_TGKILL_UNSUPPORTED) {
		host_mutex_unlock(&impl->state_lock);
		return -L_ENOSYS;
	}
	impl->stopped_fatal_signal = 1;
	impl->fatal_signal = (uint32_t)signal;
	impl->fatal_signal_tid = thread ? thread->tid : 0;
	impl->fatal_signal_target_tid = (uint32_t)tid;
	impl->fatal_signal_pc = pc;
	request_process_stop_locked(impl);
	host_mutex_unlock(&impl->state_lock);
	wake_device_waiters_for_stop(impl, 1);
	if (stop)
		*stop = 1;
	return 0;
}

/* Jessie librt turns the game's SIGEV_THREAD request into one kernel-facing
 * SIGEV_THREAD_ID timer targeted at its persistent helper pthread. Keep this
 * deliberately narrower than a general Linux signal implementation: the
 * staged Godzilla binary has one 60 Hz CLOCK_MONOTONIC frame timer, and its
 * transformed glibc object retains the original callback and union sigval. */
static int32_t sys_timer_create(
	arm32_linux_impl_t *impl, uint32_t clock_id,
	uint32_t event_address, uint32_t timer_id_address)
{
	if (clock_id != ARM32_CLOCK_MONOTONIC)
		return -L_EINVAL;
	if (!event_address || !timer_id_address)
		return -L_EFAULT;
	if (impl->timer.created)
		return -L_EAGAIN;

	uint32_t event[4];
	if (guest_read(impl, event_address, event, sizeof(event)) != 0)
		return -L_EFAULT;
	if (event[0] > UINT32_MAX - sizeof(uint32_t) ||
	    timer_id_address != event[0] + sizeof(uint32_t))
		return -L_EINVAL;
	if (event[1] != ARM32_SIGTIMER ||
	    event[2] != ARM32_SIGEV_THREAD_ID)
		return -L_EINVAL;
	if (!find_live_thread(impl, event[3]))
		return -L_ESRCH;

	uint32_t object[4];
	if (guest_read(impl, event[0], object, sizeof(object)) != 0)
		return -L_EFAULT;
	if (timer_trace_enabled())
		fprintf(stderr,
		        "[arm32-timer] request helper=%u object=%08x notify=%u "
		        "callback=%08x argument=%08x\n",
		        event[3], event[0], object[0], object[2], object[3]);
	if (object[0] != ARM32_SIGEV_THREAD)
		return -L_EINVAL;
	if (impl->discover_frame_timer && !impl->frame_timer_callback_address) {
		/* The callback comes from a live guest syscall, never a signature
		 * match. The existing delivery trampoline supports ARM only. */
		if (!object[2] || (object[2] & 3u) ||
		    !(effective_protection(impl->dispatch_cpu, object[2]) & KIKI_CPU_EXEC))
			return -L_EINVAL;
	} else if (!impl->frame_timer_callback_address ||
	           object[2] != impl->frame_timer_callback_address ||
	           object[3] != impl->frame_timer_callback_argument) {
		return -L_EINVAL;
	}

	uint32_t id = ARM32_TIMER_ID;
	if (guest_write(impl, timer_id_address, &id, sizeof(id)) != 0)
		return -L_EFAULT;
	memset(&impl->timer, 0, sizeof(impl->timer));
	impl->timer.created = 1;
	impl->timer.id = id;
	impl->timer.helper_tid = event[3];
	impl->timer.object_address = event[0];
	impl->timer.callback = object[2];
	impl->timer.callback_argument = object[3];
	impl->timer.trampoline_address =
		(uint32_t)impl->return_trampoline.base;
	signal_timer_state(impl);
	if (impl->discover_frame_timer)
		fprintf(stderr, "[arm32-timer] discovered live callback=%08x "
		        "argument=%08x helper=%u; bounded Jessie timer contract\n",
		        object[2], object[3], event[3]);
	if (timer_trace_enabled())
		fprintf(stderr,
		        "[arm32-timer] create id=%u helper=%u object=%08x "
		        "callback=%08x argument=%08x trampoline=%08x\n",
		        impl->timer.id, impl->timer.helper_tid,
		        impl->timer.object_address, impl->timer.callback,
		        impl->timer.callback_argument,
		        impl->timer.trampoline_address);
	return 0;
}

static int timer_timespec_valid(const uint32_t pair[2])
{
	return (int32_t)pair[0] >= 0 && (int32_t)pair[1] >= 0 &&
	       pair[1] < UINT32_C(1000000000);
}

static uint64_t timer_timespec_nanoseconds(const uint32_t pair[2])
{
	return (uint64_t)pair[0] * UINT64_C(1000000000) + pair[1];
}

static void timer_store_timespec(uint32_t pair[2], uint64_t nanoseconds)
{
	pair[0] = (uint32_t)(nanoseconds / UINT64_C(1000000000));
	pair[1] = (uint32_t)(nanoseconds % UINT64_C(1000000000));
}

static int timer_timeval_valid(const uint32_t pair[2])
{
	return (int32_t)pair[0] >= 0 && (int32_t)pair[1] >= 0 &&
	       pair[1] < UINT32_C(1000000);
}

static int32_t sys_setitimer(
	arm32_linux_impl_t *impl, uint32_t which,
	uint32_t new_value_address, uint32_t old_value_address)
{
	if (which != 0u)
		return -L_EINVAL;
	if (!new_value_address)
		return -L_EFAULT;
	uint32_t value[4];
	if (guest_read(impl, new_value_address, value, sizeof(value)) != 0)
		return -L_EFAULT;
	if (!timer_timeval_valid(value) || !timer_timeval_valid(value + 2))
		return -L_EINVAL;
	if (timer_trace_enabled())
		fprintf(stderr,
		        "[arm32-timer] setitimer which=%u interval=%u.%06u "
		        "value=%u.%06u\n",
		        which, value[0], value[1], value[2], value[3]);
	if (value[2] || value[3])
		return -L_ENOSYS;
	if (old_value_address) {
		uint32_t old_value[4] = {0};
		if (guest_write(
		        impl, old_value_address, old_value,
		        sizeof(old_value)) != 0)
			return -L_EFAULT;
	}
	return 0;
}

static uint32_t syscall_resume_cpsr(
	arm32_linux_impl_t *impl, uint32_t cpsr)
{
	/* Neutral SVC callbacks expose architectural T/IT. Only the native legacy
	 * dispatch boundary needs its retained Thumb marker. Instruction bytes are
	 * ambiguous: an ARM SVC LE word 0xdf000000 also ends in halfword 0xdf00. */
	if (impl->dispatch_thread && impl->dispatch_thread->legacy_syscall_thumb)
		cpsr |= ARM32_CPSR_T;
	return cpsr;
}

static int32_t inject_timer_callback(
	arm32_linux_impl_t *impl, uint32_t syscall_return_pc)
{
	static const kiki_cpu_register_t saved_registers[] = {
		{KIKI_CPU_GPR, 1}, {KIKI_CPU_GPR, 2}, {KIKI_CPU_GPR, 3},
		{KIKI_CPU_GPR, 12}, {KIKI_CPU_GPR, 14},
	};
	uint32_t cpsr = 0, stack = 0;
	uint32_t frame[8] = {0};
	if (!impl->timer.trampoline_address ||
	    kiki_cpu_read_register(
	        impl->dispatch_thread->cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &cpsr,
	        sizeof(cpsr)) != KIKI_CPU_OK ||
	    kiki_cpu_read_register(
	        impl->dispatch_thread->cpu, (kiki_cpu_register_t){KIKI_CPU_SP, 0}, &stack,
	        sizeof(stack)) != KIKI_CPU_OK ||
	    stack < sizeof(frame))
		return -L_EINVAL;
	for (size_t index = 0;
	     index < sizeof(saved_registers) / sizeof(saved_registers[0]);
	     index++)
		if (kiki_cpu_read_register(
			impl->dispatch_thread->cpu, saved_registers[index], &frame[index],
			sizeof(frame[index])) != KIKI_CPU_OK)
			return -L_EINVAL;

	/* Jessie librt keeps its asynchronous-cancellation token in r12 across
	 * rt_sigtimedwait. Running the retained SIGEV_THREAD callback directly is
	 * much cheaper than creating a fresh CPU and native thread 60
	 * times per second, but the callback may clobber caller-saved registers.
	 * Return through a three-instruction private ARM trampoline which restores
	 * r1-r3, r12, lr, the aligned stack, execution state, and post-SVC address.
	 * r0 intentionally remains the callback's zero result so librt loops back
	 * to its next wait without spawning a detached callback pthread. */
	frame[6] = syscall_resume_cpsr(impl, cpsr);
	frame[7] = (syscall_return_pc & ~UINT32_C(1)) |
		((frame[6] & ARM32_CPSR_T) ? 1u : 0u);
	stack -= (uint32_t)sizeof(frame);
	if (guest_write(impl, stack, frame, sizeof(frame)) != 0)
		return -L_EFAULT;
	cpsr &= ~(ARM32_CPSR_T | ARM32_CPSR_IT); /* the retained callback is ARM */
	uint32_t callback_argument = impl->timer.callback_argument;
	uint32_t callback = impl->timer.callback;
	uint32_t trampoline = impl->timer.trampoline_address;
	if (kiki_cpu_write_register(
		impl->dispatch_thread->cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0}, &cpsr,
		sizeof(cpsr)) != KIKI_CPU_OK ||
	    kiki_cpu_write_register(
	        impl->dispatch_thread->cpu, (kiki_cpu_register_t){KIKI_CPU_SP, 0}, &stack,
	        sizeof(stack)) != KIKI_CPU_OK ||
	    kiki_cpu_write_register(
	        impl->dispatch_thread->cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 14}, &trampoline,
	        sizeof(trampoline)) != KIKI_CPU_OK ||
	    kiki_cpu_write_register(
	        impl->dispatch_thread->cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 0}, &callback_argument,
	        sizeof(callback_argument)) != KIKI_CPU_OK ||
	    kiki_cpu_write_register(
	        impl->dispatch_thread->cpu, (kiki_cpu_register_t){KIKI_CPU_PC, 0}, &callback,
	        sizeof(callback)) != KIKI_CPU_OK)
		return -L_EINVAL;
	return (int32_t)callback_argument;
}

static int32_t sys_timer_settime(
	arm32_linux_impl_t *impl, uint32_t timer_id, uint32_t flags,
	uint32_t new_value_address, uint32_t old_value_address)
{
	if (!impl->timer.created || timer_id != impl->timer.id)
		return -L_EINVAL;
	/* Godzilla uses relative time. Supporting TIMER_ABSTIME here would require
	 * a broader clock contract than this single embedded frame clock needs. */
	if (flags != 0)
		return -L_EINVAL;
	if (!new_value_address)
		return -L_EFAULT;
	uint32_t value[4];
	if (guest_read(impl, new_value_address, value, sizeof(value)) != 0)
		return -L_EFAULT;
	if (!timer_timespec_valid(value) || !timer_timespec_valid(value + 2))
		return -L_EINVAL;

	uint64_t now = guest_monotonic_nanoseconds(impl);
	if (old_value_address) {
		uint32_t old_value[4] = {0};
		timer_store_timespec(old_value, impl->timer.interval_nanoseconds);
		uint64_t remaining = impl->timer.armed &&
			impl->timer.next_deadline_nanoseconds > now
			? impl->timer.next_deadline_nanoseconds - now : 0;
		timer_store_timespec(old_value + 2, remaining);
		if (guest_write(
		        impl, old_value_address, old_value,
		        sizeof(old_value)) != 0)
			return -L_EFAULT;
	}

	uint64_t interval = timer_timespec_nanoseconds(value);
	uint64_t initial = timer_timespec_nanoseconds(value + 2);
	impl->timer.interval_nanoseconds = interval;
	impl->timer.armed = initial != 0;
	impl->timer.next_deadline_nanoseconds = initial ? now + initial : 0;
	signal_timer_state(impl);
	if (timer_trace_enabled())
		fprintf(stderr,
		        "[arm32-timer] settime id=%u interval_ns=%llu "
		        "initial_ns=%llu armed=%d\n",
		        impl->timer.id, (unsigned long long)interval,
		        (unsigned long long)initial, impl->timer.armed);
	return 0;
}

static int32_t sys_rt_sigtimedwait(
	arm32_linux_thread_t *thread, uint32_t set_address,
	uint32_t timeout_address, uint32_t sigset_size,
	uint32_t syscall_return_pc)
{
	arm32_linux_impl_t *impl = thread->process;
	if (sigset_size != ARM32_RT_SIGSET_SIZE || timeout_address)
		return -L_EINVAL;
	uint64_t set = 0;
	if (!set_address || guest_read(impl, set_address, &set, sizeof(set)) != 0)
		return -L_EFAULT;
	if (set != (UINT64_C(1) << (ARM32_SIGTIMER - 1u)))
		return -L_EINVAL;
	if (impl->dependency_trace.events && impl->timer.delivery_count &&
	    impl->timer.created && impl->timer.helper_tid == thread->tid) {
		arm32_dependency_event_t event = {0};
		event.kind = ARM32_DEPENDENCY_TIMER_NEXT_WAIT;
		event.detail.timer.delivery = impl->timer.delivery_count;
		dependency_trace_record(impl, thread, &event);
	}
	if (timer_trace_enabled() && impl->timer.delivery_count &&
	    (impl->timer.delivery_count <= 8u ||
	     impl->timer.delivery_count % 60u == 0u)) {
		uint32_t guest_counter = 0;
		uint32_t frame_condition[11] = {0};
		uint8_t display_active = 0;
		(void)guest_read(
			impl, impl->timer.callback_argument, &guest_counter,
			sizeof(guest_counter));
		(void)guest_read(
			impl, UINT32_C(0x007c52d0), frame_condition,
			sizeof(frame_condition));
		(void)guest_read(
			impl, UINT32_C(0x007a058d), &display_active,
			sizeof(display_active));
		fprintf(stderr,
		        "[arm32-timer] callback-complete count=%llu "
		        "guest_counter=%u tid=%u active=%u cond_futex=%u "
		        "total=%u wakeup=%u waiters=%u\n",
		        (unsigned long long)impl->timer.delivery_count,
		        guest_counter, thread->tid, display_active,
		        frame_condition[1], frame_condition[2],
		        frame_condition[4], frame_condition[9]);
	}

	kiki_cpu_t *waiting_cpu = impl->dispatch_cpu;
	arm32_linux_thread_t *waiting_thread = impl->dispatch_thread;
	for (;;) {
		if (process_stopping(impl) || checkpoint_requested(impl))
			return -L_EINTR;
		if (impl->timer.created &&
		    impl->timer.helper_tid != thread->tid)
			return -L_EINVAL;

		uint64_t now = guest_monotonic_nanoseconds(impl);
		if (impl->timer.created && impl->timer.armed &&
		    now >= impl->timer.next_deadline_nanoseconds) {
			int32_t result = inject_timer_callback(
				impl, syscall_return_pc);
			if (result < 0)
				return result;
			impl->timer.delivery_count++;
			if (impl->dependency_trace.events) {
				arm32_dependency_event_t event = {0};
				event.kind = ARM32_DEPENDENCY_TIMER_DELIVER;
				event.detail.timer.delivery = impl->timer.delivery_count;
				event.detail.timer.deadline_ns =
					impl->timer.next_deadline_nanoseconds;
				event.detail.timer.guest_now_ns = now;
				event.detail.timer.callback = impl->timer.callback;
				dependency_trace_record(impl, thread, &event);
			}
			if (timer_trace_enabled() &&
			    (impl->timer.delivery_count <= 8u ||
			     impl->timer.delivery_count % 60u == 0u))
				fprintf(stderr,
				        "[arm32-timer] deliver count=%llu tid=%u "
				        "deadline_ns=%llu now_ns=%llu\n",
				        (unsigned long long)impl->timer.delivery_count,
				        thread->tid,
				        (unsigned long long)impl->timer.next_deadline_nanoseconds,
				        (unsigned long long)now);
			uint64_t deadline = impl->timer.next_deadline_nanoseconds;
			uint64_t interval = impl->timer.interval_nanoseconds;
			if (!interval) {
				impl->timer.armed = 0;
				impl->timer.next_deadline_nanoseconds = 0;
			} else {
				uint64_t periods = (now - deadline) / interval + 1u;
				impl->timer.next_deadline_nanoseconds =
					deadline + periods * interval;
			}
			return result;
		}

		arm32_boot_ff_wakes_t wakes = {0, 0};
		host_mutex_lock(&impl->state_lock);
		int paused = impl->execution_paused;
		int armed = impl->timer.created && impl->timer.armed && !paused;
		uint64_t deadline_ns = armed ? impl->timer.next_deadline_nanoseconds : 0u;
		uint64_t remaining_ns = armed && deadline_ns > now
			? deadline_ns - now : 0u;
		if (armed && !remaining_ns) {
			host_mutex_unlock(&impl->state_lock);
			continue;
		}
		uint64_t observed_gen = impl->timer_ready_generation;
		uint64_t bp_tmr_start = 0;
		if (impl->boot_profile) {
			bp_tmr_start = monotonic_nanoseconds();
			boot_profile_account_locked(impl, bp_tmr_start);
			if (armed)
				impl->boot_profile->finite_waiters++;
		}
		if (waiting_thread) {
			set_thread_state_locked(
				waiting_thread, ARM32_LINUX_THREAD_WAITING,
				ARM32_LINUX_THREAD_WAIT_TIMER_SIGNAL);
			if (armed) {
				waiting_thread->timed_wait_kind = ARM32_TIMED_WAIT_TIMER;
				waiting_thread->timed_wait_deadline_ns =
					guest_monotonic_ns_to_clock_ns(impl, deadline_ns);
				waiting_thread->timed_wait_cond = NULL;
			}
		}
		bql_unlock(impl);
		impl->timer_waiters++;
		boot_clock_maybe_advance_locked(impl, waiting_thread, &wakes);
		if (wakes.wake_futex || wakes.wake_uart) {
			host_mutex_unlock(&impl->state_lock);
			boot_clock_flush_external_wakes(impl, &wakes);
			host_mutex_lock(&impl->state_lock);
		}
		while (impl->timer_ready_generation == observed_gen &&
		       !impl->stop_requested && !checkpoint_requested(impl)) {
			if (!armed) {
				host_cond_wait(&impl->timer_ready_cond, &impl->state_lock);
				continue;
			}
			uint64_t now_wait = guest_monotonic_nanoseconds(impl);
			if (now_wait >= deadline_ns)
				break;
			uint64_t rem = deadline_ns - now_wait;
			if (atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed)) {
				uint64_t rem_ms = (rem + UINT64_C(999999)) / UINT64_C(1000000);
				unsigned wait_ms = rem_ms > 50u ? 50u : (unsigned)(rem_ms ? rem_ms : 1u);
				(void)host_cond_timedwait(
					&impl->timer_ready_cond, &impl->state_lock, wait_ms);
			} else {
				/* High-resolution interruptible wait: immune to Windows 11
				 * EcoQoS 15.625 ms SleepConditionVariableCS() quantization on
				 * 50/60/120 Hz frame timers, while waking immediately on
				 * timer_settime(), process stop, or checkpoint. */
				uint64_t wait_us = (rem + UINT64_C(999)) / UINT64_C(1000);
				if (!wait_us)
					wait_us = 1u;
				(void)host_cond_timedwait_us(
					&impl->timer_ready_cond, &impl->state_lock, wait_us);
			}
			break;
		}
		impl->timer_waiters--;
		if (waiting_thread) {
			waiting_thread->timed_wait_kind = ARM32_TIMED_WAIT_NONE;
			waiting_thread->timed_wait_deadline_ns = 0u;
			waiting_thread->timed_wait_cond = NULL;
		}
		if (atomic_load_explicit(&impl->boot_ff_armed, memory_order_relaxed) ||
		    impl->boot_profile)
			mark_thread_waking_locked(impl, waiting_thread);
		if (bp_tmr_start) {
			arm32_boot_profile_t *bp = impl->boot_profile;
			uint64_t bp_tmr_end = monotonic_nanoseconds();
			boot_profile_account_locked(impl, bp_tmr_end);
			if (armed && bp->finite_waiters)
				bp->finite_waiters--;
			uint64_t elapsed_ns = bp_tmr_end >= bp_tmr_start ? bp_tmr_end - bp_tmr_start : 0u;
			uint32_t pc = waiting_thread ? waiting_thread->current_pc : 0u;
			bp->wait_count[ARM32_BOOT_WAIT_TIMER]++;
			bp->wait_ns[ARM32_BOOT_WAIT_TIMER] += elapsed_ns;
			if (pc) {
				int found = 0;
				for (uint32_t i = 0; i < bp->wait_bucket_count; i++) {
					if (bp->wait_buckets[i].pc == pc &&
					    bp->wait_buckets[i].kind == ARM32_BOOT_WAIT_TIMER) {
						bp->wait_buckets[i].count++;
						bp->wait_buckets[i].total_ns += elapsed_ns;
						if (elapsed_ns > bp->wait_buckets[i].max_ns)
							bp->wait_buckets[i].max_ns = elapsed_ns;
						found = 1;
						break;
					}
				}
				if (!found && bp->wait_bucket_count < ARM32_BOOT_WAIT_BUCKETS) {
					arm32_boot_wait_bucket_t *b = &bp->wait_buckets[bp->wait_bucket_count++];
					b->pc = pc; b->kind = ARM32_BOOT_WAIT_TIMER; b->count = 1;
					b->total_ns = elapsed_ns; b->max_ns = elapsed_ns;
				}
			}
		}
		host_mutex_unlock(&impl->state_lock);
		reacquire_guest_execution_after_explicit_wait(
			impl, waiting_thread, waiting_cpu);
	}
}

static int32_t sys_sched_setscheduler(
	arm32_linux_impl_t *impl, uint32_t raw_tid, uint32_t policy,
	uint32_t parameter_address)
{
	int32_t tid = (int32_t)raw_tid;
	if (tid < 0 || !parameter_address)
		return -L_EINVAL;
	int32_t priority = 0;
	if (guest_read(
	        impl, parameter_address, &priority, sizeof(priority)) != 0)
		return -L_EFAULT;

	arm32_linux_thread_t *target = NULL;
	if (tid == 0) {
		target = impl->dispatch_thread;
	} else {
		target = find_live_thread(impl, (uint32_t)tid);
	}
	if (!target)
		return -L_ESRCH;

	int32_t minimum = sys_sched_get_priority(policy, 0);
	int32_t maximum = sys_sched_get_priority(policy, 1);
	if (minimum < 0 || maximum < 0 ||
	    priority < minimum || priority > maximum)
		return -L_EINVAL;

	/* The working oracle strips PTHREAD_EXPLICIT_SCHED before this syscall, so
	 * its guest thread remains host-SCHED_OTHER. The in-process runtime
	 * has no preload boundary to perform that transform: accept the validated
	 * guest policy to avoid glibc's fatal pthread-create cancellation path, but
	 * never forward it to the native host thread scheduler. */
	target->scheduler_policy = policy;
	target->scheduler_priority = priority;
	if (fs_trace_enabled())
		fprintf(stderr,
		        "[arm32-fs] sched_setscheduler tid=%d policy=%u "
		        "priority=%d -> 0 (guest state only; host unchanged)\n",
		        tid, policy, priority);
	return 0;
}

static int32_t sys_prctl(
	arm32_linux_thread_t *thread, uint32_t option, uint32_t name_address)
{
	arm32_linux_impl_t *impl = thread->process;
	switch (option) {
	case ARM32_PR_SET_NAME: {
		char name[ARM32_TASK_COMM_LEN] = {0};
		/* Mirror strncpy_from_user: a NUL at the mapped-page boundary succeeds,
		 * while a non-terminated name must remain readable through byte 16. Keep
		 * the result entirely in guest state: a game thread must never rename the
		 * native worker thread owned by the host. */
		for (size_t index = 0; index < sizeof(name); index++) {
			if ((uint64_t)name_address + index > UINT32_MAX)
				return -L_EFAULT;
			if (guest_read(
			        impl, name_address + (uint32_t)index,
			        &name[index], 1) != 0)
				return -L_EFAULT;
			if (!name[index])
				break;
		}
		name[ARM32_TASK_COMM_LEN - 1u] = '\0';
		host_mutex_lock(&impl->state_lock);
		memcpy(thread->name, name, sizeof(thread->name));
		host_mutex_unlock(&impl->state_lock);
		return 0;
	}
	case ARM32_PR_GET_NAME:
		return guest_write(
			impl, name_address, thread->name, sizeof(thread->name)) == 0
			? 0 : -L_EFAULT;
	default:
		return -L_EINVAL;
	}
}

static int32_t dispatch_body(
	arm32_linux_thread_t *thread, kiki_cpu_t *cpu, uint32_t number,
	const uint32_t arguments[7], uint32_t pc, int *stop)
{
	arm32_linux_impl_t *impl = thread->process;
	int local_stop = 0;
	if (!stop) stop = &local_stop;
	if (!impl || !cpu || !arguments) {
		*stop = 1;
		return -L_EINVAL;
	}
	switch (number) {
	case 1:
		trace_exit(impl, thread, "exit", arguments[0], pc);
		/* Only the initial thread ending here ends the run. A worker calling
		 * exit(2) is ordinary pthread teardown, not a process exit. */
		if (thread == impl->main_thread) {
			host_mutex_lock(&impl->state_lock);
			record_guest_exit_locked(impl, thread, 1u, arguments[0], pc);
			host_mutex_unlock(&impl->state_lock);
		}
		if (impl->agent_startup.owner_tid == thread->tid) {
			impl->agent_startup = (arm32_agent_startup_t){0};
			signal_io_state_mask(impl, ARM32_IO_MASK_BIT(FD_LOCAL_SOCKET));
		}
		thread->done = 1; *stop = 1; return 0;
	case 3: return sys_read(impl, (int)arguments[0], arguments[1], arguments[2]);
	case 4: return sys_write(impl, (int)arguments[0], arguments[1], arguments[2]);
	case 5: return sys_open(
		impl, arguments[0], arguments[1], arguments[2]);
	case 6: return sys_close(impl, (int)arguments[0]);
	case 10: return sys_unlink(impl, arguments[0]);
	case 12: return sys_chdir(impl, arguments[0]);
	case 15: return sys_chmod(impl, arguments[0], arguments[1]);
	case 19: return sys_lseek(impl, (int)arguments[0], (int32_t)arguments[1], (int)arguments[2]);
	case 20: return (int32_t)impl->pid;
	case 21: /* mount */
	case 52: /* umount2 */
		/* Ghostbusters LE 1.17.0 enters its Utilities menu through
		 * mount_first_available_device, which probes for removable media to
		 * restore settings from. An emulated machine has no USB stick in the
		 * coin door, so the honest answer is that the device is not there
		 * rather than a fabricated success -- reporting a mount that did not
		 * happen would send the guest looking for files behind it. Refusing
		 * the syscall outright is not an option either: an unimplemented
		 * syscall is fatal to the run, which is what stopped the runtime
		 * dead on entering that menu. */
		return number == 21 ? -L_ENODEV : -L_EINVAL;
	case 24: return 0; /* getuid: root, as on real hardware */
	case 33: return sys_access(impl, arguments[0]);
	case 36:
		/* The guest uses sync() after writing its state-backed debug log. Host
		 * stdio writes are already flushed at their syscall boundary, so there
		 * is no broader host filesystem operation to perform in-process. */
		return 0;
	case 38: return sys_rename(impl, arguments[0], arguments[1]);
	case 39: return sys_mkdir(impl, arguments[0], arguments[1]);
	case 41: return sys_dup(impl, (int)arguments[0]);
	case 45: return sys_brk(impl, arguments[0]);
	case 47: case 49: case 50:
		return 0; /* gid/euid/egid: root, as on real hardware */
	case 54: return sys_ioctl(
		impl, (int)arguments[0], arguments[1], arguments[2]);
	case 60: return sys_umask(impl, arguments[0]);
	case 64:
		/* Keep process identity deterministic and host-neutral, matching the
		 * AArch64 guest kernel's synthetic runtime-supervisor parent. */
		return (int32_t)(impl->pid ? impl->pid - 1u : 1u);
	case 77: {
		uint8_t usage[72] = {0};
		return guest_write(impl, arguments[1], usage, sizeof(usage)) == 0 ? 0 : -L_EFAULT;
	}
	case 78: {
		int32_t result = arguments[0]
			? write_time_pair(
				impl, arguments[0],
				guest_realtime_nanoseconds(impl), 1) : 0;
		if (result == 0 && arguments[1]) {
			uint32_t timezone[2] = {0};
			result = guest_write(impl, arguments[1], timezone, sizeof(timezone)) == 0
				? 0 : -L_EFAULT;
		}
		return result;
	}
	case 79:
		/* settimeofday: Spike 2 startup sets the system clock from its
		 * RTC/adjustments path. The QEMU-user oracle forwards the call to the
		 * host kernel, where the unprivileged emulator process receives EPERM
		 * and the guest continues on its existing clock; return the same soft
		 * failure and never touch host or guest time. Both pointers NULL is
		 * the kernel's no-op success. */
		return (arguments[0] || arguments[1]) ? -L_EPERM : 0;
	case 85: return sys_readlink(impl, arguments[0], arguments[1], arguments[2]);
	case 91: return sys_munmap(impl, arguments[0], arguments[1]);
	case 93: return sys_ftruncate(
		impl, (int)arguments[0], (int32_t)arguments[1]);
	case 99: return sys_statfs(impl, arguments[0], arguments[1]);
	case 104: return sys_setitimer(
		impl, arguments[0], arguments[1], arguments[2]);
	case 118: return sys_fsync(impl, (int)arguments[0]);
	case 120: return sys_clone(thread, arguments, pc);
	case 122: return sys_uname(impl, arguments[0]);
	case 124: return sys_adjtimex(impl, arguments[0]);
	case 140: return sys_llseek(
		impl, (int)arguments[0], arguments[1], arguments[2],
		arguments[3], (int)arguments[4]);
	case 141: return sys_getdents(
		impl, (int)arguments[0], arguments[1], arguments[2]);
	case 125: return sys_mprotect(impl, arguments[0], arguments[1], arguments[2]);
	case 146: return sys_writev(impl, (int)arguments[0], arguments[1], arguments[2]);
	case 156: return sys_sched_setscheduler(
		impl, arguments[0], arguments[1], arguments[2]);
	case 158: return sys_sched_yield(impl);
	case 159: return sys_sched_get_priority(arguments[0], 1);
	case 160: return sys_sched_get_priority(arguments[0], 0);
	case 162: return sys_nanosleep(impl, arguments[0], arguments[1], pc);
	case 163: return sys_mremap(
		impl, arguments[0], arguments[1], arguments[2],
		arguments[3], arguments[4]);
	case 168: return sys_poll(
		impl, arguments[0], arguments[1], (int32_t)arguments[2]);
	case 172: return sys_prctl(thread, arguments[0], arguments[1]);
	case 174: {
		/* The kernel's ARM sigaction is {handler, flags, restorer, mask},
		 * so the disposition is the first word. Recording it is what lets
		 * arm32_linux_deliver_signal invoke the guest's own handler; the
		 * emulator still performs no automatic delivery. */
		uint32_t signal_number = arguments[0];
		if (signal_number == 0 || signal_number >= ARM32_SIGNAL_COUNT ||
		    arguments[3] != ARM32_RT_SIGSET_SIZE)
			return -L_EINVAL;
		uint32_t previous = 0;
		host_mutex_lock(&impl->state_lock);
		previous = impl->signal_handlers[signal_number];
		host_mutex_unlock(&impl->state_lock);
		if (arguments[1]) {
			uint32_t action[2] = {0};
			if (guest_read(impl, arguments[1], action, sizeof(action)) != 0)
				return -L_EFAULT;
			uint32_t handler = action[0];
			if (signal_trace_enabled())
				fprintf(stderr,
					"[kiki-signal] sigaction sig=%u handler=%08x "
					"flags=%08x\n",
					signal_number, handler, action[1]);
			host_mutex_lock(&impl->state_lock);
			impl->signal_handlers[signal_number] = handler;
			host_mutex_unlock(&impl->state_lock);
		}
		if (arguments[2]) {
			uint8_t old_action[20] = {0};
			memcpy(old_action, &previous, sizeof(previous));
			if (guest_write(impl, arguments[2], old_action, sizeof(old_action)) != 0)
				return -L_EFAULT;
		}
		return 0;
	}
	case 175: {
		if (arguments[3] != 8u)
			return -L_EINVAL;
		if (arguments[2]) {
			uint8_t old_mask[128] = {0};
			if (guest_write(impl, arguments[2], old_mask, 8) != 0)
				return -L_EFAULT;
		}
		return 0;
	}
	case 177: return sys_rt_sigtimedwait(
		thread, arguments[0], arguments[2], arguments[3], pc);
	case 180:
		/* ARM EABI aligns the 64-bit offset to r4:r5; r3 is padding. */
		return sys_pread64(
			impl, (int)arguments[0], arguments[1], arguments[2],
			arguments[4], arguments[5]);
	case 181:
		/* ARM EABI aligns the 64-bit offset to r4:r5; GPIO ignores it. */
		return sys_pwrite64(impl, (int)arguments[0], arguments[2]);
	case 183: return sys_getcwd(impl, arguments[0], arguments[1]);
	case 191: return sys_ugetrlimit(impl, arguments[0], arguments[1]);
	case 192: return sys_mmap2(impl, arguments);
	case 195: return sys_stat64(impl, arguments[0], arguments[1]);
	case 197: return sys_fstat64(impl, (int)arguments[0], arguments[1]);
	case 199: case 200: case 201: case 202:
		return 0; /* uid32/gid32/euid32/egid32: root, as on real hardware */
	case 217: return sys_getdents64(
		impl, (int)arguments[0], arguments[1], arguments[2]);
	case 220: return sys_madvise(impl, arguments[0], arguments[1], arguments[2]);
	case 221: return sys_fcntl64(impl, (int)arguments[0], arguments[1], arguments[2]);
	case 224: return (int32_t)thread->tid;
	case 240: return sys_futex(impl, thread, cpu, arguments, pc);
	case 37: /* kill(pid, sig) */
		/* A process-directed signal. Linux may run the handler on any
		 * thread that has not blocked it, so the raising thread is a
		 * valid choice and is the one the delivery path can enter
		 * without unwinding another thread mid-instruction. The thread
		 * group is addressed by its own pid, which is the main thread's
		 * tid, so tgid and tid are the same value here. */
		if ((int32_t)arguments[0] <= 0 || arguments[1] > 64u)
			return -L_EINVAL;
		if (arguments[0] != impl->pid)
			return -L_ESRCH;
		if (arguments[1] == 0u)
			return 0;
		if (arguments[1] == 6u)
			return sys_tgkill(
				impl, thread, 1, (int32_t)arguments[0],
				(int32_t)arguments[0], 6, pc, stop);
		return raise_guest_signal(impl, arguments[1]) == 0
			? 0 : -L_ENOSYS;
	case 238: /* tkill(tid, sig) */
		return sys_tgkill(
			impl, thread, 0, 0, (int32_t)arguments[0],
			(int32_t)arguments[1], pc, stop);
	case 268: /* tgkill(tgid, tid, sig) */
		return sys_tgkill(
			impl, thread, 1, (int32_t)arguments[0], (int32_t)arguments[1],
			(int32_t)arguments[2], pc, stop);
	case 248:
		trace_exit(impl, thread, "exit_group", arguments[0], pc);
		host_mutex_lock(&impl->state_lock);
		record_guest_exit_locked(impl, thread, 248u, arguments[0], pc);
		request_process_stop_locked(impl);
		host_mutex_unlock(&impl->state_lock);
		wake_device_waiters_for_stop(impl, 1);
		*stop = 1;
		return 0;
	case 256: thread->clear_tid = arguments[0]; return (int32_t)thread->tid;
	case 257: return sys_timer_create(
		impl, arguments[0], arguments[1], arguments[2]);
	case 258: return sys_timer_settime(
		impl, arguments[0], arguments[1], arguments[2], arguments[3]);
	case 262: case 404:
		/* clock_settime / clock_settime64: CLOCK_REALTIME is the only settable
		 * clock, and setting it draws the same EPERM the oracle's non-root
		 * host returns for settimeofday above. */
		return arguments[0] == ARM32_CLOCK_REALTIME ? -L_EPERM : -L_EINVAL;
	case 263: {
		uint64_t value = arguments[0] == 0
			? guest_realtime_nanoseconds(impl)
			: guest_monotonic_nanoseconds(impl);
		return write_time_pair(impl, arguments[1], value, 0);
	}
	case 264:
		/* clock_getres(clockid, res). Every clock the guest queries is backed by
		 * a nanosecond time source, so report 1 ns; a NULL res pointer is a
		 * valid existence check. */
		if (arguments[1] == 0)
			return 0;
		return write_time_pair(impl, arguments[1], 1, 0);
	case 281: return sys_socket(
		impl, arguments[0], arguments[1], arguments[2]);
	case 282: return sys_bind(
		impl, (int32_t)arguments[0], arguments[1], arguments[2]);
	case 283: return sys_connect(
		impl, (int32_t)arguments[0], arguments[1], arguments[2]);
	case 284: return sys_listen(impl, (int32_t)arguments[0]);
	case 285: return sys_accept(
		impl, (int32_t)arguments[0], arguments[1], arguments[2]);
	case 286: return sys_getsockname(
		impl, (int32_t)arguments[0], arguments[1], arguments[2]);
	case 287: return sys_getpeername(
		impl, (int32_t)arguments[0], arguments[1], arguments[2]);
	case 288: return sys_socketpair(
		impl, arguments[0], arguments[1], arguments[2], arguments[3]);
	case 289: return sys_send(
		impl, (int32_t)arguments[0], arguments[1], arguments[2], arguments[3]);
	case 290: return sys_sendto(
		impl, (int32_t)arguments[0], arguments[1], arguments[2],
		arguments[3], arguments[4], arguments[5]);
	case 291: return sys_recv(
		impl, (int32_t)arguments[0], arguments[1], arguments[2], arguments[3]);
	case 292: return sys_recvfrom(
		impl, (int32_t)arguments[0], arguments[1], arguments[2],
		arguments[3], arguments[4], arguments[5]);
	case 293: return sys_shutdown(impl, (int32_t)arguments[0], arguments[1]);
	case 294: return sys_setsockopt(
		impl, (int32_t)arguments[0], arguments[1], arguments[2],
		arguments[3], arguments[4]);
	case 295: return sys_getsockopt(
		impl, (int32_t)arguments[0], arguments[1], arguments[2],
		arguments[3], arguments[4]);
	case 296: return sys_sendmsg(
		impl, (int32_t)arguments[0], arguments[1], arguments[2]);
	case 297: return sys_recvmsg(
		impl, (int32_t)arguments[0], arguments[1], arguments[2]);
	case 322: return sys_openat(
		impl, (int32_t)arguments[0], arguments[1], arguments[2], arguments[3]);
	case 336: return sys_ppoll(
		impl, arguments[0], arguments[1], arguments[2],
		arguments[3], arguments[4]);
	case 338: thread->robust_list = arguments[0]; return 0;
	case 42: return sys_pipe2(impl, arguments[0], 0);
	case 142: return sys_select(impl, arguments[0], arguments[1],
		arguments[2], arguments[3], arguments[4]);
	case 359: return sys_pipe2(impl, arguments[0], arguments[1]);
	case 351: return sys_eventfd_create(impl, arguments[0], 0);
	case 356: return sys_eventfd_create(impl, arguments[0], arguments[1]);
	case 373: return sys_syncfs(impl, (int)arguments[0]);
	case 0x000f0005u: return sys_set_tls(impl, arguments[0]);
	/* __ARM_NR_cacheflush: invalidate translated blocks for guest code that was
	 * just written. The guest range is [start,end); preserve the existing inclusive
	 * backend invalidation endpoint, which also invalidates a touching block.
	 * Like the hardware's inner-shareable maintenance it reaches every thread:
	 * the domain announces code writes, and peers are quiescent here because
	 * syscall_changes_topology() lists this call. */
	case 0x000f0002u: {
		if (arguments[1] < arguments[0])
			return -L_EINVAL;
		if (arguments[1] == arguments[0])
			return 0;
		size_t size = (size_t)((uint64_t)arguments[1] - arguments[0] + 1u);
		for (arm32_linux_thread_t *peer = impl->threads; peer; peer = peer->next)
			if (peer->cpu && kiki_cpu_invalidate(peer->cpu, arguments[0], size) != KIKI_CPU_OK)
				return -L_EINVAL;
		return 0;
	}
	default: {
		host_mutex_lock(&impl->state_lock);
		uint64_t sequence = ++impl->unknown_syscall_total;
		arm32_linux_unknown_syscall_entry_t *entry =
			&impl->unknown_syscalls[impl->unknown_syscall_write_index];
		memset(entry, 0, sizeof(*entry));
		entry->sequence = sequence;
		entry->tid = thread->tid;
		entry->number = number;
		entry->pc = pc;
		memcpy(entry->arguments, arguments, sizeof(entry->arguments));
		impl->unknown_syscall_write_index =
			(impl->unknown_syscall_write_index + 1u) %
			ARM32_LINUX_UNKNOWN_SYSCALL_CAPACITY;
		if (impl->unknown_syscall_count <
		    ARM32_LINUX_UNKNOWN_SYSCALL_CAPACITY)
			impl->unknown_syscall_count++;
		impl->unknown_tid = thread->tid;
		impl->unknown_number = number;
		impl->unknown_pc = pc;
		memcpy(
			impl->unknown_arguments, arguments,
			sizeof(impl->unknown_arguments));
		const int continue_on_unknown = impl->continue_on_unknown_syscall;
		if (!continue_on_unknown) {
			impl->stopped_unknown = 1;
			request_process_stop_locked(impl);
		}
		host_mutex_unlock(&impl->state_lock);
		if (!continue_on_unknown)
			wake_device_waiters_for_stop(impl, 1);
		fprintf(stderr,
		        "[arm32-syscall] unsupported sequence=%" PRIu64
		        " tid=%u number=%u pc=0x%08x "
		        "args=%08x,%08x,%08x,%08x,%08x,%08x,%08x "
		        "result=-ENOSYS continue=%d\n",
		        sequence, thread->tid, number, pc,
		        arguments[0], arguments[1], arguments[2], arguments[3],
		        arguments[4], arguments[5], arguments[6],
		        continue_on_unknown);
		*stop = continue_on_unknown ? 0 : 1;
		return -L_ENOSYS;
	}
	}
}

/* BQL-free owner-engine fast paths for stateless / futex-only syscalls:
 * gettid (224), clock_gettime (263), gettimeofday (78), and futex WAKE /
 * WAKE_BITSET (240). Because thread->execution_active stays set, topology
 * drains and checkpoints cannot mutate mappings or thread state while the
 * owning CPU performs its brief guest memory access. Any control boundary,
 * pending signal, checkpoint, or active profiler falls back to ordinary BQL
 * dispatch. */
static int try_fast_arm32_syscall(
	arm32_linux_thread_t *thread, kiki_cpu_t *cpu, uint32_t number,
	const uint32_t arguments[7], uint32_t pc, int *stop, int32_t *result)
{
	if (!thread || !cpu || !arguments || !result)
		return 0;
	arm32_linux_impl_t *impl = thread->process;
	if (!impl || !impl->concurrent_execution ||
	    !thread->execution_active || thread->execution_holds_bql ||
	    thread->service_profile || impl->cpu_profile_enabled ||
	    thread->block_profile || impl->dependency_trace.events)
		return 0;
	if (number != 224u && number != 263u && number != 78u && number != 240u)
		return 0;
	if (atomic_load_explicit(
		    &impl->execution_interrupt_requested,
		    memory_order_acquire) ||
	    checkpoint_requested(impl) ||
	    atomic_load_explicit(
		    &impl->pending_signals, memory_order_acquire) != 0u)
		return 0;

	int32_t rv = 0;
	if (number == 224u) {
		rv = (int32_t)thread->tid;
	} else if (number == 263u) {
		uint64_t value = arguments[0] == 0u
			? guest_realtime_nanoseconds(impl)
			: guest_monotonic_nanoseconds(impl);
		rv = write_time_pair_cpu(cpu, arguments[1], value, 0);
	} else if (number == 78u) {
		rv = arguments[0]
			? write_time_pair_cpu(
				cpu, arguments[0],
				guest_realtime_nanoseconds(impl), 1)
			: 0;
		if (rv == 0 && arguments[1]) {
			uint32_t timezone[2] = {0};
			rv = guest_write_cpu(cpu, arguments[1], timezone, sizeof(timezone)) == 0
				? 0 : -L_EFAULT;
		}
	} else {
		/* Syscall 240: futex(uaddr, op, val, ...) */
		uint32_t address = arguments[0];
		uint32_t raw_operation = arguments[1];
		uint32_t operation = raw_operation & ARM32_FUTEX_CMD_MASK;
		if ((raw_operation & ARM32_FUTEX_CLOCK_REALTIME) != 0u ||
		    (operation != ARM32_FUTEX_WAKE &&
		     operation != ARM32_FUTEX_WAKE_BITSET) ||
		    futex_trace_matches(impl, address))
			return 0;
		if ((int32_t)arguments[2] < 0) {
			rv = -L_EINVAL;
		} else {
			uint32_t mask = operation == ARM32_FUTEX_WAKE_BITSET
				? arguments[5] : ARM32_FUTEX_BITSET_MATCH_ANY;
			if (!mask) {
				rv = -L_EINVAL;
			} else {
				host_mutex_lock(&impl->futex_lock);
				uint32_t ignored = 0;
				int32_t read_status =
					guest_futex_read_word_cpu(cpu, address, &ignored);
				if (read_status != 0) {
					rv = read_status;
				} else {
					uint32_t woken = guest_futex_wake_locked(
						&impl->futex_table, address, arguments[2], mask);
					futex_wake_mark_waking_locked(impl, woken);
					rv = (int32_t)woken;
				}
				host_mutex_unlock(&impl->futex_lock);
			}
		}
		if (operation == ARM32_FUTEX_WAKE) {
			uint64_t wakes = atomic_load_explicit(
				&thread->fast_futex_wake_count, memory_order_relaxed);
			atomic_store_explicit(
				&thread->fast_futex_wake_count, wakes + 1u,
				memory_order_relaxed);
		} else {
			uint64_t others = atomic_load_explicit(
				&thread->fast_futex_other_count, memory_order_relaxed);
			atomic_store_explicit(
				&thread->fast_futex_other_count, others + 1u,
				memory_order_relaxed);
		}
	}

	uint64_t count = atomic_load_explicit(
		&thread->fast_syscall_count, memory_order_relaxed);
	atomic_store_explicit(
		&thread->fast_syscall_count, count + 1u, memory_order_relaxed);

	int signal_pending = atomic_load_explicit(
		&impl->pending_signals, memory_order_acquire) != 0u;
	if (signal_pending) {
		/* A signal arrived concurrently with this fast syscall. Deliver it
		 * through the serialized kernel-exit path with the already-computed
		 * result rather than replaying the syscall body or deferring until
		 * an unpredictable future syscall. */
		uint32_t cpsr = 0;
		(void)kiki_cpu_read_register(
			cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0},
			&cpsr, sizeof(cpsr));
		int syscall_thumb = (cpsr & 0x20u) != 0 || thread->legacy_syscall_thumb;
		execution_leave(thread);
		lock_guest_execution(impl, thread, __func__, number, pc);
		impl->dispatch_cpu = cpu;
		impl->dispatch_thread = thread;
		host_mutex_lock(&impl->state_lock);
		int stop_now = impl->stop_requested ||
			impl->fault_error != KIKI_CPU_OK;
		host_mutex_unlock(&impl->state_lock);
		if (!stop_now)
			rv = deliver_pending_signal(impl, pc, rv);
		impl->dispatch_thread = NULL;
		impl->dispatch_cpu = NULL;
		host_mutex_lock(&impl->state_lock);
		if (checkpoint_requested(impl)) {
			thread->checkpoint_resume_pc = pc;
			thread->checkpoint_resume_thumb_pending = syscall_thumb;
		}
		if (impl->fault_error != KIKI_CPU_OK || impl->stop_requested ||
		    checkpoint_requested(impl) ||
		    atomic_load_explicit(
			    &impl->execution_interrupt_requested,
			    memory_order_acquire))
			stop_now = 1;
		host_mutex_unlock(&impl->state_lock);
		if (execution_enter(thread) != 0)
			stop_now = 1;
		bql_unlock(impl);
		if (stop && stop_now)
			*stop = 1;
	} else if (stop &&
	           (atomic_load_explicit(
		            &impl->execution_interrupt_requested,
		            memory_order_acquire) ||
	            checkpoint_requested(impl))) {
		*stop = 1;
	}
	*result = rv;
	return 1;
}

static int32_t thread_dispatch(
	void *thread_pointer, kiki_cpu_t *cpu, uint32_t number,
	const uint32_t arguments[7], uint32_t pc, int *stop)
{
	arm32_linux_thread_t *thread = (arm32_linux_thread_t *)thread_pointer;
	if (!thread || thread->cpu != cpu) {
		if (stop) *stop = 1;
		return -L_EINVAL;
	}
	int32_t fast_result = 0;
	if (try_fast_arm32_syscall(thread, cpu, number, arguments, pc, stop, &fast_result))
		return fast_result;
	arm32_linux_impl_t *impl = thread->process;
	uint32_t cpsr = 0;
	(void)kiki_cpu_read_register(cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0},
	                             &cpsr, sizeof(cpsr));
	int syscall_thumb = (cpsr & 0x20u) != 0 || thread->legacy_syscall_thumb;
	int resume_execution = thread->execution_active;
	if (resume_execution)
		execution_leave(thread);
	int topology = syscall_changes_topology(number);
	int trace_topology = topology && impl->dependency_trace.events;
	int profile = topology && (impl->topology_profile_enabled || trace_topology);
	uint64_t profile_started = profile ? monotonic_nanoseconds() : 0;
	int acquired_bql = !thread->execution_holds_bql;
	int service_profile = acquired_bql && thread->service_profile;
	uint64_t service_started = service_profile ? monotonic_nanoseconds() : 0;
	if (acquired_bql)
		lock_guest_execution(impl, thread, __func__, number, pc);
	uint64_t service_locked = service_profile ? monotonic_nanoseconds() : 0;
	uint64_t profile_locked = profile ? monotonic_nanoseconds() : 0;
	if (topology)
		topology_begin(impl);
	uint64_t profile_quiesced = profile ? monotonic_nanoseconds() : 0;
	host_mutex_lock(&impl->state_lock);
	uint64_t syscall_sequence = ++impl->syscall_count;
	thread->current_syscall_sequence = syscall_sequence;
	thread->thread_syscall_count++;
	thread->last_syscall = number;
	thread->last_syscall_pc = pc;
	for (unsigned i = 0; i < 7; ++i)
		thread->last_arguments[i] = arguments[i];
	thread->last_result_valid = 0;
	thread->last_pc = thread->current_pc;
	thread->current_pc = pc;
	arm32_linux_unknown_syscall_entry_t *recent =
		&impl->recent_syscalls[impl->recent_syscall_write_index];
	recent->sequence = syscall_sequence;
	recent->tid = thread->tid;
	recent->number = number;
	recent->pc = pc;
	memcpy(recent->arguments, arguments, sizeof(recent->arguments));
	impl->recent_syscall_write_index =
		(impl->recent_syscall_write_index + 1u) %
		ARM32_LINUX_RECENT_SYSCALL_CAPACITY;
	if (impl->recent_syscall_count < ARM32_LINUX_RECENT_SYSCALL_CAPACITY)
		impl->recent_syscall_count++;
	if (number == 240u) {
		uint32_t operation = arguments[1] & ARM32_FUTEX_CMD_MASK;
		if (operation == ARM32_FUTEX_WAIT)
			thread->futex_wait_count++;
		else if (operation == ARM32_FUTEX_WAKE)
			thread->futex_wake_count++;
		else {
			thread->futex_other_count++;
			if (operation == ARM32_FUTEX_CMP_REQUEUE)
				thread->futex_cmp_requeue_count++;
			else if (operation == ARM32_FUTEX_WAKE_OP)
				thread->futex_wake_op_count++;
			else if (operation == ARM32_FUTEX_WAIT_BITSET)
				thread->futex_wait_bitset_count++;
		}
	}
	host_mutex_unlock(&impl->state_lock);
	impl->dispatch_cpu = cpu;
	impl->dispatch_thread = thread;
	if (number == 1u || number == 248u) {
		uint32_t lr = 0, sp = 0;
		(void)kiki_cpu_read_register(cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 14}, &lr, sizeof(lr));
		(void)kiki_cpu_read_register(cpu, (kiki_cpu_register_t){KIKI_CPU_SP, 0}, &sp, sizeof(sp));
		host_mutex_lock(&impl->state_lock);
		thread->exit_lr = lr;
		thread->exit_sp = sp;
		host_mutex_unlock(&impl->state_lock);
	}
	int32_t result = dispatch_body(thread, cpu, number, arguments, pc, stop);
	/* Kernel-exit delivery point. A process stop wins over a handler: there is
	 * no guest left to return to. */
	if (!*stop)
		result = deliver_pending_signal(impl, pc, result);
	impl->dispatch_thread = NULL;
	impl->dispatch_cpu = NULL;
	host_mutex_lock(&impl->state_lock);
	thread->last_result = result;
	thread->last_result_valid = number != 1u && number != 248u;
	if (checkpoint_requested(impl)) {
		thread->checkpoint_resume_pc = pc;
		thread->checkpoint_resume_thumb_pending = syscall_thumb;
	}
	/* Every -EINTR path currently denotes process stop or a checkpoint
	 * interruption. Record restart metadata even if a refused checkpoint
	 * cleared checkpoint_requested before state_lock was acquired, so
	 * run_thread replays the SVC instead of leaking EINTR to the guest. */
	if (result == -L_EINTR && !impl->stop_requested) {
		thread->checkpoint_syscall_number = number;
		memcpy(
			thread->checkpoint_syscall_arguments, arguments,
			sizeof(thread->checkpoint_syscall_arguments));
		thread->checkpoint_syscall_resume_pc = pc;
		thread->checkpoint_syscall_thumb = syscall_thumb;
		thread->checkpoint_syscall_restart_pending = 1;
		if (stop)
			*stop = 1;
	} else {
		thread->checkpoint_syscall_restart_pending = 0;
		thread->checkpoint_futex_requeued = 0;
	}
	if (impl->fault_error != KIKI_CPU_OK && stop)
		*stop = 1;
	/* A stop can arrive while this engine is handling a syscall, outside
	 * translated execution. End the current slice before returning to guest
	 * code so teardown does not wait for another translated block. */
	if ((impl->stop_requested || checkpoint_requested(impl)) && stop)
		*stop = 1;
	host_mutex_unlock(&impl->state_lock);
	if (topology)
		topology_end(impl);
	if (trace_topology) {
		arm32_dependency_event_t event = {0};
		event.kind = ARM32_DEPENDENCY_TOPOLOGY_END;
		event.detail.topology.started_ns = profile_locked;
		event.detail.topology.quiesced_ns = profile_quiesced;
		event.detail.topology.number = number;
		memcpy(event.detail.topology.arguments, arguments,
			sizeof(event.detail.topology.arguments));
		event.detail.topology.result = result;
		dependency_trace_record(impl, thread, &event);
	}
	if (profile && impl->topology_profile_enabled)
		topology_profile_record(impl, topology, number, thread->tid,
			profile_started, profile_locked, profile_quiesced,
			monotonic_nanoseconds());
	if (resume_execution && execution_enter(thread) != 0 && stop)
		*stop = 1;
	if (acquired_bql)
		bql_unlock(impl);
	if (service_profile)
		service_profile_record(thread, number, arguments[1], service_started,
			service_locked, monotonic_nanoseconds());
	if (acquired_bql && impl->cpu_profile_enabled && thread->host_thread) {
		uint64_t sampled = monotonic_nanoseconds();
		if (sampled - thread->cpu_profile_ns >= UINT64_C(5000000000)) {
			thread->cpu_profile_ns = sampled;
			/* Query only our own live handle, after releasing the BQL. Reaping
			 * cannot free it until this native thread has actually returned. */
			fprintf(stderr, "[arm32-cpu] end_ns=%llu tid=%u cpu_ms=%llu "
			        "syscalls=%llu syscall=%u pc=%08x cpu_address=0x%llx\n",
			        (unsigned long long)sampled, thread->tid,
			        (unsigned long long)host_thread_cpu_ms(thread->host_thread),
			        (unsigned long long)thread->thread_syscall_count, number, pc,
			        (unsigned long long)(uintptr_t)thread->cpu);
		}
	}
	if (acquired_bql && thread->block_profile)
		block_profile_dump(thread, monotonic_nanoseconds());
	return result;
}

int32_t arm32_linux_dispatch_internal(
	arm32_linux_t *linux, kiki_cpu_t *cpu, void *identity,
	arm32_linux_cpu_matches_fn matches, arm32_linux_resume_thumb_fn resume_thumb,
	uint32_t number, const uint32_t arguments[7], uint32_t pc, int *stop)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || (!cpu && (!identity || !matches)) || !arguments) {
		if (stop) *stop = 1;
		return -L_EINVAL;
	}
	arm32_linux_thread_t *thread = NULL;
	host_mutex_lock(&impl->state_lock);
	for (arm32_linux_thread_t *candidate = impl->threads; candidate; candidate = candidate->next) {
		if (candidate->pooled) continue;
		if ((cpu && candidate->cpu == cpu) ||
		    (identity && matches && matches(candidate->cpu, identity))) {
			thread = candidate;
			break;
		}
	}
	host_mutex_unlock(&impl->state_lock);
	if (!thread) {
		if (stop) *stop = 1;
		return -L_EINVAL;
	}
	lock_guest_execution(impl, thread, __func__, number, pc);
	thread->execution_holds_bql = 1;
	/* Compatibility-only recovery runs with the same registered CPU and BQL
	 * as dispatch; canonical callers already supply architectural STATUS.T. */
	thread->legacy_syscall_thumb = resume_thumb
		? resume_thumb(thread->cpu, identity, pc) : 0;
	int32_t result = thread_dispatch(thread, thread->cpu, number, arguments, pc, stop);
	thread->legacy_syscall_thumb = 0;
	thread->execution_holds_bql = 0;
	bql_unlock(impl);
	return result;
}

int32_t arm32_linux_dispatch_cpu(
	arm32_linux_t *linux, kiki_cpu_t *cpu, uint32_t number,
	const uint32_t arguments[7], uint32_t pc, int *stop)
{
	return arm32_linux_dispatch_internal(
		linux, cpu, NULL, NULL, NULL, number, arguments, pc, stop);
}

int arm32_linux_init_cpu(
	arm32_linux_t *linux, const arm32_linux_cpu_config_t *config, const char **error)
{
	return arm32_linux_init_internal(linux, config, NULL, NULL, error);
}

int arm32_linux_init_internal(
	arm32_linux_t *linux, const arm32_linux_cpu_config_t *config,
	arm32_linux_acquire_cpu_fn acquire_cpu, void *acquire_user, const char **error)
{
#define FAIL(message) do { if (error) *error = message; goto failure; } while (0)
	if (!linux || !config || (!config->cpu && !acquire_cpu) || !config->sysroot_path ||
	    !config->executable_guest_path) {
		if (error) *error = "invalid ARM32 Linux configuration";
		return -1;
	}
	memset(linux, 0, sizeof(*linux));
	arm32_linux_impl_t *impl = (arm32_linux_impl_t *)calloc(1, sizeof(*impl));
	if (!impl) {
		if (error) *error = "cannot allocate ARM32 Linux state";
		return -1;
	}
	atomic_init(&impl->execution_interrupt_requested, 0);
	atomic_init(&impl->pending_signals, 0u);
	atomic_init(&impl->pause_seq, 0u);
	atomic_init(&impl->pause_started_host_ns, 0u);
	atomic_init(&impl->paused_total_ns, 0u);
	atomic_init(&impl->boot_clock_offset_ns, 0u);
	atomic_init(&impl->bql_write, 0);
	atomic_init(&impl->bql_read, 0);
	atomic_init(&impl->bql_dropped, 0);
	atomic_init(&impl->boot_ff_armed, 0);
	atomic_init(&impl->boot_ff_disarmed, 0);
	atomic_init(&impl->boot_startup_root_completed, 0);
	atomic_init(&impl->pause_requested, 0);
	atomic_init(&impl->checkpoint_requested, 0);
	impl->boot_ff_max_offset_ns = UINT64_C(25000000000);
	{
		const char *ff_env = getenv("KIKI_BOOT_FAST_FORWARD");
		int ff_disabled = ff_env && strcmp(ff_env, "0") == 0;
		impl->boot_ff_enabled = (config->startup_event != NULL) && !ff_disabled;
	}
	impl->startup_complete_probe = config->startup_complete_probe;
	impl->boot_clock_advance_notify = config->boot_clock_advance_notify;
	impl->boot_clock_user = config->boot_clock_user;
	impl->boot_ff_external_disarm =
		(atomic_int *)config->boot_ff_external_disarm;
	impl->external_host_busy = config->external_host_busy;
	futex_trace_configure(impl);
	memory_write_trace_configure(impl);
	nanosleep_trace_configure(impl);
	clone_trace_configure(impl);
	impl->topology_profile_enabled =
		kiki_diagnostic_getenv("KIKI_ARM32_TOPOLOGY_PROFILE") != NULL;
	impl->cpu_profile_enabled = kiki_diagnostic_getenv("KIKI_ARM32_CPU_PROFILE") != NULL;
	impl->block_profile_enabled = kiki_diagnostic_getenv("KIKI_ARM32_BLOCK_PROFILE") != NULL;
	impl->service_profile_enabled = kiki_diagnostic_getenv("KIKI_ARM32_SERVICE_PROFILE") != NULL;
	impl->uart_trace_enabled = kiki_diagnostic_getenv("KIKI_ARM32_UART_TRACE") != NULL;
	{
		const char *bp_env = kiki_diagnostic_getenv("KIKI_BOOT_PROFILE");
		if (bp_env && bp_env[0] && strcmp(bp_env, "0") != 0) {
			impl->boot_profile = (arm32_boot_profile_t *)calloc(
				1, sizeof(*impl->boot_profile));
			if (impl->boot_profile)
				atomic_init(&impl->boot_profile->startup_hook_hits, 0u);
		}
	}
	impl->debug_logs = kiki_debug_logs_enabled();
	linux->implementation = impl;
	dependency_trace_configure(impl);
	host_mutex_init(&impl->state_lock);
	host_mutex_init(&impl->bql);
	host_cond_init(&impl->read_done);
	host_mutex_init(&impl->service_lock);
	host_cond_init(&impl->service_cond);
	host_cond_init(&impl->execution_cond);
	host_cond_init(&impl->io_ready_cond);
	host_cond_init(&impl->timer_ready_cond);
	atomic_init(&impl->io_global_generation, 0);
	for (unsigned i = 0; i < 32u; ++i)
		atomic_init(&impl->io_type_generation[i], 0);
	impl->timer_ready_generation = 0;
	impl->io_waiter_head = NULL;
	impl->io_waiter_mask = 0u;
	impl->io_waiters = 0;
	host_mutex_init(&impl->switch_trace_lock);
	impl->locks_initialized = 1;
	host_mutex_init(&impl->futex_lock);
	impl->futex_sync_initialized = 1;
	host_mutex_init(&impl->uart_lock);
	host_cond_init(&impl->uart_ready);
	host_cond_init(&impl->node_request_space);
	impl->uart_sync_initialized = 1;
	impl->main_thread = calloc(1, sizeof(*impl->main_thread));
	if (!impl->main_thread)
		FAIL("cannot allocate ARM32 main thread state");
	impl->main_thread->process = impl;
	init_thread_fast_counters(impl->main_thread);
    memcpy(impl->startup_addresses, config->startup_addresses, sizeof(impl->startup_addresses));
    impl->startup_event = config->startup_event;
    impl->startup_user = config->startup_user;
	if (config->cpu) {
		impl->main_thread->cpu = config->cpu;
		impl->cpu_domain = kiki_cpu_get_domain(config->cpu);
		if (!impl->cpu_domain || kiki_cpu_model(config->cpu) == KIKI_CPU_AARCH64)
			FAIL("invalid ARM32 main CPU domain");
		if (kiki_cpu_domain_set_shared_exclusives(impl->cpu_domain,
		        config->concurrent_execution != 0) != KIKI_CPU_OK)
			FAIL("cannot configure ARM32 process-wide exclusive monitor");
	} else if (acquire_cpu(acquire_user, &impl->main_thread->cpu,
	               &impl->cpu_domain, &impl->main_thread->owns_cpu,
	               &impl->owns_cpu_domain, error) != 0) {
		goto failure;
	}
	impl->shared_address_space =
		(kiki_cpu_domain_flags(impl->cpu_domain) &
		 KIKI_CPU_DOMAIN_SHARED_ADDRESS_SPACE) != 0;

	size_t configured_page_size = 0;
	if (kiki_cpu_page_size(impl->main_thread->cpu, &configured_page_size) != KIKI_CPU_OK ||
	    configured_page_size != ARM32_PAGE_SIZE)
		FAIL("ARM32 Linux requires a 4 KiB guest page size");

	impl->spike2_uart = config->spike2_uart;
	impl->spike2_spi = config->spike2_spi;
	impl->spike2_i2c = config->spike2_i2c;
	impl->spike2_game_sd_access_compat =
		config->spike2_game_sd_access_compat != 0;
	impl->spike2_network_monitor = config->spike2_network_monitor != 0;
	impl->pcm_user = config->pcm_user;
	impl->pcm_write = config->pcm_write;
	impl->cabinet_pcm_write = config->cabinet_pcm_write;
	impl->mixer_write = config->mixer_write;
	impl->video_user = config->video_user;
	impl->video_submit = config->video_submit;
	impl->video_exchange = config->video_exchange;
	impl->video_open_file = config->video_open_file;
	impl->gl_user = config->gl_user;
	impl->gl_submit = config->gl_submit;
	impl->http_user = config->http_user;
	impl->http_exchange = config->http_exchange;
	if ((config->local_service_exchange &&
	     !config->local_service_response_capacity) ||
	    (!config->local_service_exchange &&
	     config->local_service_response_capacity))
		FAIL("invalid ARM32 local service configuration");
	impl->local_service_user = config->local_service_user;
	impl->local_service_exchange = config->local_service_exchange;
	impl->local_service_response_capacity =
		config->local_service_response_capacity;
	impl->display_text_user = config->display_text_user;
	impl->display_text_publish = config->display_text_publish;
	if (config->radium_text_render_address) {
		uint8_t observed[ARM32_LINUX_RADIUM_RENDER_SIGNATURE_SIZE];
		if (!config->radium_text_vtable_address_point ||
		    !config->radium_text_frame_boundary_address ||
		    !config->radium_text_name_string_offset ||
		    !config->radium_text_value_string_offset ||
		    !config->radium_text_render_enabled_offset ||
		    !config->display_text_publish)
			FAIL("incomplete verified Radium text configuration");
		if (kiki_cpu_read_memory(
		        impl->main_thread->cpu, config->radium_text_render_address, observed,
		        sizeof(observed)) != KIKI_CPU_OK)
			FAIL("cannot read verified Radium text render signature");
		if (memcmp(
		        observed, config->radium_text_render_signature,
		        sizeof(observed)) != 0)
			FAIL("verified Radium text render signature mismatch");
		impl->radium_text_render_address =
			config->radium_text_render_address;
		impl->radium_text_vtable_address_point =
			config->radium_text_vtable_address_point;
		impl->radium_text_frame_boundary_address =
			config->radium_text_frame_boundary_address;
		impl->radium_text_name_string_offset =
			config->radium_text_name_string_offset;
		impl->radium_text_value_string_offset =
			config->radium_text_value_string_offset;
		impl->radium_text_render_enabled_offset =
			config->radium_text_render_enabled_offset;
	}
	if (config->switch_channel_state_bytes >
	    ARM32_LINUX_SWITCH_TRANSLATION_BYTES)
		FAIL("ARM32 switch-translation capture is too large");
	if (config->switch_translate_address &&
	    !config->switch_channel_state_bytes)
		FAIL("ARM32 switch-translation capture is empty");
	if (config->switch_channel_alias_count >
	    ARM32_LINUX_SWITCH_CHANNEL_ALIAS_CAPACITY)
		FAIL("too many ARM32 switch-channel aliases");
	if (config->switch_channel_alias_count &&
	    !config->switch_translate_address)
		FAIL("ARM32 switch-channel aliases require a translation boundary");
	for (uint32_t index = 0; index < config->switch_channel_alias_count;
	     index++) {
		uint32_t guest = config->switch_channel_alias_guest[index];
		uint32_t wire = config->switch_channel_alias_wire[index];
		if (guest >= ARM32_LINUX_SWITCH_CHANNEL_ALIAS_CAPACITY ||
		    wire >= ARM32_LINUX_SWITCH_CHANNEL_ALIAS_CAPACITY ||
		    guest == wire)
			FAIL("invalid ARM32 switch-channel alias");
		for (uint32_t previous = 0; previous < index; previous++) {
			if (config->switch_channel_alias_guest[previous] == guest ||
			    config->switch_channel_alias_wire[previous] == wire)
				FAIL("ambiguous ARM32 switch-channel alias");
		}
	}
	impl->switch_translate_address = config->switch_translate_address;
	impl->switch_channel_state_base = config->switch_channel_state_base;
	impl->switch_channel_state_stride = config->switch_channel_state_stride;
	impl->switch_channel_state_bytes = config->switch_channel_state_bytes;
	impl->switch_channel_alias_count = config->switch_channel_alias_count;
	memcpy(
		impl->switch_channel_alias_guest,
		config->switch_channel_alias_guest,
		sizeof(impl->switch_channel_alias_guest));
	memcpy(
		impl->switch_channel_alias_wire,
		config->switch_channel_alias_wire,
		sizeof(impl->switch_channel_alias_wire));
	impl->switch_event_enqueue_address = config->switch_event_enqueue_address;
	impl->switch_event_dispatch_address = config->switch_event_dispatch_address;
	impl->switch_event_schedule_address = config->switch_event_schedule_address;
	impl->ball_device_update_address = config->ball_device_update_address;
	impl->ball_device_increment_address = config->ball_device_increment_address;
	impl->ball_device_decrement_address = config->ball_device_decrement_address;
	impl->ball_device_table_address = config->ball_device_table_address;
	impl->ball_device_stride = config->ball_device_stride;
	impl->ball_device_object_offset = config->ball_device_object_offset;
	impl->ball_device_count_offset = config->ball_device_count_offset;
	impl->ball_device_first = config->ball_device_first;
	impl->ball_device_last = config->ball_device_last;
	if (config->guest_trace_point_count >
	    ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY)
		FAIL("too many ARM32 guest trace points");
	impl->guest_trace_point_count = config->guest_trace_point_count;
	uint32_t guest_trace_point_mask = config->guest_trace_point_mask;
	uint32_t guest_trace_point_limit =
		config->guest_trace_point_count
		? (UINT32_C(1) << config->guest_trace_point_count) - 1u : 0u;
	if (!guest_trace_point_mask)
		guest_trace_point_mask = guest_trace_point_limit;
	if (guest_trace_point_mask & ~guest_trace_point_limit)
		FAIL("invalid ARM32 guest trace point mask");
	impl->guest_trace_point_mask = guest_trace_point_mask;
	for (uint32_t index = 0; index < config->guest_trace_point_count; index++) {
		uint32_t address = config->guest_trace_point_addresses[index];
		uint32_t filter_index =
			config->guest_trace_point_register_filter_indices[index];
		uint32_t filter_mask =
			config->guest_trace_point_register_filter_masks[index];
		uint32_t filter_value =
			config->guest_trace_point_register_filter_values[index];
		uint32_t indirect_base =
			config->guest_trace_point_indirect_filter_bases[index];
		int32_t indirect_offset =
			config->guest_trace_point_indirect_filter_offsets[index];
		uint32_t indirect_dereference_count = config
			->guest_trace_point_indirect_filter_dereference_counts[index];
		int32_t indirect_pointee_offset = config
			->guest_trace_point_indirect_filter_pointee_offsets[index];
		uint32_t indirect_width =
			config->guest_trace_point_indirect_filter_widths[index];
		uint32_t indirect_mask =
			config->guest_trace_point_indirect_filter_masks[index];
		uint32_t indirect_value =
			config->guest_trace_point_indirect_filter_values[index];
		uint32_t indirect_value_limit =
			indirect_width == 1u ? UINT32_C(0xff) : UINT32_MAX;
		if (!address)
			FAIL("invalid ARM32 guest trace point");
		if (filter_mask &&
		    (filter_index >= ARM32_LINUX_GUEST_TRACE_REGISTER_COUNT ||
		     (filter_value & ~filter_mask) != 0u))
			FAIL("invalid ARM32 guest trace register filter");
		if ((!indirect_width &&
		     (indirect_base || indirect_offset || indirect_dereference_count ||
		      indirect_pointee_offset || indirect_mask || indirect_value)) ||
		    (indirect_width &&
		     ((indirect_width != 1u && indirect_width != 4u) ||
		      indirect_base > ARM32_LINUX_GUEST_TRACE_REGISTER_COUNT ||
		      indirect_dereference_count > 1u ||
		      (indirect_dereference_count == 0u &&
		       indirect_pointee_offset != 0) ||
		      indirect_offset < -256 || indirect_offset > 256 ||
		      indirect_pointee_offset < -256 || indirect_pointee_offset > 256 ||
		      !indirect_mask ||
		      (indirect_mask & ~indirect_value_limit) != 0u ||
		      (indirect_value & ~indirect_mask) != 0u)))
			FAIL("invalid ARM32 guest trace indirect filter");
		for (uint32_t prior = 0; prior < index; prior++)
			if (config->guest_trace_point_addresses[prior] == address)
				FAIL("duplicate ARM32 guest trace point");
		impl->guest_trace_point_addresses[index] = address;
		impl->guest_trace_point_register_filter_indices[index] = filter_index;
		impl->guest_trace_point_register_filter_masks[index] = filter_mask;
		impl->guest_trace_point_register_filter_values[index] = filter_value;
		impl->guest_trace_point_indirect_filter_bases[index] = indirect_base;
		impl->guest_trace_point_indirect_filter_offsets[index] = indirect_offset;
		impl->guest_trace_point_indirect_filter_dereference_counts[index] =
			indirect_dereference_count;
		impl->guest_trace_point_indirect_filter_pointee_offsets[index] =
			indirect_pointee_offset;
		impl->guest_trace_point_indirect_filter_widths[index] = indirect_width;
		impl->guest_trace_point_indirect_filter_masks[index] = indirect_mask;
		impl->guest_trace_point_indirect_filter_values[index] = indirect_value;
	}
	impl->continue_on_unknown_syscall =
		config->continue_on_unknown_syscall != 0;
	impl->kuser_helpers = config->kuser_helpers != 0;
	impl->uart_termios[ARM32_TERMIOS_VTIME_OFFSET] = 3;
	impl->uart_termios[ARM32_TERMIOS_VMIN_OFFSET] = 0;
	impl->uart_modem_bits = 0x60u;
	if (config->fixed_region_count > ARM32_LINUX_FIXED_MAX ||
	    (config->fixed_region_count && !config->fixed_regions))
		FAIL("too many ARM32 fixed memory regions");
	impl->fixed_region_count = config->fixed_region_count;
	for (size_t index = 0; index < config->fixed_region_count; index++) {
		if (!config->fixed_regions[index].memory ||
		    !config->fixed_regions[index].memory->host ||
		    (config->fixed_regions[index].memory->base &
		     (ARM32_PAGE_SIZE - 1u)) ||
		    (config->fixed_regions[index].memory->size &
		     (ARM32_PAGE_SIZE - 1u)))
			FAIL("invalid ARM32 fixed memory region");
		arm32_fixed_region_t *fixed = &impl->fixed_regions[index];
		fixed->region = config->fixed_regions[index];
		const guest_mem_t *memory = fixed->region.memory;
		uint32_t protection = fixed->region.protection
			? fixed->region.protection : (KIKI_CPU_READ | KIKI_CPU_WRITE | KIKI_CPU_EXEC);
		fixed->page_protections = create_page_protections(
			(uint32_t)memory->size, protection);
		if (!fixed->page_protections || snapshot_page_protections(
		        impl->main_thread->cpu, memory->base, (uint32_t)memory->size,
		        fixed->page_protections) != 0)
			FAIL("cannot capture ARM32 fixed-region protections");
	}
	impl->concurrent_execution = config->concurrent_execution != 0;
	/* Production scheduling uses block boundaries for bounded serial
	 * quanta. Deterministic tests may request instruction-count slices. */
	impl->slice_instructions = config->slice_instructions;
	impl->frame_timer_callback_address =
		config->frame_timer_callback_address;
	impl->frame_timer_callback_argument =
		config->frame_timer_callback_argument;
	impl->discover_frame_timer = config->discover_frame_timer;
	impl->proc_dispatch_address = config->proc_dispatch_address;
	impl->debug_guest_call_address = config->debug_guest_call_address;
	impl->main_thread->is_main = 1;
	host_cond_init(&impl->main_thread->futex_waiter.cond);
	impl->main_thread->futex_waiter.cond_initialized = 1;
	host_cond_init(&impl->main_thread->io_cond);
	impl->main_thread->io_cond_initialized = 1;
	impl->main_thread->tid = config->tid ? config->tid :
		(config->pid ? config->pid : 1000u);
	impl->main_thread->last_syscall = UINT32_MAX;
	{
		const char *basename = strrchr(config->executable_guest_path, '/');
		basename = basename ? basename + 1 : config->executable_guest_path;
		size_t length = strlen(basename);
		if (length >= sizeof(impl->main_thread->name))
			length = sizeof(impl->main_thread->name) - 1u;
		memcpy(impl->main_thread->name, basename, length);
		impl->main_thread->name[length] = '\0';
	}
	impl->threads = impl->main_thread;
	impl->thread_count = 1;
	impl->pooled_engines = 0;
	impl->thread_high_water = 1;
	impl->diagnostic_epoch_ns = monotonic_nanoseconds();
	impl->guest_monotonic_origin_host_ns =
		impl->diagnostic_epoch_ns;
	impl->guest_monotonic_origin_value_ns =
		impl->diagnostic_epoch_ns;
	impl->guest_realtime_origin_host_ns =
		impl->diagnostic_epoch_ns;
	impl->guest_realtime_origin_value_ns =
		host_realtime_nanoseconds();
	set_thread_state_locked(
		impl->main_thread, ARM32_LINUX_THREAD_RUNNABLE,
		ARM32_LINUX_THREAD_WAIT_NONE);
	if (copy_text(impl->vfs.sysroot, sizeof(impl->vfs.sysroot), config->sysroot_path) != 0 ||
	    copy_text(impl->vfs.game_root, sizeof(impl->vfs.game_root), config->game_root_path) != 0 ||
	    copy_text(impl->vfs.state_root, sizeof(impl->vfs.state_root),
	              config->state_root_path) != 0 ||
	    copy_text(impl->executable, sizeof(impl->executable),
	              config->executable_guest_path) != 0 ||
	    (config->executable_target_guest_path &&
	     copy_text(
		     impl->executable_target, sizeof(impl->executable_target),
		     config->executable_target_guest_path) != 0))
		FAIL("ARM32 Linux path is too long");
	if (config->sysroot_archive_path) {
		if (copy_text(impl->vfs.sysroot, sizeof(impl->vfs.sysroot),
		              config->sysroot_archive_path) != 0 ||
		    kiki_host_fs_root_init_archive(
		        &impl->vfs.sysroot_fs, config->sysroot_archive_path,
		        KIKI_ROM_SET_ROOT_DIRECTORY, NULL) != 0)
			FAIL("cannot open the ARM32 sysroot in its ROM set");
	} else if (kiki_host_fs_root_init(
	               &impl->vfs.sysroot_fs, impl->vfs.sysroot, 0) != 0)
		FAIL("cannot securely open the ARM32 sysroot");
	if (config->spike2_boot_partition_view) {
		kiki_host_fs_metadata_t staged_boot;
		int staged_boot_result = kiki_host_fs_metadata(
			&impl->vfs.sysroot_fs, "mnt/boot/zImage", 1,
			&staged_boot);
		int staged_boot_error = staged_boot_result == 0 ? 0 : errno;
		if ((staged_boot_result != 0 && staged_boot_error != ENOENT) ||
		    (staged_boot_result == 0 &&
		     (staged_boot.is_directory || staged_boot.size == 0)))
			FAIL("cannot inspect the Spike 2 boot partition view");
		if (staged_boot_result != 0) {
			kiki_host_fs_metadata_t staged_directory;
			int staged_directory_result = kiki_host_fs_metadata(
				&impl->vfs.sysroot_fs, "mnt/boot", 1,
				&staged_directory);
			int staged_directory_error =
				staged_directory_result == 0 ? 0 : errno;
			if (staged_directory_result == 0) {
				if (!staged_directory.is_directory)
					FAIL("Spike 2 boot mountpoint is not a directory");
				kiki_host_fs_directory_t *directory = NULL;
				if (kiki_host_fs_directory_open(
				        &impl->vfs.sysroot_fs, "mnt/boot", 1,
				        &directory) != 0)
					FAIL("cannot inspect the Spike 2 boot mountpoint");
				char name[ARM32_LINUX_PATH_MAX];
				uint8_t type = 0;
				int next = kiki_host_fs_directory_next(
					directory, name, sizeof(name), &type, NULL);
				kiki_host_fs_directory_close(directory);
				if (next < 0)
					FAIL("cannot inspect the Spike 2 boot mountpoint");
				if (next > 0)
					FAIL("Spike 2 boot partition is incomplete");
			} else if (staged_directory_error != ENOENT)
				FAIL("cannot inspect the Spike 2 boot mountpoint");

			kiki_host_fs_metadata_t packaged_boot;
			int packaged_boot_result = kiki_host_fs_metadata(
				&impl->vfs.sysroot_fs, "boot/zImage", 1,
				&packaged_boot);
			int packaged_boot_error =
				packaged_boot_result == 0 ? 0 : errno;
			if ((packaged_boot_result != 0 && packaged_boot_error != ENOENT) ||
			    (packaged_boot_result == 0 &&
			     (packaged_boot.is_directory || packaged_boot.size == 0)))
				FAIL("cannot inspect the packaged Spike 2 boot image");
			if (packaged_boot_result != 0)
				FAIL("Spike 2 boot image is missing");
			/* Spike 2 libc system() cannot launch /bin/mount because this
			 * in-process kernel has no child-process model. Keep the two-file
			 * boot partition visible for the session instead; real staged
			 * partition contents always win over the package fallback. */
			if (packaged_boot_result == 0 &&
			    guest_vfs_set_readonly_mount(
			        &impl->vfs, "/mnt/boot", "/boot") != 0)
				FAIL("cannot configure the Spike 2 boot partition view");
		}
	}
	/* The extracted Stern trees are read-only for the run's lifetime (writable
	 * opens outside the state overlay fail EROFS), so the host probe cache may
	 * retain their positive results. The state root stays negative-only. */
	kiki_host_fs_root_enable_positive_cache(&impl->vfs.sysroot_fs);
	if (impl->vfs.state_root[0] &&
	    kiki_host_fs_root_init(&impl->vfs.state_fs, impl->vfs.state_root, 1) != 0)
		FAIL("cannot securely open the ARM32 state root");
	{
		if (config->game_guest_root_path) {
			if (config->game_guest_root_path[0] != '/' ||
			    copy_text(
				    impl->vfs.game_guest_root,
				    sizeof(impl->vfs.game_guest_root),
				    config->game_guest_root_path) != 0)
				FAIL("ARM32 game guest root is invalid");
		} else {
			char *slash = strrchr(impl->executable, '/');
			if (!slash || slash == impl->executable)
				FAIL("ARM32 executable must be inside a guest directory");
			size_t length = (size_t)(slash - impl->executable);
			if (length >= sizeof(impl->vfs.game_guest_root))
				FAIL("ARM32 game guest root is too long");
			memcpy(impl->vfs.game_guest_root, impl->executable, length);
			impl->vfs.game_guest_root[length] = '\0';
		}
		if (config->game_archive_path) {
			/* A ROM set's top level is the game directory itself. */
			static const char *const rom_set_hidden[] = {
				KIKI_ROM_SET_ROOT_DIRECTORY, KIKI_ROM_SET_BOOT_DIRECTORY, NULL};
			if (copy_text(impl->vfs.game_root, sizeof(impl->vfs.game_root),
			              config->game_archive_path) != 0 ||
			    kiki_host_fs_root_init_archive(
			        &impl->vfs.game_fs, config->game_archive_path, "",
			        rom_set_hidden) != 0)
				FAIL("cannot open the ARM32 game directory in its ROM set");
		} else if (impl->vfs.game_root[0]) {
			const char *host_guest_root = impl->vfs.game_guest_root;
			char target_directory[ARM32_LINUX_PATH_MAX];
			if (impl->executable_target[0]) {
				const char *target_slash =
					strrchr(impl->executable_target, '/');
				if (!target_slash ||
				    target_slash == impl->executable_target)
					FAIL("ARM32 executable target must be inside a guest directory");
				size_t target_length =
					(size_t)(target_slash - impl->executable_target);
				if (target_length >= sizeof(target_directory))
					FAIL("ARM32 executable target directory is too long");
				memcpy(
					target_directory, impl->executable_target,
					target_length);
				target_directory[target_length] = '\0';
				host_guest_root = target_directory;
			}
			char game_directory[ARM32_LINUX_PATH_MAX];
			if (join_host_path(
			        impl->vfs.game_root, host_guest_root,
			        game_directory, sizeof(game_directory)) != 0 ||
			    copy_text(
			        impl->vfs.game_root, sizeof(impl->vfs.game_root),
			        game_directory) != 0)
				FAIL("cannot securely open the ARM32 game directory");
			if (kiki_host_fs_root_init(
			        &impl->vfs.game_fs, impl->vfs.game_root, 0) != 0 &&
			    errno != ENOENT)
				FAIL("cannot securely open the ARM32 game directory");
			if (impl->vfs.game_fs.initialized)
				kiki_host_fs_root_enable_positive_cache(
					&impl->vfs.game_fs);
		}
	}
	if (impl->vfs.state_fs.initialized &&
	    guest_vfs_recover_persistent_state(&impl->vfs) != 0)
		FAIL("cannot recover the ARM32 state overlay");
	/* A materialized ARM32 sysroot contains real files. Guessing aliases
	 * from file contents here could silently redirect a valid guest path. */
	guest_vfs_configure_utc_localtime_fallback(&impl->vfs);
	copy_text(impl->vfs.cwd, sizeof(impl->vfs.cwd), "/");
	if (config->initial_cwd) {
		if (config->initial_cwd[0] != '/' ||
		    copy_text(
			    impl->vfs.cwd, sizeof(impl->vfs.cwd),
			    config->initial_cwd) != 0)
			FAIL("ARM32 initial cwd is invalid");
	} else {
		char *last_slash = strrchr(impl->executable, '/');
		if (last_slash && last_slash != impl->executable) {
			size_t length = (size_t)(last_slash - impl->executable);
			if (length < sizeof(impl->vfs.cwd)) {
				memcpy(impl->vfs.cwd, impl->executable, length);
				impl->vfs.cwd[length] = '\0';
			}
		}
	}
	impl->brk_base = config->heap_base;
	impl->brk_current = config->heap_base;
	uint32_t heap_size = config->heap_size ? config->heap_size : 0x04000000u;
	if (!impl->brk_base || (impl->brk_base & (ARM32_PAGE_SIZE - 1u)) ||
	    (uint64_t)impl->brk_base + heap_size > UINT32_MAX)
		FAIL("invalid ARM32 heap range");
	impl->brk_limit = impl->brk_base + heap_size;
	impl->heap_committed_size = 0;
	if (guest_mem_reserve_lazy_cpu(&impl->heap, impl->brk_base, heap_size) != KIKI_CPU_OK)
		FAIL("cannot reserve ARM32 heap");
	impl->heap_page_protections = create_page_protections(
		heap_size, KIKI_CPU_READ | KIKI_CPU_WRITE);
	if (!impl->heap_page_protections)
		FAIL("cannot track ARM32 heap protections");
	impl->mmap_base = config->mmap_base ? config->mmap_base : 0x20000000u;
	impl->mmap_limit = config->mmap_limit ? config->mmap_limit : 0xb0000000u;
	impl->mmap_cursor = impl->mmap_base;
	if (impl->mmap_base >= impl->mmap_limit ||
	    (impl->mmap_base & (ARM32_PAGE_SIZE - 1u)) ||
	    (impl->mmap_limit & (ARM32_PAGE_SIZE - 1u)) ||
	    impl->mmap_base < ARM32_PAGE_SIZE)
		FAIL("invalid ARM32 mmap arena");
	if (guest_mem_create_cpu(
	        &impl->return_trampoline, impl->main_thread->cpu,
	        impl->mmap_base - ARM32_PAGE_SIZE,
	        ARM32_PAGE_SIZE) != KIKI_CPU_OK)
		FAIL("cannot map ARM32 timer return trampoline");
	{
		const uint32_t instructions[] = {
			ARM32_RETURN_TRAMPOLINE_POP_REGS,
			ARM32_RETURN_TRAMPOLINE_SKIP_PAD,
			ARM32_RETURN_TRAMPOLINE_POP_PC,
		};
		const uint32_t signal_instructions[] = {
			ARM32_SIGNAL_TRAMPOLINE_POP_REGS,
			ARM32_SIGNAL_TRAMPOLINE_SKIP_PAD,
			ARM32_RETURN_TRAMPOLINE_POP_PC,
		};
		memcpy(
			impl->return_trampoline.host, instructions,
			sizeof(instructions));
		memcpy(
			(unsigned char *)impl->return_trampoline.host +
				ARM32_SIGNAL_TRAMPOLINE_OFFSET,
			signal_instructions, sizeof(signal_instructions));
	}
	if (kiki_cpu_protect(
	        impl->main_thread->cpu, impl->return_trampoline.base, impl->return_trampoline.size,
	        KIKI_CPU_READ | KIKI_CPU_EXEC) != KIKI_CPU_OK)
		FAIL("cannot protect ARM32 timer return trampoline");
	impl->stack_limit = config->stack_limit ? config->stack_limit : 0x01000000u;
	impl->pid = config->pid ? config->pid : 1000u;
	impl->next_tid = impl->main_thread->tid + 1u;
	impl->random_state = 0x4b494b49u;
	impl->creation_mask = ARM32_DEFAULT_UMASK;
	impl->fds[0].type = FD_STDIN; impl->fds[0].file = stdin; impl->fds[0].inode = 1;
	impl->fds[1].type = FD_STDOUT; impl->fds[1].file = stdout; impl->fds[1].inode = 2;
	impl->fds[2].type = FD_STDERR; impl->fds[2].file = stderr; impl->fds[2].inode = 3;
	if (install_thread_hooks(impl->main_thread, error) != 0)
		goto failure;
	if (error) *error = NULL;
	return 0;

failure:
	arm32_linux_destroy(linux);
	return -1;
#undef FAIL
}

static void request_stop(
	arm32_linux_t *linux, int wake_uart)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->locks_initialized) return;
	host_mutex_lock(&impl->state_lock);
	request_process_stop_locked(impl);
	host_mutex_unlock(&impl->state_lock);
	wake_device_waiters_for_stop(impl, wake_uart);
}

void arm32_linux_request_stop(arm32_linux_t *linux)
{
	request_stop(linux, 1);
}

static void pause_clock_write_locked(arm32_linux_impl_t *impl, int paused)
{
	/* Sample time inside the write interval. Otherwise a reader could
	 * publish a later running timestamp just before the clock freezes. */
	atomic_fetch_add(&impl->pause_seq, 1u);
	uint64_t now = monotonic_nanoseconds();
	if (paused) {
		atomic_store(&impl->pause_started_host_ns, now ? now : 1u);
	} else {
		uint64_t started = atomic_load(&impl->pause_started_host_ns);
		if (started && now > started)
			atomic_fetch_add(&impl->paused_total_ns, now - started);
		atomic_store(&impl->pause_started_host_ns, 0u);
	}
	atomic_fetch_add(&impl->pause_seq, 1u);
}

int arm32_linux_set_paused(arm32_linux_t *linux, int paused)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl)
		return -1;
	paused = paused != 0;
	host_mutex_lock(&impl->state_lock);
	if (impl->execution_paused == paused) {
		host_mutex_unlock(&impl->state_lock);
		return 0;
	}
	pause_clock_write_locked(impl, paused);
	if (paused) {
		boot_ff_disarm_locked(impl, "paused");
		impl->execution_paused = 1;
		atomic_store_explicit(&impl->pause_requested, 1, memory_order_release);
		request_execution_interrupt_locked(impl);
		/* Concurrent executors leave at their next block boundary. */
		if (impl->active_executors && !impl->stop_requested) {
			impl->execution_waiters++;
			while (impl->active_executors && !impl->stop_requested)
				(void)host_cond_timedwait(
					&impl->execution_cond, &impl->state_lock, 10u);
			impl->execution_waiters--;
		}
	} else {
		impl->execution_paused = 0;
		atomic_store_explicit(&impl->pause_requested, 0, memory_order_release);
		atomic_store_explicit(
			&impl->execution_interrupt_requested,
			(impl->stop_requested || checkpoint_requested(impl) ||
			 impl->topology_exclusive) ? 1 : 0,
			memory_order_release);
		signal_execution_state_locked(impl);
		signal_timer_state_locked(impl);
	}
	/* Cooperative mode is not waited for here: the BQL owner may be inside
	 * a syscall that waits on the caller. It finishes its bounded slice, and
	 * every later owner observes the pause before it executes. */
	host_mutex_unlock(&impl->state_lock);
	return 0;
}

int arm32_linux_is_paused(const arm32_linux_t *linux)
{
	return execution_pause_requested(implementation(linux));
}

void arm32_linux_set_startup_root_completed(arm32_linux_t *linux, int completed)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl)
		return;
	atomic_store_explicit(
		&impl->boot_startup_root_completed, completed != 0 ? 1 : 0,
		memory_order_release);
}

void arm32_linux_disarm_boot_fast_forward(arm32_linux_t *linux, const char *reason)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl)
		return;
	if (!atomic_load_explicit(&impl->boot_ff_armed, memory_order_acquire) &&
	    atomic_load_explicit(&impl->boot_ff_disarmed, memory_order_acquire))
		return;
	host_mutex_lock(&impl->state_lock);
	boot_ff_disarm_locked(impl, reason);
	host_mutex_unlock(&impl->state_lock);
}

uint64_t arm32_linux_boot_clock_offset_ns(const arm32_linux_t *linux)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl)
		return 0u;
	return atomic_load_explicit(
		&impl->boot_clock_offset_ns, memory_order_acquire);
}

#if defined(KIKI_ARM32_LINUX_TEST_SUPPORT)
void arm32_linux_test_before_execution_enter_once(
	arm32_linux_t *linux, void (*hook)(void *), void *user)
{
	arm32_linux_impl_t *impl = implementation(linux);
	host_mutex_lock(&impl->state_lock);
	impl->test_before_execution_enter = hook;
	impl->test_before_execution_enter_user = user;
	host_mutex_unlock(&impl->state_lock);
}

int arm32_linux_test_checkpoint_requested(arm32_linux_t *linux)
{
	return checkpoint_requested(implementation(linux));
}

void arm32_linux_test_request_stop_without_uart_wake(
	arm32_linux_t *linux)
{
	request_stop(linux, 0);
}
#endif

void arm32_linux_notify_node_request_space(arm32_linux_t *linux)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->uart_sync_initialized)
		return;
	host_mutex_lock(&impl->uart_lock);
	signal_node_request_space_locked(impl);
	host_mutex_unlock(&impl->uart_lock);
}

void arm32_linux_join_threads(arm32_linux_t *linux)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->main_thread) return;
	/* Joining occurs after process stop (or in a focused test whose main engine
	 * is idle), so the list no longer gains new entries. */
	for (arm32_linux_thread_t *thread = impl->threads; thread; thread = thread->next) {
		if (!thread->is_main && thread->host_thread) {
			host_thread_join(thread->host_thread);
			thread->host_thread = NULL;
		}
	}
	/* Detach the completed list under the same lock used by diagnostics before
	 * freeing child records, so an in-process observer never walks freed state. */
	host_mutex_lock(&impl->state_lock);
	arm32_linux_thread_t *detached = impl->threads;
	for (arm32_linux_thread_t *t = detached; t; t = t->next) {
		if (!t->is_main)
			transfer_thread_fast_counters_locked(impl, t);
	}
	impl->main_thread->next = NULL;
	impl->threads = impl->main_thread;
	impl->thread_count = 1;
	impl->pooled_engines = 0;
	impl->runnable_threads =
		impl->main_thread->diagnostic_state == ARM32_LINUX_THREAD_RUNNABLE;
	impl->waiting_threads =
		impl->main_thread->diagnostic_state == ARM32_LINUX_THREAD_WAITING;
	impl->done_threads =
		impl->main_thread->diagnostic_state == ARM32_LINUX_THREAD_DONE;
	host_mutex_unlock(&impl->state_lock);
	arm32_linux_thread_t *thread = detached;
	while (thread) {
		arm32_linux_thread_t *next = thread->next;
		if (!thread->is_main)
			destroy_child(thread);
		thread = next;
	}
}

uint32_t arm32_linux_thread_count(const arm32_linux_t *linux)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl) return 0;
	host_mutex_lock(&impl->state_lock);
	uint32_t count = impl->thread_count;
	host_mutex_unlock(&impl->state_lock);
	return count;
}

uint32_t arm32_linux_clone_count(const arm32_linux_t *linux)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl) return 0;
	host_mutex_lock(&impl->state_lock);
	uint32_t count = impl->successful_clones;
	host_mutex_unlock(&impl->state_lock);
	return count;
}

void arm32_linux_engine_pool_diagnostics(
	const arm32_linux_t *linux, uint32_t *idle, uint64_t *reused)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl) return;
	host_mutex_lock(&impl->state_lock);
	if (idle) *idle = impl->pooled_engines;
	if (reused) *reused = impl->reused_engines;
	host_mutex_unlock(&impl->state_lock);
}

uint64_t arm32_linux_syscall_count(const arm32_linux_t *linux)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl) return 0;
	host_mutex_lock(&impl->state_lock);
	uint64_t count = arm32_total_syscalls_locked(impl);
	host_mutex_unlock(&impl->state_lock);
	return count;
}

int arm32_linux_last_fault_cpu(
	const arm32_linux_t *linux, uint32_t *tid, uint32_t *pc,
	uint32_t *cpsr, uint32_t *instruction, kiki_cpu_status_t *error)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl) return -1;
	host_mutex_lock(&impl->state_lock);
	kiki_cpu_status_t fault = impl->fault_error;
	if (tid) *tid = impl->fault_tid;
	if (pc) *pc = impl->fault_pc;
	if (cpsr) *cpsr = impl->fault_cpsr;
	if (instruction) *instruction = impl->fault_instruction;
	if (error) *error = fault;
	host_mutex_unlock(&impl->state_lock);
	return fault == KIKI_CPU_OK ? -1 : 0;
}

int arm32_linux_last_memory_fault_cpu(
	const arm32_linux_t *linux, kiki_cpu_status_t *status,
	uint32_t *address, uint32_t *size,
	uint64_t *value, uint32_t *mapping_base, uint32_t *mapping_size,
	uint32_t *recorded_protection, uint32_t *parent_protection,
	uint32_t *child_protection, uint32_t *r0, uint32_t *r1, uint32_t *r2,
	uint32_t *r3, uint32_t *r4, uint32_t *r5, uint32_t *r6, uint32_t *r7,
	uint32_t *lr)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl) return -1;
	host_mutex_lock(&impl->state_lock);
	int valid =
		impl->fault_memory_valid &&
		impl->fault_memory_tid == impl->fault_tid;
	if (status) *status = impl->fault_memory_status;
	if (address) *address = impl->fault_memory_address;
	if (size) *size = impl->fault_memory_size;
	if (value) *value = impl->fault_memory_value;
	if (mapping_base) *mapping_base = impl->fault_memory_mapping_base;
	if (mapping_size) *mapping_size = impl->fault_memory_mapping_size;
	if (recorded_protection)
		*recorded_protection = impl->fault_memory_recorded_protection;
	if (parent_protection) *parent_protection = impl->fault_memory_parent_protection;
	if (child_protection) *child_protection = impl->fault_memory_child_protection;
	if (r0) *r0 = impl->fault_memory_r0;
	if (r1) *r1 = impl->fault_memory_r1;
	if (r2) *r2 = impl->fault_memory_r2;
	if (r3) *r3 = impl->fault_memory_r3;
	if (r4) *r4 = impl->fault_memory_r4;
	if (r5) *r5 = impl->fault_memory_r5;
	if (r6) *r6 = impl->fault_memory_r6;
	if (r7) *r7 = impl->fault_memory_r7;
	if (lr) *lr = impl->fault_memory_lr;
	host_mutex_unlock(&impl->state_lock);
	return valid ? 0 : -1;
}

int arm32_linux_has_main_cpu(const arm32_linux_t *linux)
{
	arm32_linux_impl_t *impl = implementation(linux);
	return impl && impl->main_thread;
}

int arm32_linux_run_cpu(
	arm32_linux_t *linux, uint32_t start_pc, kiki_cpu_status_t *run_error)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->main_thread || !start_pc) {
		if (run_error) *run_error = KIKI_CPU_INVALID_ARGUMENT;
		return -1;
	}
	uint32_t engine_pc = start_pc & ~UINT32_C(1);
	uint32_t cpsr = 0;
	kiki_cpu_status_t pc_error = kiki_cpu_read_register(
		impl->main_thread->cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0},
		&cpsr, sizeof(cpsr));
	if (pc_error == KIKI_CPU_OK)
		pc_error = kiki_cpu_write_register(
			impl->main_thread->cpu, (kiki_cpu_register_t){KIKI_CPU_PC, 0},
			&engine_pc, sizeof(engine_pc));
	/* A new entry selects instruction state explicitly. Register-write side
	 * effects differ between backends; stale Thumb state must not override an
	 * ARM entry, nor may a native PC write clear a requested Thumb entry. */
	cpsr = (cpsr & ~UINT32_C(0x20)) | ((start_pc & 1u) ? 0x20u : 0u);
	if (pc_error == KIKI_CPU_OK)
		pc_error = kiki_cpu_write_register(
			impl->main_thread->cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0},
			&cpsr, sizeof(cpsr));
	if (pc_error != KIKI_CPU_OK) {
		if (run_error)
			*run_error = pc_error;
		return -1;
	}
	host_mutex_lock(&impl->state_lock);
	if (impl->boot_ff_enabled &&
	    !atomic_load_explicit(&impl->boot_ff_disarmed, memory_order_acquire))
		atomic_store_explicit(&impl->boot_ff_armed, 1, memory_order_release);
	if (impl->boot_profile && !impl->boot_profile->start_ns) {
		uint64_t now = monotonic_nanoseconds();
		impl->boot_profile->start_ns = now;
		impl->boot_profile->last_state_ns = now;
	}
	impl->main_thread->done = 0;
	impl->main_thread->start_pc = start_pc;
	impl->main_thread->start_thumb = (start_pc & 1u) != 0;
	impl->main_thread->current_pc = start_pc;
	set_thread_state_locked(
		impl->main_thread, ARM32_LINUX_THREAD_RUNNABLE,
		ARM32_LINUX_THREAD_WAIT_NONE);
	host_mutex_unlock(&impl->state_lock);
	run_thread(impl->main_thread);
	boot_profile_freeze(impl);
	arm32_linux_request_stop(linux);
	arm32_linux_join_threads(linux);
	boot_profile_dump(impl);
	if (run_error) *run_error = impl->main_thread->run_error;
	return impl->main_thread->run_error == KIKI_CPU_OK ? 0 : -1;
}

void arm32_linux_destroy(arm32_linux_t *linux)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl) return;
	arm32_linux_request_stop(linux);
	arm32_linux_join_threads(linux);
	arm32_linux_drain_lock_events(linux);
	boot_profile_dump(impl);
	for (size_t i = 0; i < sizeof(impl->open_failures) / sizeof(impl->open_failures[0]); ++i)
		summarize_open_failure(&impl->open_failures[i]);
	if (impl->debug_logs && impl->suppressed_enotdir_opens > 8u) {
		(void)kiki_run_log_printf(
			"open_failures.log",
			"[open-failures] suppressed %llu additional ENOTDIR(O_DIRECTORY) probes\n",
			(unsigned long long)(impl->suppressed_enotdir_opens - 8u));
	}
	free(impl->boot_profile);
	impl->boot_profile = NULL;
	dependency_trace_dump_and_destroy(impl);
	(void)kiki_run_log_printf(
		"fd_evidence.log",
		"[fd-evidence] totals stdout writes=%llu bytes=%llu "
		"stderr writes=%llu bytes=%llu\n",
		(unsigned long long)impl->stdio_tap_calls[0],
		(unsigned long long)impl->stdio_tap_bytes[0],
		(unsigned long long)impl->stdio_tap_calls[1],
		(unsigned long long)impl->stdio_tap_bytes[1]);
	kiki_cpu_t *main_cpu = impl->main_thread ? impl->main_thread->cpu : NULL;
	if (impl->main_thread)
		uninstall_thread_hooks(impl->main_thread);

	for (int fd = 3; fd < ARM32_LINUX_FD_MAX; fd++) {
		if (impl->fds[fd].type == FD_HOST_FILE && impl->fds[fd].file)
			fclose(impl->fds[fd].file);
		else if (impl->fds[fd].type == FD_HOST_DIRECTORY)
			destroy_directory(impl->fds[fd].directory);
		else if (impl->fds[fd].type == FD_KIKI_GL ||
		         impl->fds[fd].type == FD_PROC_TEXT ||
		         impl->fds[fd].type == FD_GPIO_SYSFS ||
		         impl->fds[fd].type == FD_NETLINK_ROUTE)
			release_gl_response(&impl->fds[fd]);
		else if (impl->fds[fd].type == FD_LOCAL_STREAM)
			release_fd_local_stream(impl, impl->fds[fd].local_stream);
		else if (impl->fds[fd].type == FD_HTTP_STREAM)
			release_http_stream(&impl->fds[fd]);
		else if (impl->fds[fd].type == FD_LOCAL_SOCKET)
			release_listener_pending(impl, &impl->fds[fd]);
	}
	release_local_stream(impl->agent_service_endpoint);
	impl->agent_service_endpoint = NULL;
	for (int index = 0; index < ARM32_LINUX_MAP_MAX; index++) {
		arm32_mapping_t *mapping = &impl->mappings[index];
		if (!mapping->active) continue;
		if (main_cpu) (void)kiki_cpu_unmap(main_cpu, mapping->base, mapping->size);
		release_mapping_backing(mapping);
		free(mapping->page_protections);
		free(mapping->page_present);
	}
	if (impl->heap.host) {
		if (main_cpu && impl->heap_committed_size)
			(void)kiki_cpu_unmap(main_cpu, impl->heap.base, impl->heap_committed_size);
		guest_mem_destroy(&impl->heap);
		impl->heap_committed_size = 0;
	}
	if (impl->return_trampoline.host) {
		if (main_cpu)
			(void)kiki_cpu_unmap(main_cpu, impl->return_trampoline.base, impl->return_trampoline.size);
		guest_mem_destroy(&impl->return_trampoline);
	}
	free(impl->heap_page_protections);
	for (size_t index = 0; index < impl->fixed_region_count; index++)
		free(impl->fixed_regions[index].page_protections);
	if (impl->main_thread && impl->main_thread->futex_waiter.cond_initialized)
		host_cond_destroy(&impl->main_thread->futex_waiter.cond);
	if (impl->main_thread && impl->main_thread->io_cond_initialized)
		host_cond_destroy(&impl->main_thread->io_cond);
	if (impl->main_thread && impl->main_thread->owns_cpu)
		kiki_cpu_destroy(impl->main_thread->cpu);
	free(impl->main_thread);
	if (impl->uart_sync_initialized) {
		host_cond_destroy(&impl->node_request_space);
		host_cond_destroy(&impl->uart_ready);
		host_mutex_destroy(&impl->uart_lock);
	}
	if (impl->locks_initialized) {
		host_mutex_destroy(&impl->switch_trace_lock);
		host_cond_destroy(&impl->timer_ready_cond);
		host_cond_destroy(&impl->io_ready_cond);
		host_cond_destroy(&impl->execution_cond);
		host_cond_destroy(&impl->service_cond);
		host_mutex_destroy(&impl->service_lock);
		host_cond_destroy(&impl->read_done);
		host_mutex_destroy(&impl->bql);
		host_mutex_destroy(&impl->state_lock);
	}
	if (impl->futex_sync_initialized)
		host_mutex_destroy(&impl->futex_lock);
	kiki_host_fs_root_destroy(&impl->vfs.state_fs);
	kiki_host_fs_root_destroy(&impl->vfs.game_fs);
	kiki_host_fs_root_destroy(&impl->vfs.sysroot_fs);
	if (impl->owns_cpu_domain)
		(void)kiki_cpu_domain_destroy(impl->cpu_domain);
	free(impl);
	linux->implementation = NULL;
}

int arm32_linux_stopped_on_fatal_signal(const arm32_linux_t *linux)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl) return 0;
	host_mutex_lock(&impl->state_lock);
	int stopped = impl->stopped_fatal_signal;
	host_mutex_unlock(&impl->state_lock);
	return stopped;
}

int arm32_linux_fatal_signal_detail(
	const arm32_linux_t *linux, uint32_t *signal, uint32_t *tid,
	uint32_t *target_tid, uint32_t *pc)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl) return 0;
	host_mutex_lock(&impl->state_lock);
	int stopped = impl->stopped_fatal_signal;
	if (signal) *signal = impl->fatal_signal;
	if (tid) *tid = impl->fatal_signal_tid;
	if (target_tid) *target_tid = impl->fatal_signal_target_tid;
	if (pc) *pc = impl->fatal_signal_pc;
	host_mutex_unlock(&impl->state_lock);
	return stopped;
}

int arm32_linux_guest_exit_detail(
	const arm32_linux_t *linux, uint32_t *syscall_number, uint32_t *status,
	uint32_t *tid, uint32_t *pc)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl) return 0;
	host_mutex_lock(&impl->state_lock);
	int stopped = impl->stopped_guest_exit;
	if (syscall_number) *syscall_number = impl->guest_exit_syscall;
	if (status) *status = impl->guest_exit_status;
	if (tid) *tid = impl->guest_exit_tid;
	if (pc) *pc = impl->guest_exit_pc;
	host_mutex_unlock(&impl->state_lock);
	return stopped;
}

int arm32_linux_stopped_on_unknown(const arm32_linux_t *linux)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl) return 0;
	host_mutex_lock(&impl->state_lock);
	int stopped = impl->stopped_unknown;
	host_mutex_unlock(&impl->state_lock);
	return stopped;
}

uint32_t arm32_linux_unknown_number(const arm32_linux_t *linux)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl) return 0;
	host_mutex_lock(&impl->state_lock);
	uint32_t number = impl->unknown_number;
	host_mutex_unlock(&impl->state_lock);
	return number;
}

uint32_t arm32_linux_unknown_tid(const arm32_linux_t *linux)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl) return 0;
	host_mutex_lock(&impl->state_lock);
	uint32_t tid = impl->unknown_tid;
	host_mutex_unlock(&impl->state_lock);
	return tid;
}

uint32_t arm32_linux_unknown_pc(const arm32_linux_t *linux)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl) return 0;
	host_mutex_lock(&impl->state_lock);
	uint32_t pc = impl->unknown_pc;
	host_mutex_unlock(&impl->state_lock);
	return pc;
}

int arm32_linux_unknown_arguments(
	const arm32_linux_t *linux, uint32_t arguments[7])
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !arguments) return -1;
	host_mutex_lock(&impl->state_lock);
	int result = impl->unknown_syscall_total ? 0 : -1;
	if (result == 0)
		memcpy(
			arguments, impl->unknown_arguments,
			sizeof(impl->unknown_arguments));
	host_mutex_unlock(&impl->state_lock);
	return result;
}

void arm32_linux_clear_unknown(arm32_linux_t *linux)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl) return;
	host_mutex_lock(&impl->state_lock);
	impl->stopped_unknown = 0;
	impl->unknown_tid = 0;
	impl->unknown_number = 0;
	impl->unknown_pc = 0;
	memset(impl->unknown_arguments, 0, sizeof(impl->unknown_arguments));
	memset(impl->unknown_syscalls, 0, sizeof(impl->unknown_syscalls));
	impl->unknown_syscall_write_index = 0;
	impl->unknown_syscall_count = 0;
	impl->unknown_syscall_total = 0;
	host_mutex_unlock(&impl->state_lock);
}

int arm32_linux_unknown_syscall_diagnostics(
	const arm32_linux_t *linux,
	arm32_linux_unknown_syscall_diagnostics_t *diagnostics)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !diagnostics) return -1;
	host_mutex_lock(&impl->state_lock);
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->entry_count = impl->unknown_syscall_count;
	diagnostics->total_events = impl->unknown_syscall_total;
	diagnostics->overwritten_events =
		impl->unknown_syscall_total - impl->unknown_syscall_count;
	uint32_t first = impl->unknown_syscall_count ==
		ARM32_LINUX_UNKNOWN_SYSCALL_CAPACITY
		? impl->unknown_syscall_write_index : 0u;
	for (uint32_t index = 0; index < impl->unknown_syscall_count; index++)
		diagnostics->entries[index] = impl->unknown_syscalls[
			(first + index) % ARM32_LINUX_UNKNOWN_SYSCALL_CAPACITY];
	host_mutex_unlock(&impl->state_lock);
	return 0;
}

int arm32_linux_recent_syscall_diagnostics(
	const arm32_linux_t *linux,
	arm32_linux_recent_syscall_diagnostics_t *diagnostics)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !diagnostics) return -1;
	host_mutex_lock(&impl->state_lock);
	memset(diagnostics, 0, sizeof(*diagnostics));
	uint64_t total_events = arm32_total_syscalls_locked(impl);
	diagnostics->entry_count = impl->recent_syscall_count;
	diagnostics->total_events = total_events;
	diagnostics->overwritten_events = total_events >
		impl->recent_syscall_count
		? total_events - impl->recent_syscall_count : 0;
	uint32_t first = impl->recent_syscall_count ==
		ARM32_LINUX_RECENT_SYSCALL_CAPACITY
		? impl->recent_syscall_write_index : 0u;
	for (uint32_t index = 0; index < impl->recent_syscall_count; index++)
		diagnostics->entries[index] = impl->recent_syscalls[
			(first + index) % ARM32_LINUX_RECENT_SYSCALL_CAPACITY];
	host_mutex_unlock(&impl->state_lock);
	return 0;
}

int arm32_linux_tick_spike2_devices(arm32_linux_t *linux)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->spike2_uart)
		return 0;
	if (!spike2_uart_has_periodic_tick(impl->spike2_uart)) {
		uint64_t boot_offset_ms = atomic_load_explicit(
			&impl->boot_clock_offset_ns, memory_order_acquire) /
			UINT64_C(1000000);
		uint64_t raw_ms = host_now_ms();
		uint64_t now_ms = raw_ms > UINT64_MAX - boot_offset_ms
			? UINT64_MAX : raw_ms + boot_offset_ms;
		spike2_uart_note_host_time_ms(impl->spike2_uart, now_ms);
		return 0;
	}
	/* Guest UART writes also own this lock while publishing outputs. Sample
	 * the unified device clock inside uart_lock so host ticks and guest
	 * UART commands always observe a single strictly monotonic timeline. */
	host_mutex_lock(&impl->uart_lock);
	uint64_t boot_offset_ns = atomic_load_explicit(
		&impl->boot_clock_offset_ns, memory_order_acquire);
	uint64_t boot_offset_ms = boot_offset_ns / UINT64_C(1000000);
	uint64_t raw_ms = host_now_ms();
	uint64_t now_ms = raw_ms > UINT64_MAX - boot_offset_ms
		? UINT64_MAX : raw_ms + boot_offset_ms;
	uint64_t raw_ns = host_now_ns();
	uint64_t now_ns = raw_ns > UINT64_MAX - boot_offset_ns
		? UINT64_MAX : raw_ns + boot_offset_ns;
	spike2_uart_note_host_time_ms(impl->spike2_uart, now_ms);
	int had_pending = spike2_uart_pending(impl->spike2_uart) != 0;
	spike2_uart_motor_tick(impl->spike2_uart, now_ms);
	spike2_uart_sensor_tick(impl->spike2_uart);
	spike2_uart_lcd_tick(impl->spike2_uart, now_ns);
	spike2_uart_lighting_tick(impl->spike2_uart, now_ns);
	int has_pending = !had_pending && spike2_uart_pending(impl->spike2_uart) != 0;
	if (has_pending)
		signal_uart_ready_locked(impl);
	host_mutex_unlock(&impl->uart_lock);
	if (has_pending)
		signal_io_state_mask(impl, ARM32_IO_MASK_BIT(FD_SPIKE2_UART));
	return 1;
}

int arm32_linux_bridge_lighting_snapshot(const arm32_linux_t *linux,
	struct nodebus_bridge_lamp *lamp, uint64_t *sample_ns)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->spike2_uart || !lamp || !sample_ns)
		return -1;
	host_mutex_lock(&impl->uart_lock);
	uint64_t raw_ns = host_now_ns();
	uint64_t boot_offset_ns = atomic_load_explicit(
		&impl->boot_clock_offset_ns, memory_order_acquire);
	*sample_ns = raw_ns > UINT64_MAX - boot_offset_ns
		? UINT64_MAX : raw_ns + boot_offset_ns;
	*lamp = impl->spike2_uart->bridge_lamp;
	host_mutex_unlock(&impl->uart_lock);
	return 0;
}

int arm32_linux_driver_command_diagnostics(
	const arm32_linux_t *linux,
	struct spike2_uart_driver_command_diagnostics *diagnostics)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->spike2_uart || !diagnostics)
		return -1;
	host_mutex_lock(&impl->uart_lock);
	int result = spike2_uart_driver_command_diagnostics(
		impl->spike2_uart, diagnostics);
	host_mutex_unlock(&impl->uart_lock);
	return result;
}

int arm32_linux_input_response_diagnostics(
	const arm32_linux_t *linux,
	struct spike2_uart_input_response_diagnostics *diagnostics)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->spike2_uart || !diagnostics)
		return -1;
	host_mutex_lock(&impl->uart_lock);
	int result = spike2_uart_input_response_diagnostics(
		impl->spike2_uart, diagnostics);
	host_mutex_unlock(&impl->uart_lock);
	return result;
}

int arm32_linux_uart_read_provenance_diagnostics(
	const arm32_linux_t *linux,
	struct spike2_uart_read_provenance_diagnostics *diagnostics)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->spike2_uart || !diagnostics)
		return -1;
	host_mutex_lock(&impl->uart_lock);
	int result = spike2_uart_read_provenance_diagnostics(
		impl->spike2_uart, diagnostics);
	host_mutex_unlock(&impl->uart_lock);
	return result;
}

int arm32_linux_clear_uart_read_provenance(arm32_linux_t *linux)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->spike2_uart)
		return -1;
	host_mutex_lock(&impl->uart_lock);
	spike2_uart_clear_read_provenance(impl->spike2_uart);
	host_mutex_unlock(&impl->uart_lock);
	return 0;
}

int arm32_linux_last_madvise(
	const arm32_linux_t *linux, uint32_t *address, uint32_t *length,
	uint32_t *advice, uint32_t *count)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl) return -1;
	host_mutex_lock(&impl->state_lock);
	uint32_t observed = impl->madvise_count;
	if (address) *address = impl->last_madvise_address;
	if (length) *length = impl->last_madvise_length;
	if (advice) *advice = impl->last_madvise_advice;
	if (count) *count = observed;
	host_mutex_unlock(&impl->state_lock);
	return observed ? 0 : -1;
}

int arm32_linux_allocator_diagnostics(
	const arm32_linux_t *linux,
	arm32_linux_allocator_diagnostics_t *diagnostics)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !diagnostics) return -1;
	host_mutex_lock(&impl->state_lock);
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->brk_rejection_count = impl->brk_rejection_count;
	diagnostics->last_failed_brk_requested = impl->last_failed_brk_requested;
	diagnostics->last_failed_brk_current = impl->last_failed_brk_current;
	diagnostics->last_failed_brk_limit = impl->last_failed_brk_limit;
	diagnostics->mmap_failure_count = impl->mmap_failure_count;
	diagnostics->last_failed_mmap_requested = impl->last_failed_mmap_requested;
	diagnostics->last_failed_mmap_length = impl->last_failed_mmap_length;
	diagnostics->last_failed_mmap_protection = impl->last_failed_mmap_protection;
	diagnostics->last_failed_mmap_flags = impl->last_failed_mmap_flags;
	diagnostics->last_failed_mmap_active_maps = impl->last_failed_mmap_active_maps;
	diagnostics->mmap_capacity = ARM32_LINUX_MAP_MAX;
	diagnostics->last_failed_mmap_cursor = impl->last_failed_mmap_cursor;
	diagnostics->mmap_limit = impl->mmap_limit;
	diagnostics->last_failed_mmap_reason = impl->last_failed_mmap_reason;
	host_mutex_unlock(&impl->state_lock);
	return 0;
}

int arm32_linux_clone_diagnostics(
	const arm32_linux_t *linux,
	arm32_linux_clone_diagnostics_t *diagnostics)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !diagnostics) return -1;
	host_mutex_lock(&impl->state_lock);
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->attempts = impl->clone_attempts;
	diagnostics->failures = impl->clone_failures;
	memcpy(diagnostics->failure_counts, impl->clone_failure_counts,
	       sizeof(diagnostics->failure_counts));
	diagnostics->last_failure_sequence = impl->last_clone_failure_sequence;
	diagnostics->last_syscall_sequence = impl->last_clone_syscall_sequence;
	diagnostics->successful_clones = impl->successful_clones;
	diagnostics->thread_capacity = ARM32_LINUX_THREAD_MAX;
	diagnostics->thread_count = impl->thread_count;
	diagnostics->thread_high_water = impl->thread_high_water;
	diagnostics->last_parent_tid = impl->last_clone_parent_tid;
	diagnostics->last_pc = impl->last_clone_pc;
	diagnostics->last_stage = impl->last_clone_stage;
	diagnostics->last_guest_errno = impl->last_clone_guest_errno;
	diagnostics->last_host_error = impl->last_clone_host_error;
	diagnostics->last_native_error = impl->last_clone_native_error;
	diagnostics->last_thread_count = impl->last_clone_thread_count;
	memcpy(diagnostics->last_arguments, impl->last_clone_arguments,
	       sizeof(diagnostics->last_arguments));
	host_mutex_unlock(&impl->state_lock);
	return 0;
}

static int arm32_scheduler_snapshot(
	const arm32_linux_t *linux,
	arm32_linux_scheduler_diagnostics_t *diagnostics, int nonblocking)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !diagnostics) return -1;
	uint64_t now = monotonic_nanoseconds();
	if (nonblocking) {
		if (!host_mutex_trylock(&impl->state_lock)) return -1;
	} else {
		host_mutex_lock(&impl->state_lock);
	}
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->thread_count = impl->thread_count;
	diagnostics->thread_high_water = impl->thread_high_water;
	diagnostics->runnable_threads = impl->runnable_threads;
	diagnostics->waiting_threads = impl->waiting_threads;
	diagnostics->done_threads = impl->done_threads;
	diagnostics->runnable_high_water = impl->runnable_high_water;
	diagnostics->waiting_high_water = impl->waiting_high_water;
	diagnostics->done_high_water = impl->done_high_water;
	diagnostics->uptime_ms = now >= impl->diagnostic_epoch_ns
		? (now - impl->diagnostic_epoch_ns) / UINT64_C(1000000) : 0;
	diagnostics->total_syscalls = arm32_total_syscalls_locked(impl);

	size_t count = 0;
	for (arm32_linux_thread_t *thread = impl->threads;
	     thread && count < ARM32_LINUX_SCHEDULER_THREAD_CAPACITY;
	     thread = thread->next) {
		arm32_linux_thread_diagnostics_t entry;
		if (thread->pooled) continue;
		memset(&entry, 0, sizeof(entry));
		entry.tid = thread->tid;
		entry.state = thread->diagnostic_state;
		entry.wait_reason = thread->diagnostic_wait_reason;
		entry.last_syscall = thread->last_syscall;
		entry.last_syscall_pc = thread->last_syscall_pc;
		memcpy(entry.last_arguments, thread->last_arguments, sizeof(entry.last_arguments));
		entry.last_result = thread->last_result;
		entry.last_result_valid = thread->last_result_valid;
		entry.exit_lr = thread->exit_lr;
		entry.exit_sp = thread->exit_sp;
		entry.current_pc = thread->current_pc;
		entry.last_pc = thread->last_pc;
		entry.syscall_count = thread->thread_syscall_count +
			atomic_load_explicit(&thread->fast_syscall_count, memory_order_relaxed);
		entry.slice_count = thread->slice_count;
		entry.futex_wait_count = thread->futex_wait_count;
		entry.futex_wake_count = thread->futex_wake_count +
			atomic_load_explicit(&thread->fast_futex_wake_count, memory_order_relaxed);
		entry.futex_other_count = thread->futex_other_count +
			atomic_load_explicit(&thread->fast_futex_other_count, memory_order_relaxed);
		entry.futex_cmp_requeue_count = thread->futex_cmp_requeue_count;
		entry.futex_wake_op_count = thread->futex_wake_op_count;
		entry.futex_wait_bitset_count = thread->futex_wait_bitset_count;
		entry.bql_wait_total_us =
			thread->bql_wait_total_ns / UINT64_C(1000);
		entry.bql_wait_current_us = thread->bql_wait_started_ns &&
			now >= thread->bql_wait_started_ns
			? (now - thread->bql_wait_started_ns) / UINT64_C(1000) : 0;
		entry.bql_wait_max_us =
			thread->bql_wait_max_ns / UINT64_C(1000);
		entry.first_run_ms = thread->first_run_ns >= impl->diagnostic_epoch_ns
			? (thread->first_run_ns - impl->diagnostic_epoch_ns) /
			  UINT64_C(1000000) : 0;
		entry.last_run_ms = thread->last_run_ns >= impl->diagnostic_epoch_ns
			? (thread->last_run_ns - impl->diagnostic_epoch_ns) /
			  UINT64_C(1000000) : 0;
		entry.last_slice_us = thread->last_slice_ns / UINT64_C(1000);
		entry.max_slice_us = thread->max_slice_ns / UINT64_C(1000);
		memcpy(entry.name, thread->name, sizeof(entry.name));
		diagnostics->threads[count++] = entry;
		diagnostics->total_slices += thread->slice_count;
	}
	/* Clone records are linked newest-first. Stable TID order makes repeated
	 * Stage4 snapshots directly comparable without changing runtime state. */
	for (size_t outer = 1; outer < count; outer++) {
		arm32_linux_thread_diagnostics_t entry = diagnostics->threads[outer];
		size_t inner = outer;
		while (inner && diagnostics->threads[inner - 1].tid > entry.tid) {
			diagnostics->threads[inner] = diagnostics->threads[inner - 1];
			inner--;
		}
		diagnostics->threads[inner] = entry;
	}
	host_mutex_unlock(&impl->state_lock);
	return 0;
}

int arm32_linux_scheduler_diagnostics(
	const arm32_linux_t *kernel,
	arm32_linux_scheduler_diagnostics_t *diagnostics)
{
	return arm32_scheduler_snapshot(kernel, diagnostics, 0);
}

int arm32_linux_try_scheduler_diagnostics(
	const arm32_linux_t *kernel,
	arm32_linux_scheduler_diagnostics_t *diagnostics)
{
	return arm32_scheduler_snapshot(kernel, diagnostics, 1);
}

int arm32_linux_switch_translation_diagnostics(
	const arm32_linux_t *linux,
	arm32_linux_switch_translation_diagnostics_t *diagnostics)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !diagnostics) return -1;
	host_mutex_lock(&impl->switch_trace_lock);
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->entry_count = impl->switch_translation_count;
	diagnostics->tracing_enabled = impl->switch_translation_tracing != 0;
	diagnostics->translate_address = impl->switch_translate_address;
	diagnostics->channel_state_base = impl->switch_channel_state_base;
	diagnostics->channel_state_stride = impl->switch_channel_state_stride;
	diagnostics->channel_state_bytes = impl->switch_channel_state_bytes;
	diagnostics->total_calls = impl->switch_translation_total;
	diagnostics->overwritten_calls =
		impl->switch_translation_total > impl->switch_translation_count
		? impl->switch_translation_total - impl->switch_translation_count : 0;
	uint32_t first = impl->switch_translation_count ==
		ARM32_LINUX_SWITCH_TRANSLATION_CAPACITY
		? impl->switch_translation_write_index : 0;
	for (uint32_t index = 0; index < impl->switch_translation_count; index++)
		diagnostics->entries[index] = impl->switch_translations[
			(first + index) % ARM32_LINUX_SWITCH_TRANSLATION_CAPACITY];
	host_mutex_unlock(&impl->switch_trace_lock);
	return 0;
}

int arm32_linux_switch_event_diagnostics(
	const arm32_linux_t *linux,
	arm32_linux_switch_event_diagnostics_t *diagnostics)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !diagnostics) return -1;
	host_mutex_lock(&impl->switch_trace_lock);
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->entry_count = impl->switch_event_count;
	diagnostics->tracing_enabled = impl->switch_translation_tracing != 0;
	diagnostics->enqueue_address = impl->switch_event_enqueue_address;
	diagnostics->dispatch_address = impl->switch_event_dispatch_address;
	diagnostics->schedule_address = impl->switch_event_schedule_address;
	diagnostics->total_events = impl->switch_event_total;
	diagnostics->overwritten_events =
		impl->switch_event_total > impl->switch_event_count
		? impl->switch_event_total - impl->switch_event_count : 0;
	uint32_t first = impl->switch_event_count ==
		ARM32_LINUX_SWITCH_EVENT_CAPACITY
		? impl->switch_event_write_index : 0;
	for (uint32_t index = 0; index < impl->switch_event_count; index++)
		diagnostics->entries[index] = impl->switch_events[
			(first + index) % ARM32_LINUX_SWITCH_EVENT_CAPACITY];
	host_mutex_unlock(&impl->switch_trace_lock);
	return 0;
}

int arm32_linux_ball_device_event_diagnostics(
	const arm32_linux_t *linux,
	arm32_linux_ball_device_event_diagnostics_t *diagnostics)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !diagnostics) return -1;
	host_mutex_lock(&impl->switch_trace_lock);
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->entry_count = impl->ball_device_event_count;
	diagnostics->tracing_enabled = impl->switch_translation_tracing != 0;
	diagnostics->update_address = impl->ball_device_update_address;
	diagnostics->increment_address = impl->ball_device_increment_address;
	diagnostics->decrement_address = impl->ball_device_decrement_address;
	diagnostics->total_events = impl->ball_device_event_total;
	diagnostics->overwritten_events =
		impl->ball_device_event_total > impl->ball_device_event_count
		? impl->ball_device_event_total - impl->ball_device_event_count : 0;
	uint32_t first = impl->ball_device_event_count ==
		ARM32_LINUX_BALL_DEVICE_EVENT_CAPACITY
		? impl->ball_device_event_write_index : 0;
	for (uint32_t index = 0; index < impl->ball_device_event_count; index++)
		diagnostics->entries[index] = impl->ball_device_events[
			(first + index) % ARM32_LINUX_BALL_DEVICE_EVENT_CAPACITY];
	host_mutex_unlock(&impl->switch_trace_lock);
	return 0;
}

int arm32_linux_guest_trace_diagnostics(
	const arm32_linux_t *linux,
	arm32_linux_guest_trace_diagnostics_t *diagnostics)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !diagnostics) return -1;
	host_mutex_lock(&impl->switch_trace_lock);
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->point_count = impl->guest_trace_point_count;
	diagnostics->entry_count = impl->guest_trace_event_count;
	diagnostics->tracing_enabled =
		impl->guest_tracing || impl->switch_translation_tracing;
	memcpy(
		diagnostics->point_addresses, impl->guest_trace_point_addresses,
		sizeof(diagnostics->point_addresses));
	memcpy(
		diagnostics->point_hits, impl->guest_trace_point_hits,
		sizeof(diagnostics->point_hits));
	diagnostics->total_events = impl->guest_trace_total;
	diagnostics->overwritten_events =
		impl->guest_trace_total > impl->guest_trace_event_count
		? impl->guest_trace_total - impl->guest_trace_event_count : 0;
	uint32_t first = impl->guest_trace_event_count ==
		ARM32_LINUX_GUEST_TRACE_EVENT_CAPACITY
		? impl->guest_trace_write_index : 0;
	for (uint32_t index = 0; index < impl->guest_trace_event_count; index++)
		diagnostics->entries[index] = impl->guest_trace_events[
			(first + index) % ARM32_LINUX_GUEST_TRACE_EVENT_CAPACITY];
	host_mutex_unlock(&impl->switch_trace_lock);
	return 0;
}

static void reset_guest_trace_diagnostics(arm32_linux_impl_t *impl)
{
	memset(impl->guest_trace_events, 0, sizeof(impl->guest_trace_events));
	memset(impl->guest_trace_point_hits, 0,
	       sizeof(impl->guest_trace_point_hits));
	impl->guest_trace_write_index = 0;
	impl->guest_trace_event_count = 0;
	impl->guest_trace_total = 0;
}

int arm32_linux_set_guest_tracing(arm32_linux_t *linux, int enabled)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !impl->guest_trace_point_count)
		return -1;
	enabled = enabled != 0;
	bql_lock(impl, __func__, 0, UINT32_MAX, 0);
	topology_begin(impl);
	host_mutex_lock(&impl->switch_trace_lock);
	if (enabled == impl->guest_tracing) {
		host_mutex_unlock(&impl->switch_trace_lock);
		topology_end(impl);
		bql_unlock(impl);
		return 0;
	}
	if (enabled) {
		reset_guest_trace_diagnostics(impl);
		for (arm32_linux_thread_t *thread = impl->threads;
		     thread; thread = thread->next) {
			if (install_guest_trace_hooks(thread) != 0) {
				if (!impl->switch_translation_tracing)
					for (arm32_linux_thread_t *installed = impl->threads;
					     installed; installed = installed->next)
						uninstall_guest_trace_hooks(installed);
				host_mutex_unlock(&impl->switch_trace_lock);
				topology_end(impl);
				bql_unlock(impl);
				return -1;
			}
		}
		impl->guest_tracing = 1;
	} else {
		impl->guest_tracing = 0;
		if (!impl->switch_translation_tracing)
			for (arm32_linux_thread_t *thread = impl->threads;
			     thread; thread = thread->next)
				uninstall_guest_trace_hooks(thread);
	}
	host_mutex_unlock(&impl->switch_trace_lock);
	topology_end(impl);
	bql_unlock(impl);
	return 0;
}

int arm32_linux_set_switch_translation_tracing(
	arm32_linux_t *linux, int enabled)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || (!impl->switch_translate_address &&
	              !impl->guest_trace_point_count))
		return -1;
	enabled = enabled != 0;
	bql_lock(impl, __func__, 0, UINT32_MAX, 0);
	topology_begin(impl);
	host_mutex_lock(&impl->switch_trace_lock);
	if (enabled == impl->switch_translation_tracing) {
		host_mutex_unlock(&impl->switch_trace_lock);
		topology_end(impl);
		bql_unlock(impl);
		return 0;
	}
	if (enabled) {
		memset(impl->switch_translations, 0, sizeof(impl->switch_translations));
		impl->switch_translation_write_index = 0;
		impl->switch_translation_count = 0;
		impl->switch_translation_total = 0;
		memset(impl->switch_events, 0, sizeof(impl->switch_events));
		impl->switch_event_write_index = 0;
		impl->switch_event_count = 0;
		impl->switch_event_total = 0;
		memset(impl->ball_device_events, 0, sizeof(impl->ball_device_events));
		impl->ball_device_event_write_index = 0;
		impl->ball_device_event_count = 0;
		impl->ball_device_event_total = 0;
		memset(
			impl->ball_device_count_addresses, 0,
			sizeof(impl->ball_device_count_addresses));
		memset(
			impl->ball_device_callback_addresses, 0,
			sizeof(impl->ball_device_callback_addresses));
		memset(
			impl->ball_device_counts, 0,
			sizeof(impl->ball_device_counts));
		memset(
			impl->ball_device_count_valid, 0,
			sizeof(impl->ball_device_count_valid));
		reset_guest_trace_diagnostics(impl);
		for (arm32_linux_thread_t *thread = impl->threads;
		     thread; thread = thread->next) {
			if (install_switch_diagnostic_hooks(thread) != 0) {
				for (arm32_linux_thread_t *installed = impl->threads;
				     installed; installed = installed->next)
					uninstall_switch_diagnostic_hooks(installed);
				host_mutex_unlock(&impl->switch_trace_lock);
				topology_end(impl);
				bql_unlock(impl);
				return -1;
			}
		}
		for (arm32_linux_thread_t *thread = impl->threads;
		     thread; thread = thread->next) {
			if (install_guest_trace_hooks(thread) != 0) {
				for (arm32_linux_thread_t *installed = impl->threads;
				     installed; installed = installed->next) {
					uninstall_switch_diagnostic_hooks(installed);
					if (!impl->guest_tracing)
						uninstall_guest_trace_hooks(installed);
				}
				host_mutex_unlock(&impl->switch_trace_lock);
				topology_end(impl);
				bql_unlock(impl);
				return -1;
			}
		}
		impl->switch_translation_tracing = 1;
	} else {
		for (arm32_linux_thread_t *thread = impl->threads;
		     thread; thread = thread->next) {
			uninstall_switch_diagnostic_hooks(thread);
			if (!impl->guest_tracing)
				uninstall_guest_trace_hooks(thread);
		}
		impl->switch_translation_tracing = 0;
	}
	host_mutex_unlock(&impl->switch_trace_lock);
	topology_end(impl);
	bql_unlock(impl);
	return 0;
}

int arm32_linux_last_missing_open(
	const arm32_linux_t *linux, char *path, size_t capacity)
{
	arm32_linux_impl_t *impl = implementation(linux);
	if (!impl || !path || !capacity) return -1;
	host_mutex_lock(&impl->state_lock);
	int result = impl->last_missing_open[0]
		? copy_text(path, capacity, impl->last_missing_open) : -1;
	host_mutex_unlock(&impl->state_lock);
	return result;
}
