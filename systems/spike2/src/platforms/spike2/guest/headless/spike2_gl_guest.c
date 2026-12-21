#include <stddef.h>
#include <stdint.h>

#include "graphics/guest/gl_proto.h"

#define KIKI_GL_EXPORT __attribute__((visibility("default")))
#define KIKI_GL_BATCH_BYTES (1024u * 1024u)
#define KIKI_GL_MAX_MESSAGE_BYTES (64u * 1024u * 1024u)
#define KIKI_GL_TEXTURE_UNIT_CAPACITY 32u
#define KIKI_VIV_DIRECT_TEXTURE_CAPACITY 64u
#define KIKI_LCD_WIDTH 1920
#define KIKI_LCD_HEIGHT 1080
/* Must match spike2_headless.c's KIKI_FBDEV_PANEL_WIDTH/HEIGHT. */
#define KIKI_GUEST_PANEL_WIDTH 1360
#define KIKI_GUEST_PANEL_HEIGHT 768

extern int open(const char *path, int flags, ...);
extern int close(int descriptor);
extern long read(int descriptor, void *buffer, unsigned long length);
extern long write(int descriptor, const void *buffer, unsigned long length);
extern void *malloc(size_t bytes);
extern void *calloc(size_t count, size_t bytes);
extern void *realloc(void *memory, size_t bytes);
extern void free(void *memory);
extern void *memcpy(void *destination, const void *source, size_t bytes);
extern void *memset(void *destination, int value, size_t bytes);
extern size_t strlen(const char *text);
/* Weak imports keep the shim usable in processes without libpthread. ARMHF
 * glibc's pthread_key_t is unsigned int; no host pthread types cross this ABI. */
extern int pthread_key_create(unsigned *key, void (*destructor)(void *))
	__attribute__((weak));
extern int pthread_setspecific(unsigned key, const void *value)
	__attribute__((weak));

/* Under concurrent execution each GL-touching thread holds its own
 * /dev/kiki-gl descriptor. A single shared batch would let concurrent appends
 * interleave and desync the wire framing, so the host renderer rejects the
 * corrupted submission. Thread-local storage keeps every thread's command
 * stream contiguous; each flush is one atomic write. The alternative locks a
 * shared connection and serializes the complete request and reply. */
/* A static 1 MiB TLS array makes guest pthread creation initialize 1 MiB even
 * for short-lived non-GL workers. Allocate the unchanged batch capacity only
 * on first GL use and release it through the guest's pthread teardown. */
/* The Spike 2 launch contract loads this library through LD_PRELOAD, before
 * guest threads exist. Initial-exec TLS is therefore valid and avoids dynamic
 * __tls_get_addr calls in every command append. Only eight bytes are static;
 * the 1 MiB allocation remains lazy. This is not a late-dlopen library. */
static __thread uint8_t *kiki_gl_batch
	__attribute__((tls_model("initial-exec")));
static __thread uint32_t kiki_gl_batch_used
	__attribute__((tls_model("initial-exec")));
static unsigned kiki_gl_batch_key;
static int kiki_gl_batch_key_ready;

struct kiki_gl_thread_state {
	int descriptor;
	uint32_t reserved[3];
	uint8_t batch[KIKI_GL_BATCH_BYTES];
};

static struct kiki_gl_thread_state *thread_state_from_batch(uint8_t *batch)
{
	if (!batch)
		return (struct kiki_gl_thread_state *)0;
	return (struct kiki_gl_thread_state *)(
		batch - offsetof(struct kiki_gl_thread_state, batch));
}

static void release_thread_batch(void *memory)
{
	struct kiki_gl_thread_state *state = (struct kiki_gl_thread_state *)memory;
	if (state && state->descriptor >= 0) {
		(void)close(state->descriptor);
		state->descriptor = -1;
	}
	kiki_gl_batch = (uint8_t *)0;
	kiki_gl_batch_used = 0;
	free(state);
}

__attribute__((constructor)) static void initialize_batch_key(void)
{
	if (pthread_key_create && pthread_setspecific &&
	    pthread_key_create(&kiki_gl_batch_key, release_thread_batch) == 0)
		kiki_gl_batch_key_ready = 1;
}

static int ensure_thread_batch(void)
{
	if (kiki_gl_batch)
		return 1;
	if (!kiki_gl_batch_key_ready)
		return 0;
	struct kiki_gl_thread_state *state =
		(struct kiki_gl_thread_state *)malloc(sizeof(*state));
	if (!state)
		return 0;
	state->descriptor = -1;
	state->reserved[0] = 0;
	state->reserved[1] = 0;
	state->reserved[2] = 0;
	if (pthread_setspecific(kiki_gl_batch_key, state) != 0) {
		free(state);
		return 0;
	}
	kiki_gl_batch = state->batch;
	return 1;
}
static unsigned kiki_gl_fallback_id = 1;
static unsigned kiki_gl_draw_framebuffer;
static unsigned kiki_gl_read_framebuffer;
static unsigned char kiki_gl_blend_enabled;
static unsigned char kiki_gl_scissor_enabled;
static unsigned kiki_gl_blend_equation_rgb = 0x8006u;
static unsigned kiki_gl_blend_equation_alpha = 0x8006u;
static unsigned kiki_gl_blend_source_rgb = 1u;
static unsigned kiki_gl_blend_destination_rgb;
static unsigned kiki_gl_blend_source_alpha = 1u;
static unsigned kiki_gl_blend_destination_alpha;
static int kiki_gl_viewport[4] = { 0, 0, KIKI_LCD_WIDTH, KIKI_LCD_HEIGHT };
static int kiki_gl_scissor_box[4] = { 0, 0, KIKI_LCD_WIDTH, KIKI_LCD_HEIGHT };
/* Radium gives each fbdev window its own EGL context, and viewport/scissor
 * are per-context state. This shim has one render target, so it keeps one
 * saved rect pair per window (slot 0 = the LCD, slot 1 = the secondary
 * display) and re-sends them when eglMakeCurrent switches windows. */
static unsigned kiki_gl_window;
static int kiki_gl_window_viewport[2][4] = {
	{ 0, 0, KIKI_LCD_WIDTH, KIKI_LCD_HEIGHT },
	{ 0, 0, KIKI_LCD_WIDTH, KIKI_LCD_HEIGHT },
};
static int kiki_gl_window_scissor[2][4] = {
	{ 0, 0, KIKI_LCD_WIDTH, KIKI_LCD_HEIGHT },
	{ 0, 0, KIKI_LCD_WIDTH, KIKI_LCD_HEIGHT },
};
/* The presented size and the panel Radium lays out, normally the constants
 * above. A profile-declared primary panel (KIKI_SPIKE2_PRIMARY_DISPLAY,
 * parsed by spike2_headless.c) replaces both with the panel's own size, so
 * the game draws at that size and the host captures it 1:1 with nothing
 * scaled; the runtime sizes its render target to match. */
static int kiki_lcd_width = KIKI_LCD_WIDTH;
static int kiki_lcd_height = KIKI_LCD_HEIGHT;
static int kiki_panel_width = KIKI_GUEST_PANEL_WIDTH;
static int kiki_panel_height = KIKI_GUEST_PANEL_HEIGHT;
static int kiki_display_geometry_resolved;
extern int kiki_spike2_primary_display(int *width, int *height);

static void resolve_display_geometry(void)
{
	if (kiki_display_geometry_resolved)
		return;
	kiki_display_geometry_resolved = 1;
	int width = 0;
	int height = 0;
	if (!kiki_spike2_primary_display(&width, &height))
		return;
	kiki_lcd_width = width;
	kiki_lcd_height = height;
	kiki_panel_width = width;
	kiki_panel_height = height;
	kiki_gl_viewport[2] = width;
	kiki_gl_viewport[3] = height;
	kiki_gl_scissor_box[2] = width;
	kiki_gl_scissor_box[3] = height;
	for (unsigned slot = 0; slot < 2u; slot++) {
		kiki_gl_window_viewport[slot][2] = width;
		kiki_gl_window_viewport[slot][3] = height;
		kiki_gl_window_scissor[slot][2] = width;
		kiki_gl_window_scissor[slot][3] = height;
	}
}
static int kiki_gl_unpack_alignment = 4;
static int kiki_gl_unpack_row_length;
static int kiki_gl_unpack_skip_rows;
static int kiki_gl_unpack_skip_pixels;
static int kiki_gl_unpack_image_height;
static int kiki_gl_unpack_skip_images;
static unsigned kiki_gl_active_texture_unit;
static unsigned kiki_gl_bound_texture_2d[KIKI_GL_TEXTURE_UNIT_CAPACITY];
static volatile int kiki_gl_direct_lock;

struct kiki_viv_direct_texture {
	unsigned texture;
	uint8_t *pixels;
	size_t bytes;
	int width;
	int height;
	int video_width;
	int video_height;
	uint32_t video_stream_cookie;
	uint32_t readers;
	uint8_t retired;
};

static struct kiki_viv_direct_texture
	kiki_viv_direct_textures[KIKI_VIV_DIRECT_TEXTURE_CAPACITY];

static void direct_lock(void)
{
	while (__sync_lock_test_and_set(&kiki_gl_direct_lock, 1)) { }
}

static void direct_unlock(void)
{
	__sync_lock_release(&kiki_gl_direct_lock);
}

static void release_direct_texture_locked(
	struct kiki_viv_direct_texture *direct)
{
	free(direct->pixels);
	memset(direct, 0, sizeof(*direct));
}

static void direct_reader_release(struct kiki_viv_direct_texture *direct)
{
	direct_lock();
	if (direct->readers)
		direct->readers--;
	if (!direct->readers && direct->retired)
		release_direct_texture_locked(direct);
	direct_unlock();
}

static struct kiki_viv_direct_texture *direct_texture_for_bound_target_locked(
	unsigned target, int create);
static void request_latest_video_frame(
	unsigned target, int width, int height, uint32_t token,
	uint32_t stream_cookie);
extern uint32_t kiki_video_stream_cookie_for_token(uint32_t token);
extern uint32_t kiki_video_token_is_frame_sentinel(uint32_t token);

struct kiki_mapped_buffer {
	unsigned target;
	intptr_t offset;
	intptr_t length;
	void *pixels;
};

static struct kiki_mapped_buffer kiki_gl_mapping;

static int acquire_thread_descriptor(int *transient)
{
	struct kiki_gl_thread_state *state =
		thread_state_from_batch(kiki_gl_batch);
	if (state) {
		*transient = 0;
		if (state->descriptor < 0)
			state->descriptor = open("/dev/kiki-gl", 2);
		return state->descriptor;
	}
	*transient = 1;
	return open("/dev/kiki-gl", 2);
}

static void drop_thread_descriptor(int descriptor, int transient)
{
	if (descriptor < 0)
		return;
	if (transient) {
		(void)close(descriptor);
		return;
	}
	struct kiki_gl_thread_state *state =
		thread_state_from_batch(kiki_gl_batch);
	if (state && state->descriptor == descriptor)
		state->descriptor = -1;
	(void)close(descriptor);
}

static int submit_bytes(const void *bytes, uint32_t byte_count)
{
	if (!bytes || !byte_count || byte_count > KIKI_GL_MAX_MESSAGE_BYTES)
		return -1;
	int transient = 0;
	int descriptor = acquire_thread_descriptor(&transient);
	if (descriptor < 0)
		return -1;
	long written = write(descriptor, bytes, byte_count);
	if (written == (long)byte_count) {
		if (transient)
			(void)close(descriptor);
		return 0;
	}
	drop_thread_descriptor(descriptor, transient);
	return -1;
}

static int flush_batch(void)
{
	if (!kiki_gl_batch_used)
		return 0;
	uint32_t bytes = kiki_gl_batch_used;
	kiki_gl_batch_used = 0;
	return submit_bytes(kiki_gl_batch, bytes);
}

struct gl_async_message {
	uint8_t *bytes;
	uint32_t length;
	int direct;
};

/* Construct variable payloads in their final wire storage. A reservation is
 * local to this synchronous call: no GL call may be nested before commit.
 * Do not publish the batch's new length until the entire payload is ready. */
static __attribute__((noinline)) uint8_t *begin_async_slow(
	uint16_t op, uint32_t payload_bytes, struct gl_async_message *message)
{
	if (payload_bytes > KIKI_GL_MAX_MESSAGE_BYTES -
	                    (uint32_t)sizeof(struct gl_msg_header))
		return (uint8_t *)0;
	uint32_t total = (uint32_t)sizeof(struct gl_msg_header) + payload_bytes;
	/* Without a teardown key (or if allocating a batch fails), submit each
	 * complete command directly. Preserve ordering and framing in that path. */
	message->direct = total > KIKI_GL_BATCH_BYTES || !ensure_thread_batch();
	if (message->direct) {
		if (flush_batch() != 0)
			return (uint8_t *)0;
		message->bytes = (uint8_t *)malloc(total);
		if (!message->bytes)
			return (uint8_t *)0;
	} else {
		if (total > KIKI_GL_BATCH_BYTES - kiki_gl_batch_used &&
		    flush_batch() != 0)
			return (uint8_t *)0;
		message->bytes = kiki_gl_batch + kiki_gl_batch_used;
	}
	message->length = total;
	struct gl_msg_header header = { op, 0, payload_bytes };
	memcpy(message->bytes, &header, sizeof(header));
	return message->bytes + sizeof(header);
}

/* Keep the common already-allocated path visible to each command's caller.
 * Constant payload sizes then eliminate temporary reservation/header copies;
 * the allocation, flush and direct-submit cases remain out of line. The batch
 * may contain unaligned commands, so header writes must retain memcpy semantics. */
static __attribute__((always_inline)) inline uint8_t *begin_async(
	uint16_t op, uint32_t payload_bytes, struct gl_async_message *message)
{
	if (payload_bytes > KIKI_GL_MAX_MESSAGE_BYTES -
	                    (uint32_t)sizeof(struct gl_msg_header))
		return (uint8_t *)0;
	uint32_t total = (uint32_t)sizeof(struct gl_msg_header) + payload_bytes;
	if (!kiki_gl_batch || total > KIKI_GL_BATCH_BYTES - kiki_gl_batch_used)
		return begin_async_slow(op, payload_bytes, message);
	message->bytes = kiki_gl_batch + kiki_gl_batch_used;
	message->length = total;
	message->direct = 0;
	struct gl_msg_header header = { op, 0, payload_bytes };
	memcpy(message->bytes, &header, sizeof(header));
	return message->bytes + sizeof(header);
}

static __attribute__((always_inline)) inline int commit_async(
	const struct gl_async_message *message)
{
	if (message->direct) {
		int result = submit_bytes(message->bytes, message->length);
		free(message->bytes);
		return result;
	}
	kiki_gl_batch_used += message->length;
	return 0;
}

static __attribute__((always_inline)) inline int send_async(
	uint16_t op, const void *payload, uint32_t payload_bytes)
{
	struct gl_async_message message;
	uint8_t *destination = begin_async(op, payload_bytes, &message);
	if (!destination)
		return -1;
	if (payload_bytes)
		memcpy(destination, payload, payload_bytes);
	return commit_async(&message);
}

static int read_exact(int descriptor, void *bytes, uint32_t byte_count)
{
	uint8_t *destination = (uint8_t *)bytes;
	uint32_t offset = 0;
	while (offset < byte_count) {
		long result = read(descriptor, destination + offset, byte_count - offset);
		if (result <= 0 || (uint32_t)result > byte_count - offset)
			return -1;
		offset += (uint32_t)result;
	}
	return 0;
}

static int send_sync(
	uint16_t op, const void *payload, uint32_t payload_bytes,
	uint16_t *reply_op, uint8_t **reply_payload, uint32_t *reply_bytes)
{
	if (!reply_op || !reply_payload || !reply_bytes ||
	    payload_bytes > KIKI_GL_MAX_MESSAGE_BYTES -
	                    (uint32_t)sizeof(struct gl_msg_header) ||
	    flush_batch() != 0)
		return -1;
	*reply_op = 0;
	*reply_payload = (uint8_t *)0;
	*reply_bytes = 0;
	uint32_t total = (uint32_t)sizeof(struct gl_msg_header) + payload_bytes;
	int use_batch = kiki_gl_batch != (uint8_t *)0 &&
		total <= KIKI_GL_BATCH_BYTES;
	uint8_t *message = use_batch ? kiki_gl_batch : (uint8_t *)malloc(total);
	if (!message)
		return -1;
	struct gl_msg_header header = { op, GL_FLAG_SYNC, payload_bytes };
	memcpy(message, &header, sizeof(header));
	if (payload_bytes)
		memcpy(message + sizeof(header), payload, payload_bytes);
	int transient = 0;
	int descriptor = acquire_thread_descriptor(&transient);
	if (descriptor < 0) {
		if (!use_batch)
			free(message);
		return -1;
	}
	long written = write(descriptor, message, total);
	if (!use_batch)
		free(message);
	if (written != (long)total ||
	    read_exact(descriptor, &header, sizeof(header)) != 0 ||
	    header.payload_len > KIKI_GL_MAX_MESSAGE_BYTES) {
		drop_thread_descriptor(descriptor, transient);
		return -1;
	}
	uint8_t *response = header.payload_len
		? (uint8_t *)malloc(header.payload_len) : (uint8_t *)0;
	if (header.payload_len &&
	    (!response || read_exact(
	        descriptor, response, header.payload_len) != 0)) {
		free(response);
		drop_thread_descriptor(descriptor, transient);
		return -1;
	}
	if (transient)
		(void)close(descriptor);
	*reply_op = header.op;
	*reply_payload = response;
	*reply_bytes = header.payload_len;
	return 0;
}

static uint32_t sync_value(uint16_t op, const void *payload, uint32_t bytes)
{
	uint16_t reply_op = 0;
	uint8_t *reply = (uint8_t *)0;
	uint32_t reply_bytes = 0;
	uint32_t value = 0;
	if (send_sync(op, payload, bytes, &reply_op, &reply, &reply_bytes) == 0 &&
	    reply_op == GL_OP_REP_VALUE &&
	    reply_bytes >= sizeof(struct gl_payload_rep_value))
		memcpy(&value, reply, sizeof(value));
	free(reply);
	return value;
}

static int sync_location(uint16_t op, unsigned program, const char *name)
{
	if (!name)
		return -1;
	size_t name_bytes = strlen(name);
	if (name_bytes > UINT32_MAX - sizeof(struct gl_payload_get_location))
		return -1;
	uint32_t bytes = (uint32_t)sizeof(struct gl_payload_get_location) +
	                 (uint32_t)name_bytes;
	uint8_t *payload = (uint8_t *)malloc(bytes);
	if (!payload)
		return -1;
	struct gl_payload_get_location header = {
		program, (uint32_t)name_bytes,
	};
	memcpy(payload, &header, sizeof(header));
	memcpy(payload + sizeof(header), name, name_bytes);
	uint16_t reply_op = 0;
	uint8_t *reply = (uint8_t *)0;
	uint32_t reply_bytes = 0;
	int location = -1;
	if (send_sync(
	        op, payload, bytes, &reply_op, &reply, &reply_bytes) == 0 &&
	    reply_op == GL_OP_REP_LOC &&
	    reply_bytes >= sizeof(struct gl_payload_rep_loc))
		memcpy(&location, reply, sizeof(location));
	free(reply);
	free(payload);
	return location;
}

static void generate_ids(uint16_t op, int count, unsigned *ids)
{
	if (count <= 0 || !ids)
		return;
	struct gl_payload_count request = { (uint32_t)count };
	uint16_t reply_op = 0;
	uint8_t *reply = (uint8_t *)0;
	uint32_t reply_bytes = 0;
	uint32_t received = 0;
	if (send_sync(
	        op, &request, sizeof(request), &reply_op,
	        &reply, &reply_bytes) == 0 &&
	    reply_op == GL_OP_REP_IDS &&
	    reply_bytes >= sizeof(struct gl_payload_rep_ids)) {
		struct gl_payload_rep_ids header;
		memcpy(&header, reply, sizeof(header));
		received = header.count < (uint32_t)count
			? header.count : (uint32_t)count;
		if ((size_t)received * sizeof(unsigned) >
		    reply_bytes - sizeof(header))
			received = 0;
		else
			memcpy(ids, reply + sizeof(header),
			       (size_t)received * sizeof(unsigned));
	}
	free(reply);
	for (uint32_t index = received; index < (uint32_t)count; index++)
		ids[index] = kiki_gl_fallback_id++;
}

static void delete_ids(uint16_t op, int count, const unsigned *ids)
{
	if (count <= 0 || !ids ||
	    (uint32_t)count > (KIKI_GL_MAX_MESSAGE_BYTES -
	                       sizeof(struct gl_payload_count)) / sizeof(unsigned))
		return;
	uint32_t bytes = (uint32_t)sizeof(struct gl_payload_count) +
	                 (uint32_t)count * (uint32_t)sizeof(unsigned);
	struct gl_async_message message;
	uint8_t *payload = begin_async(op, bytes, &message);
	if (!payload)
		return;
	struct gl_payload_count header = { (uint32_t)count };
	memcpy(payload, &header, sizeof(header));
	memcpy(payload + sizeof(header), ids, (size_t)count * sizeof(unsigned));
	(void)commit_async(&message);
}

static size_t pixel_size(unsigned format, unsigned type)
{
	if (type == 0x8363u || type == 0x8033u || type == 0x8034u)
		return 2u;
	if (type == 0x84fau)
		return 4u;
	size_t channels;
	switch (format) {
	case 0x1908u: channels = 4u; break;
	case 0x80e1u: channels = 4u; break; /* BGRA_EXT */
	case 0x1907u: channels = 3u; break;
	case 0x8227u:
	case 0x190au: channels = 2u; break;
	case 0x1902u:
	case 0x1903u:
	case 0x1906u:
	case 0x1909u:
	case 0x84f9u: channels = 1u; break;
	default: return 0;
	}
	size_t component;
	switch (type) {
	case 0x1400u:
	case 0x1401u: component = 1u; break;
	case 0x1402u:
	case 0x1403u:
	case 0x140bu: component = 2u; break;
	case 0x1404u:
	case 0x1405u:
	case 0x1406u: component = 4u; break;
	default: return 0;
	}
	return channels * component;
}

static size_t unpack_image_bytes(
	int width, int height, unsigned format, unsigned type)
{
	if (width <= 0 || height <= 0)
		return 0;
	size_t bytes_per_pixel = pixel_size(format, type);
	if (!bytes_per_pixel)
		return 0;
	size_t row_pixels = kiki_gl_unpack_row_length > 0
		? (size_t)kiki_gl_unpack_row_length : (size_t)width;
	size_t alignment = kiki_gl_unpack_alignment > 0
		? (size_t)kiki_gl_unpack_alignment : 1u;
	if (row_pixels > SIZE_MAX / bytes_per_pixel)
		return 0;
	size_t row_bytes = row_pixels * bytes_per_pixel;
	if (row_bytes > SIZE_MAX - (alignment - 1u))
		return 0;
	size_t stride = (row_bytes + alignment - 1u) / alignment * alignment;
	size_t rows = (size_t)(height - 1) + (size_t)kiki_gl_unpack_skip_rows;
	if (rows > SIZE_MAX / stride)
		return 0;
	size_t final_pixels =
		(size_t)kiki_gl_unpack_skip_pixels + (size_t)width;
	if (final_pixels > SIZE_MAX / bytes_per_pixel ||
	    rows * stride > SIZE_MAX - final_pixels * bytes_per_pixel)
		return 0;
	return rows * stride + final_pixels * bytes_per_pixel;
}

static size_t read_pixels_bytes(
	int width, int height, unsigned format, unsigned type)
{
	if (width <= 0 || height <= 0)
		return 0;
	size_t bytes_per_pixel = pixel_size(format, type);
	if (!bytes_per_pixel || (size_t)width > SIZE_MAX / (size_t)height ||
	    (size_t)width * (size_t)height > SIZE_MAX / bytes_per_pixel)
		return 0;
	return (size_t)width * (size_t)height * bytes_per_pixel;
}

#define SEND_STRUCT(op, value) \
	(void)send_async((op), &(value), (uint32_t)sizeof(value))

KIKI_GL_EXPORT unsigned glCreateShader(unsigned type)
{
	struct gl_payload_create_shader request = { type };
	unsigned id = sync_value(GL_OP_GL_CREATE_SHADER, &request, sizeof(request));
	return id ? id : kiki_gl_fallback_id++;
}

KIKI_GL_EXPORT unsigned glCreateProgram(void)
{
	unsigned id = sync_value(GL_OP_GL_CREATE_PROGRAM, (const void *)0, 0);
	return id ? id : kiki_gl_fallback_id++;
}

KIKI_GL_EXPORT void glGenBuffers(int count, unsigned *ids)
{
	generate_ids(GL_OP_GL_GEN_BUFFERS, count, ids);
}

KIKI_GL_EXPORT void glGenTextures(int count, unsigned *ids)
{
	generate_ids(GL_OP_GL_GEN_TEXTURES, count, ids);
}

KIKI_GL_EXPORT void glGenFramebuffers(int count, unsigned *ids)
{
	generate_ids(GL_OP_GL_GEN_FRAMEBUFFERS, count, ids);
}

KIKI_GL_EXPORT void glGenVertexArrays(int count, unsigned *ids)
{
	generate_ids(GL_OP_GL_GEN_VERTEX_ARRAYS, count, ids);
}

KIKI_GL_EXPORT void glDeleteBuffers(int count, const unsigned *ids)
{
	delete_ids(GL_OP_GL_DELETE_BUFFERS, count, ids);
}

KIKI_GL_EXPORT void glDeleteTextures(int count, const unsigned *ids)
{
	if (count > 0 && ids) {
		direct_lock();
		for (int index = 0; index < count; index++) {
			unsigned texture = ids[index];
			for (size_t slot = 0;
			     slot < KIKI_VIV_DIRECT_TEXTURE_CAPACITY; slot++) {
				struct kiki_viv_direct_texture *direct =
					&kiki_viv_direct_textures[slot];
				if (direct->texture != texture)
					continue;
				direct->texture = 0;
				direct->retired = 1;
				if (!direct->readers)
					release_direct_texture_locked(direct);
				break;
			}
			for (size_t unit = 0;
			     unit < KIKI_GL_TEXTURE_UNIT_CAPACITY; unit++)
				if (kiki_gl_bound_texture_2d[unit] == texture)
					kiki_gl_bound_texture_2d[unit] = 0;
		}
		direct_unlock();
	}
	delete_ids(GL_OP_GL_DELETE_TEXTURES, count, ids);
}

KIKI_GL_EXPORT void glDeleteVertexArrays(int count, const unsigned *ids)
{
	delete_ids(GL_OP_GL_DELETE_VERTEX_ARRAYS, count, ids);
}

KIKI_GL_EXPORT void glDeleteShader(unsigned id)
{
	struct gl_payload_id_op request = { id };
	SEND_STRUCT(GL_OP_GL_DELETE_SHADER, request);
}

KIKI_GL_EXPORT void glDeleteProgram(unsigned id)
{
	struct gl_payload_id_op request = { id };
	SEND_STRUCT(GL_OP_GL_DELETE_PROGRAM, request);
}

KIKI_GL_EXPORT void glAttachShader(unsigned program, unsigned shader)
{
	struct gl_payload_two_id request = { program, shader };
	SEND_STRUCT(GL_OP_GL_ATTACH_SHADER, request);
}

KIKI_GL_EXPORT void glDetachShader(unsigned program, unsigned shader)
{
	struct gl_payload_two_id request = { program, shader };
	SEND_STRUCT(GL_OP_GL_DETACH_SHADER, request);
}

KIKI_GL_EXPORT void glCompileShader(unsigned shader)
{
	struct gl_payload_id_op request = { shader };
	SEND_STRUCT(GL_OP_GL_COMPILE_SHADER, request);
}

KIKI_GL_EXPORT void glLinkProgram(unsigned program)
{
	struct gl_payload_id_op request = { program };
	SEND_STRUCT(GL_OP_GL_LINK_PROGRAM, request);
}

KIKI_GL_EXPORT void glUseProgram(unsigned program)
{
	struct gl_payload_id_op request = { program };
	SEND_STRUCT(GL_OP_GL_USE_PROGRAM, request);
}

KIKI_GL_EXPORT void glShaderSource(
	unsigned shader, int count, const char *const *strings, const int *lengths)
{
	if (count <= 0 || !strings)
		return;
	size_t source_bytes = 0;
	for (int index = 0; index < count; index++) {
		if (!strings[index])
			continue;
		size_t bytes = lengths && lengths[index] >= 0
			? (size_t)lengths[index] : strlen(strings[index]);
		if (bytes > KIKI_GL_MAX_MESSAGE_BYTES - source_bytes)
			return;
		source_bytes += bytes;
	}
	if (source_bytes > UINT32_MAX - sizeof(struct gl_payload_shader_source))
		return;
	uint32_t payload_bytes =
		(uint32_t)sizeof(struct gl_payload_shader_source) +
		(uint32_t)source_bytes;
	struct gl_async_message message;
	uint8_t *payload = begin_async(GL_OP_GL_SHADER_SOURCE, payload_bytes, &message);
	if (!payload)
		return;
	struct gl_payload_shader_source header = {
		shader, (uint32_t)source_bytes,
	};
	memcpy(payload, &header, sizeof(header));
	size_t offset = sizeof(header);
	for (int index = 0; index < count; index++) {
		if (!strings[index])
			continue;
		size_t bytes = lengths && lengths[index] >= 0
			? (size_t)lengths[index] : strlen(strings[index]);
		memcpy(payload + offset, strings[index], bytes);
		offset += bytes;
	}
	(void)commit_async(&message);
}

KIKI_GL_EXPORT void glGetShaderiv(unsigned shader, unsigned name, int *value)
{
	if (!value)
		return;
	struct gl_payload_get_iv request = { shader, name };
	*value = (int)sync_value(GL_OP_GL_GET_SHADER_IV, &request, sizeof(request));
}

KIKI_GL_EXPORT void glGetProgramiv(unsigned program, unsigned name, int *value)
{
	if (!value)
		return;
	struct gl_payload_get_iv request = { program, name };
	*value = (int)sync_value(GL_OP_GL_GET_PROGRAM_IV, &request, sizeof(request));
}

KIKI_GL_EXPORT void glGetShaderInfoLog(
	unsigned shader, int capacity, int *length, char *log)
{
	(void)shader;
	if (length)
		*length = 0;
	if (log && capacity > 0)
		*log = '\0';
}

KIKI_GL_EXPORT void glGetProgramInfoLog(
	unsigned program, int capacity, int *length, char *log)
{
	(void)program;
	if (length)
		*length = 0;
	if (log && capacity > 0)
		*log = '\0';
}

KIKI_GL_EXPORT int glGetAttribLocation(unsigned program, const char *name)
{
	return sync_location(GL_OP_GL_GET_ATTRIB_LOCATION, program, name);
}

KIKI_GL_EXPORT int glGetUniformLocation(unsigned program, const char *name)
{
	return sync_location(GL_OP_GL_GET_UNIFORM_LOCATION, program, name);
}

KIKI_GL_EXPORT void glBindAttribLocation(
	unsigned program, unsigned index, const char *name)
{
	if (!name)
		return;
	size_t name_bytes = strlen(name);
	if (name_bytes > UINT32_MAX - sizeof(struct gl_payload_bind_attrib_loc))
		return;
	uint32_t bytes = (uint32_t)sizeof(struct gl_payload_bind_attrib_loc) +
	                 (uint32_t)name_bytes;
	struct gl_async_message message;
	uint8_t *payload = begin_async(GL_OP_GL_BIND_ATTRIB_LOC, bytes, &message);
	if (!payload)
		return;
	struct gl_payload_bind_attrib_loc header = {
		program, index, (uint32_t)name_bytes,
	};
	memcpy(payload, &header, sizeof(header));
	memcpy(payload + sizeof(header), name, name_bytes);
	(void)commit_async(&message);
}

KIKI_GL_EXPORT void glBindBuffer(unsigned target, unsigned buffer)
{
	struct gl_payload_bind request = { target, buffer };
	SEND_STRUCT(GL_OP_GL_BIND_BUFFER, request);
}

KIKI_GL_EXPORT void glBindTexture(unsigned target, unsigned texture)
{
	/* Vivante's external target is represented as a normal RGBA texture. */
	if (target == 0x8d65u)
		target = 0x0de1u;
	if (target == 0x0de1u) {
		direct_lock();
		if (kiki_gl_active_texture_unit < KIKI_GL_TEXTURE_UNIT_CAPACITY)
			kiki_gl_bound_texture_2d[kiki_gl_active_texture_unit] = texture;
		direct_unlock();
	}
	struct gl_payload_bind request = { target, texture };
	SEND_STRUCT(GL_OP_GL_BIND_TEXTURE, request);
}

KIKI_GL_EXPORT void glBindFramebuffer(unsigned target, unsigned framebuffer)
{
	if (target == 0x8d40u || target == 0x8ca9u)
		kiki_gl_draw_framebuffer = framebuffer;
	if (target == 0x8d40u || target == 0x8ca8u)
		kiki_gl_read_framebuffer = framebuffer;
	struct gl_payload_bind request = { target, framebuffer };
	SEND_STRUCT(GL_OP_GL_BIND_FRAMEBUFFER, request);
}

KIKI_GL_EXPORT void glBindVertexArray(unsigned array)
{
	struct gl_payload_id_op request = { array };
	SEND_STRUCT(GL_OP_GL_BIND_VERTEX_ARRAY, request);
}

KIKI_GL_EXPORT void glActiveTexture(unsigned texture)
{
	if (texture >= 0x84c0u &&
	    texture - 0x84c0u < KIKI_GL_TEXTURE_UNIT_CAPACITY) {
		direct_lock();
		kiki_gl_active_texture_unit = texture - 0x84c0u;
		direct_unlock();
	}
	struct gl_payload_active_texture request = { texture };
	SEND_STRUCT(GL_OP_GL_ACTIVE_TEXTURE, request);
}

KIKI_GL_EXPORT void glBufferData(
	unsigned target, intptr_t size, const void *data, unsigned usage)
{
	if (size < 0 || (uint64_t)size > UINT32_MAX)
		return;
	uint32_t data_bytes = data ? (uint32_t)size : 0;
	if (data_bytes > KIKI_GL_MAX_MESSAGE_BYTES -
	                 sizeof(struct gl_payload_buffer_data))
		return;
	uint32_t bytes = (uint32_t)sizeof(struct gl_payload_buffer_data) +
	                 data_bytes;
	struct gl_async_message message;
	uint8_t *payload = begin_async(GL_OP_GL_BUFFER_DATA, bytes, &message);
	if (!payload)
		return;
	struct gl_payload_buffer_data header = {
		target, (uint32_t)size, usage,
	};
	memcpy(payload, &header, sizeof(header));
	if (data_bytes)
		memcpy(payload + sizeof(header), data, data_bytes);
	(void)commit_async(&message);
}

KIKI_GL_EXPORT void glBufferSubData(
	unsigned target, intptr_t offset, intptr_t size, const void *data)
{
	if (offset < 0 || size < 0 || !data || (uint64_t)size > UINT32_MAX ||
	    (uint64_t)size > KIKI_GL_MAX_MESSAGE_BYTES -
	                     sizeof(struct gl_payload_buffer_sub_data))
		return;
	uint32_t bytes = (uint32_t)sizeof(struct gl_payload_buffer_sub_data) +
	                 (uint32_t)size;
	struct gl_async_message message;
	uint8_t *payload = begin_async(GL_OP_GL_BUFFER_SUB_DATA, bytes, &message);
	if (!payload)
		return;
	struct gl_payload_buffer_sub_data header = {
		target, (int64_t)offset, (uint32_t)size,
	};
	memcpy(payload, &header, sizeof(header));
	memcpy(payload + sizeof(header), data, (size_t)size);
	(void)commit_async(&message);
}

KIKI_GL_EXPORT void *glMapBufferRange(
	unsigned target, intptr_t offset, intptr_t length, unsigned access)
{
	(void)access;
	if (offset < 0 || length <= 0 ||
	    (uint64_t)length > KIKI_GL_MAX_MESSAGE_BYTES)
		return (void *)0;
	free(kiki_gl_mapping.pixels);
	kiki_gl_mapping.pixels = malloc((size_t)length);
	if (!kiki_gl_mapping.pixels) {
		kiki_gl_mapping.target = 0;
		kiki_gl_mapping.length = 0;
		return (void *)0;
	}
	kiki_gl_mapping.target = target;
	kiki_gl_mapping.offset = offset;
	kiki_gl_mapping.length = length;
	return kiki_gl_mapping.pixels;
}

KIKI_GL_EXPORT unsigned char glUnmapBuffer(unsigned target)
{
	if (!kiki_gl_mapping.pixels || target != kiki_gl_mapping.target)
		return 0;
	glBufferSubData(
		target, kiki_gl_mapping.offset, kiki_gl_mapping.length,
		kiki_gl_mapping.pixels);
	free(kiki_gl_mapping.pixels);
	kiki_gl_mapping.pixels = (void *)0;
	kiki_gl_mapping.target = 0;
	kiki_gl_mapping.length = 0;
	return 1;
}

KIKI_GL_EXPORT void glVertexAttribPointer(
	unsigned index, int size, unsigned type, unsigned char normalized,
	int stride, const void *pointer)
{
	struct gl_payload_vap request = {
		index, size, type, normalized, { 0, 0, 0 }, stride,
		(uint64_t)(uintptr_t)pointer,
	};
	SEND_STRUCT(GL_OP_GL_VERTEX_ATTRIB_PTR, request);
}

KIKI_GL_EXPORT void glEnableVertexAttribArray(unsigned index)
{
	struct gl_payload_1u request = { index };
	SEND_STRUCT(GL_OP_GL_ENABLE_VERTEX_ATTRIB, request);
}

KIKI_GL_EXPORT void glDisableVertexAttribArray(unsigned index)
{
	struct gl_payload_1u request = { index };
	SEND_STRUCT(GL_OP_GL_DISABLE_VERTEX_ATTRIB, request);
}

KIKI_GL_EXPORT void glUniform1i(int location, int value)
{
	struct gl_payload_uniform_1i request = { location, value };
	SEND_STRUCT(GL_OP_GL_UNIFORM_1I, request);
}

KIKI_GL_EXPORT void glUniform1f(int location, float v0)
{
	struct gl_payload_uniform_1f request = { location, v0 };
	SEND_STRUCT(GL_OP_GL_UNIFORM_1F, request);
}

KIKI_GL_EXPORT void glUniform2f(int location, float v0, float v1)
{
	struct gl_payload_uniform_2f request = { location, v0, v1 };
	SEND_STRUCT(GL_OP_GL_UNIFORM_2F, request);
}

KIKI_GL_EXPORT void glUniform3f(int location, float v0, float v1, float v2)
{
	struct gl_payload_uniform_3f request = { location, v0, v1, v2 };
	SEND_STRUCT(GL_OP_GL_UNIFORM_3F, request);
}

KIKI_GL_EXPORT void glUniform4f(
	int location, float v0, float v1, float v2, float v3)
{
	struct gl_payload_uniform_4f request = {
		location, v0, v1, v2, v3,
	};
	SEND_STRUCT(GL_OP_GL_UNIFORM_4F, request);
}

static void send_float_array(
	uint16_t op, int location, int count,
	const float *values, uint32_t components)
{
	if (count < 0 || !values || components == 0 ||
	    (uint32_t)count >
	    (KIKI_GL_MAX_MESSAGE_BYTES - sizeof(struct gl_payload_uniform_xfv)) /
	    (components * sizeof(float)))
		return;
	uint32_t value_bytes = (uint32_t)count * components * sizeof(float);
	uint32_t bytes = (uint32_t)sizeof(struct gl_payload_uniform_xfv) +
	                 value_bytes;
	struct gl_async_message message;
	uint8_t *payload = begin_async(op, bytes, &message);
	if (!payload)
		return;
	struct gl_payload_uniform_xfv header = { location, count };
	memcpy(payload, &header, sizeof(header));
	memcpy(payload + sizeof(header), values, value_bytes);
	(void)commit_async(&message);
}

KIKI_GL_EXPORT void glUniform4fv(int location, int count, const float *values)
{
	send_float_array(GL_OP_GL_UNIFORM_4FV, location, count, values, 4u);
}

KIKI_GL_EXPORT void glUniformMatrix4fv(
	int location, int count, unsigned char transpose, const float *values)
{
	if (count < 0 || !values ||
	    (uint32_t)count >
	    (KIKI_GL_MAX_MESSAGE_BYTES -
	     sizeof(struct gl_payload_uniform_matrix4fv)) /
	    (16u * sizeof(float)))
		return;
	uint32_t value_bytes = (uint32_t)count * 16u * sizeof(float);
	uint32_t bytes =
		(uint32_t)sizeof(struct gl_payload_uniform_matrix4fv) + value_bytes;
	struct gl_async_message message;
	uint8_t *payload = begin_async(GL_OP_GL_UNIFORM_MATRIX4FV, bytes, &message);
	if (!payload)
		return;
	struct gl_payload_uniform_matrix4fv header = {
		location, count, transpose, { 0, 0, 0 },
	};
	memcpy(payload, &header, sizeof(header));
	memcpy(payload + sizeof(header), values, value_bytes);
	for (int index = 0; index < count; index++) {
		uint8_t *matrix = payload + sizeof(header) +
		                  (size_t)index * 16u * sizeof(float);
		/* Wire commands need not start at a float-aligned batch offset. */
		float scale_x, scale_y;
		memcpy(&scale_x, matrix, sizeof(scale_x));
		memcpy(&scale_y, matrix + 5u * sizeof(float), sizeof(scale_y));
		int scale_x_bad = !(scale_x > -1e30f && scale_x < 1e30f);
		int scale_y_bad = !(scale_y > -1e30f && scale_y < 1e30f);
		if (scale_x_bad && scale_y_bad) {
			scale_x = 2.0f / 1360.0f;
			scale_y = -2.0f / 768.0f;
			memcpy(matrix, &scale_x, sizeof(scale_x));
			memcpy(matrix + 5u * sizeof(float), &scale_y, sizeof(scale_y));
		}
	}
	(void)commit_async(&message);
}

KIKI_GL_EXPORT void glDrawArrays(unsigned mode, int first, int count)
{
	struct gl_payload_draw_arrays request = { mode, first, count };
	SEND_STRUCT(GL_OP_GL_DRAW_ARRAYS, request);
}

KIKI_GL_EXPORT void glDrawElements(
	unsigned mode, int count, unsigned type, const void *indices)
{
	struct gl_payload_draw_elements request = {
		mode, count, type, (uint64_t)(uintptr_t)indices,
	};
	SEND_STRUCT(GL_OP_GL_DRAW_ELEMENTS, request);
}

KIKI_GL_EXPORT void glDrawRangeElements(
	unsigned mode, unsigned start, unsigned end, int count,
	unsigned type, const void *indices)
{
	struct gl_payload_draw_range_elements request = {
		mode, start, end, count, type, (uint64_t)(uintptr_t)indices,
	};
	SEND_STRUCT(GL_OP_GL_DRAW_RANGE_ELEMENTS, request);
}

KIKI_GL_EXPORT void glDrawBuffers(int count, const unsigned *buffers)
{
	if (count < 0 || !buffers ||
	    (uint32_t)count > (KIKI_GL_MAX_MESSAGE_BYTES -
	                       sizeof(struct gl_payload_draw_buffers)) /
	                      sizeof(unsigned))
		return;
	uint32_t bytes = (uint32_t)sizeof(struct gl_payload_draw_buffers) +
	                 (uint32_t)count * sizeof(unsigned);
	struct gl_async_message message;
	uint8_t *payload = begin_async(GL_OP_GL_DRAW_BUFFERS, bytes, &message);
	if (!payload)
		return;
	struct gl_payload_draw_buffers header = { (uint32_t)count };
	memcpy(payload, &header, sizeof(header));
	memcpy(payload + sizeof(header), buffers,
	       (size_t)count * sizeof(unsigned));
	(void)commit_async(&message);
}

KIKI_GL_EXPORT void glEnable(unsigned capability)
{
	if (capability == 0x0be2u)
		kiki_gl_blend_enabled = 1;
	if (capability == 0x0c11u)
		kiki_gl_scissor_enabled = 1;
	struct gl_payload_enable request = { capability };
	SEND_STRUCT(GL_OP_GL_ENABLE, request);
}

KIKI_GL_EXPORT void glDisable(unsigned capability)
{
	if (capability == 0x0be2u)
		kiki_gl_blend_enabled = 0;
	if (capability == 0x0c11u)
		kiki_gl_scissor_enabled = 0;
	struct gl_payload_enable request = { capability };
	SEND_STRUCT(GL_OP_GL_DISABLE, request);
}

KIKI_GL_EXPORT void glBlendFunc(unsigned source, unsigned destination)
{
	kiki_gl_blend_source_rgb = source;
	kiki_gl_blend_source_alpha = source;
	kiki_gl_blend_destination_rgb = destination;
	kiki_gl_blend_destination_alpha = destination;
	struct gl_payload_blend_func request = { source, destination };
	SEND_STRUCT(GL_OP_GL_BLEND_FUNC, request);
}

KIKI_GL_EXPORT void glBlendFuncSeparate(
	unsigned source_rgb, unsigned destination_rgb,
	unsigned source_alpha, unsigned destination_alpha)
{
	kiki_gl_blend_source_rgb = source_rgb;
	kiki_gl_blend_destination_rgb = destination_rgb;
	kiki_gl_blend_source_alpha = source_alpha;
	kiki_gl_blend_destination_alpha = destination_alpha;
	struct gl_payload_blend_func_separate request = {
		source_rgb, destination_rgb, source_alpha, destination_alpha,
	};
	SEND_STRUCT(GL_OP_GL_BLEND_FUNC_SEPARATE, request);
}

KIKI_GL_EXPORT void glBlendEquation(unsigned mode)
{
	kiki_gl_blend_equation_rgb = mode;
	kiki_gl_blend_equation_alpha = mode;
	struct gl_payload_1u request = { mode };
	SEND_STRUCT(GL_OP_GL_BLEND_EQUATION, request);
}

KIKI_GL_EXPORT void glBlendEquationSeparate(unsigned rgb, unsigned alpha)
{
	kiki_gl_blend_equation_rgb = rgb;
	kiki_gl_blend_equation_alpha = alpha;
	struct gl_payload_blend_eq_separate request = { rgb, alpha };
	SEND_STRUCT(GL_OP_GL_BLEND_EQUATION_SEPARATE, request);
}

/* The default framebuffer is presented at a different size from the panel
 * Radium lays out. Scale both edges of every default-framebuffer rectangle so
 * adjacent clip regions stay adjacent after rounding. Offscreen framebuffer
 * coordinates already describe their texture storage and must pass through. */
static int scale_panel_edge(int64_t value, int panel_extent, int lcd_extent)
{
	int64_t scaled = value * lcd_extent;
	int64_t rounding = panel_extent / 2;
	return (int)((scaled >= 0 ? scaled + rounding : scaled - rounding) /
		panel_extent);
}

static void scale_presented_rect(int *x, int *y, int *width, int *height)
{
	resolve_display_geometry();
	if (kiki_gl_draw_framebuffer)
		return;
	/* A secondary window draws at its own native size: its swap is captured
	 * from that corner of the render target, so nothing is scaled. */
	if (kiki_gl_window != 0)
		return;
	/* Preserve the old pre-geometry guard: Radium can issue a degenerate
	 * full-surface rectangle before its one display-geometry query. */
	if (*x == 0 && *y == 0 && *width == 0 && *height == 0) {
		*width = kiki_lcd_width;
		*height = kiki_lcd_height;
		return;
	}
	int right = scale_panel_edge(
		(int64_t)*x + *width,
		kiki_panel_width, kiki_lcd_width);
	int top = scale_panel_edge(
		(int64_t)*y + *height,
		kiki_panel_height, kiki_lcd_height);
	*x = scale_panel_edge(*x, kiki_panel_width, kiki_lcd_width);
	*y = scale_panel_edge(*y, kiki_panel_height, kiki_lcd_height);
	*width = right - *x;
	*height = top - *y;
}

KIKI_GL_EXPORT void kiki_gl_guest_bind_window(unsigned window)
{
	resolve_display_geometry();
	if (window == kiki_gl_window)
		return;
	unsigned old_slot = kiki_gl_window ? 1u : 0u;
	unsigned new_slot = window ? 1u : 0u;
	memcpy(kiki_gl_window_viewport[old_slot], kiki_gl_viewport,
	       sizeof(kiki_gl_viewport));
	memcpy(kiki_gl_window_scissor[old_slot], kiki_gl_scissor_box,
	       sizeof(kiki_gl_scissor_box));
	kiki_gl_window = window;
	if (new_slot == old_slot)
		return;
	memcpy(kiki_gl_viewport, kiki_gl_window_viewport[new_slot],
	       sizeof(kiki_gl_viewport));
	memcpy(kiki_gl_scissor_box, kiki_gl_window_scissor[new_slot],
	       sizeof(kiki_gl_scissor_box));
	struct gl_payload_viewport viewport = {
		kiki_gl_viewport[0], kiki_gl_viewport[1],
		kiki_gl_viewport[2], kiki_gl_viewport[3],
	};
	SEND_STRUCT(GL_OP_GL_VIEWPORT, viewport);
	struct gl_payload_rect scissor = {
		kiki_gl_scissor_box[0], kiki_gl_scissor_box[1],
		kiki_gl_scissor_box[2], kiki_gl_scissor_box[3],
	};
	SEND_STRUCT(GL_OP_GL_SCISSOR, scissor);
}

KIKI_GL_EXPORT void glViewport(int x, int y, int width, int height)
{
	scale_presented_rect(&x, &y, &width, &height);
	kiki_gl_viewport[0] = x;
	kiki_gl_viewport[1] = y;
	kiki_gl_viewport[2] = width;
	kiki_gl_viewport[3] = height;
	struct gl_payload_viewport request = { x, y, width, height };
	SEND_STRUCT(GL_OP_GL_VIEWPORT, request);
}

KIKI_GL_EXPORT void glScissor(int x, int y, int width, int height)
{
	scale_presented_rect(&x, &y, &width, &height);
	kiki_gl_scissor_box[0] = x;
	kiki_gl_scissor_box[1] = y;
	kiki_gl_scissor_box[2] = width;
	kiki_gl_scissor_box[3] = height;
	struct gl_payload_rect request = { x, y, width, height };
	SEND_STRUCT(GL_OP_GL_SCISSOR, request);
}

KIKI_GL_EXPORT void glLineWidth(float width)
{
	struct gl_payload_1f request = { width };
	SEND_STRUCT(GL_OP_GL_LINE_WIDTH, request);
}

KIKI_GL_EXPORT void glClearColor(float red, float green, float blue, float alpha)
{
	struct gl_payload_clear_color request = { red, green, blue, alpha };
	SEND_STRUCT(GL_OP_GL_CLEAR_COLOR, request);
}

KIKI_GL_EXPORT void glClear(unsigned mask)
{
	struct gl_payload_clear request = { mask };
	SEND_STRUCT(GL_OP_GL_CLEAR, request);
}

KIKI_GL_EXPORT void glFramebufferTexture2D(
	unsigned target, unsigned attachment, unsigned texture_target,
	unsigned texture, int level)
{
	if (texture_target == 0x8d65u)
		texture_target = 0x0de1u;
	struct gl_payload_framebuffer_tex_2d request = {
		target, attachment, texture_target, texture, level,
	};
	SEND_STRUCT(GL_OP_GL_FRAMEBUFFER_TEX_2D, request);
}

KIKI_GL_EXPORT unsigned glCheckFramebufferStatus(unsigned target)
{
	struct gl_payload_enable request = { target };
	unsigned status = sync_value(
		GL_OP_GL_CHECK_FRAMEBUFFER, &request, sizeof(request));
	return status ? status : UINT32_C(0x8cd5);
}

KIKI_GL_EXPORT void glTexParameteri(
	unsigned target, unsigned name, int value)
{
	if (target == 0x8d65u)
		target = 0x0de1u;
	struct gl_payload_tex_parameter_i request = { target, name, value };
	SEND_STRUCT(GL_OP_GL_TEX_PARAMETER_I, request);
}

KIKI_GL_EXPORT void glPixelStorei(unsigned name, int value)
{
	switch (name) {
	case 0x0cf5u: kiki_gl_unpack_alignment = value; break;
	case 0x0cf2u: kiki_gl_unpack_row_length = value; break;
	case 0x0cf3u: kiki_gl_unpack_skip_rows = value; break;
	case 0x0cf4u: kiki_gl_unpack_skip_pixels = value; break;
	case 0x806eu: kiki_gl_unpack_image_height = value; break;
	case 0x806du: kiki_gl_unpack_skip_images = value; break;
	default: break;
	}
	struct gl_payload_pixel_store_i request = { name, value };
	SEND_STRUCT(GL_OP_GL_PIXEL_STORE_I, request);
}

KIKI_GL_EXPORT void glTexImage2D(
	unsigned target, int level, int internal_format,
	int width, int height, int border, unsigned format, unsigned type,
	const void *pixels)
{
	if (target == 0x8d65u)
		target = 0x0de1u;
	size_t pixel_bytes = pixels
		? unpack_image_bytes(width, height, format, type) : 0;
	if (pixel_bytes > UINT32_MAX ||
	    pixel_bytes > KIKI_GL_MAX_MESSAGE_BYTES -
	                  sizeof(struct gl_payload_tex_image_2d))
		return;
	uint32_t bytes = (uint32_t)sizeof(struct gl_payload_tex_image_2d) +
	                 (uint32_t)pixel_bytes;
	struct gl_async_message message;
	uint8_t *payload = begin_async(GL_OP_GL_TEX_IMAGE_2D, bytes, &message);
	if (!payload)
		return;
	struct gl_payload_tex_image_2d header = {
		target, level, internal_format, width, height, border,
		format, type, (uint32_t)pixel_bytes,
	};
	memcpy(payload, &header, sizeof(header));
	if (pixel_bytes)
		memcpy(payload + sizeof(header), pixels, pixel_bytes);
	(void)commit_async(&message);
}

KIKI_GL_EXPORT void glTexSubImage2D(
	unsigned target, int level, int x_offset, int y_offset,
	int width, int height, unsigned format, unsigned type,
	const void *pixels)
{
	if (!pixels)
		return;
	if (target == 0x8d65u)
		target = 0x0de1u;
	size_t pixel_bytes = unpack_image_bytes(width, height, format, type);
	if (!pixel_bytes || pixel_bytes > UINT32_MAX ||
	    pixel_bytes > KIKI_GL_MAX_MESSAGE_BYTES -
	                  sizeof(struct gl_payload_tex_sub_image_2d))
		return;
	uint32_t bytes =
		(uint32_t)sizeof(struct gl_payload_tex_sub_image_2d) +
		(uint32_t)pixel_bytes;
	struct gl_async_message message;
	uint8_t *payload = begin_async(GL_OP_GL_TEX_SUB_IMAGE_2D, bytes, &message);
	if (!payload)
		return;
	struct gl_payload_tex_sub_image_2d header = {
		target, level, x_offset, y_offset, width, height,
		format, type, (uint32_t)pixel_bytes,
	};
	memcpy(payload, &header, sizeof(header));
	memcpy(payload + sizeof(header), pixels, pixel_bytes);
	(void)commit_async(&message);
}

KIKI_GL_EXPORT void glCompressedTexImage2D(
	unsigned target, int level, unsigned internal_format,
	int width, int height, int border, int image_size, const void *pixels)
{
	uint32_t pixel_bytes = pixels && image_size > 0
		? (uint32_t)image_size : 0;
	if (image_size < 0 || pixel_bytes > KIKI_GL_MAX_MESSAGE_BYTES -
	                                  sizeof(struct gl_payload_compressed_tex_image_2d))
		return;
	uint32_t bytes =
		(uint32_t)sizeof(struct gl_payload_compressed_tex_image_2d) + pixel_bytes;
	struct gl_async_message message;
	uint8_t *payload = begin_async(GL_OP_GL_COMPRESSED_TEX_IMAGE_2D, bytes, &message);
	if (!payload)
		return;
	struct gl_payload_compressed_tex_image_2d header = {
		target, level, internal_format, width, height, border, pixel_bytes,
	};
	memcpy(payload, &header, sizeof(header));
	if (pixel_bytes)
		memcpy(payload + sizeof(header), pixels, pixel_bytes);
	(void)commit_async(&message);
}

KIKI_GL_EXPORT void glCompressedTexSubImage2D(
	unsigned target, int level, int x_offset, int y_offset,
	int width, int height, unsigned format, int image_size,
	const void *pixels)
{
	if (!pixels || image_size <= 0 ||
	    (uint32_t)image_size > KIKI_GL_MAX_MESSAGE_BYTES -
	                           sizeof(struct gl_payload_compressed_tex_sub_image_2d))
		return;
	uint32_t bytes =
		(uint32_t)sizeof(struct gl_payload_compressed_tex_sub_image_2d) +
		(uint32_t)image_size;
	struct gl_async_message message;
	uint8_t *payload = begin_async(GL_OP_GL_COMPRESSED_TEX_SUB_IMAGE_2D, bytes, &message);
	if (!payload)
		return;
	struct gl_payload_compressed_tex_sub_image_2d header = {
		target, level, x_offset, y_offset, width, height,
		format, (uint32_t)image_size,
	};
	memcpy(payload, &header, sizeof(header));
	memcpy(payload + sizeof(header), pixels, (size_t)image_size);
	(void)commit_async(&message);
}

KIKI_GL_EXPORT unsigned glGetError(void)
{
	/* Guest compatibility treats synthetic state as error-free. Clear the
	 * native error asynchronously so this frequent query never serializes the
	 * ARM worker with the render thread. */
	(void)send_async(GL_OP_GL_GET_ERROR, (const void *)0, 0);
	return 0;
}

KIKI_GL_EXPORT void glReadPixels(
	int x, int y, int width, int height,
	unsigned format, unsigned type, void *pixels)
{
	if (!pixels)
		return;
	size_t capacity = read_pixels_bytes(width, height, format, type);
	if (!capacity || capacity > KIKI_GL_MAX_MESSAGE_BYTES) {
		return;
	}
	struct gl_payload_read_pixels request = {
		x, y, width, height, format, type,
	};
	uint16_t reply_op = 0;
	uint8_t *reply = (uint8_t *)0;
	uint32_t reply_bytes = 0;
	if (send_sync(
	        GL_OP_GL_READ_PIXELS, &request, sizeof(request),
	        &reply_op, &reply, &reply_bytes) == 0 &&
	    reply_op == GL_OP_REP_PIXELS &&
	    reply_bytes >= sizeof(struct gl_payload_rep_pixels)) {
		size_t copied = reply_bytes - sizeof(struct gl_payload_rep_pixels);
		if (copied > capacity)
			copied = capacity;
		memcpy(pixels, reply + sizeof(struct gl_payload_rep_pixels), copied);
		if (copied < capacity)
			memset((uint8_t *)pixels + copied, 0, capacity - copied);
	} else {
		memset(pixels, 0, capacity);
	}
	free(reply);
}

KIKI_GL_EXPORT const unsigned char *glGetString(unsigned name)
{
	static const unsigned char vendor[] = "Kiki";
	static const unsigned char renderer[] = "Kiki GLES Transport";
	static const unsigned char version[] = "OpenGL ES 3.0 Kiki";
	static const unsigned char shading[] = "OpenGL ES GLSL ES 3.00";
	static const unsigned char empty[] = "";
	switch (name) {
	case UINT32_C(0x1f00): return vendor;
	case UINT32_C(0x1f01): return renderer;
	case UINT32_C(0x1f02): return version;
	case UINT32_C(0x8b8c): return shading;
	default: return empty;
	}
}

KIKI_GL_EXPORT void glGetIntegerv(unsigned name, int *value)
{
	if (!value)
		return;
	switch (name) {
	case UINT32_C(0x0d33): *value = 4096; break;
	case UINT32_C(0x0d3a): value[0] = 4096; value[1] = 4096; break;
	case UINT32_C(0x821b): *value = 3; break;
	case UINT32_C(0x821c): *value = 0; break;
	case UINT32_C(0x8824):
	case UINT32_C(0x8cdf): *value = 4; break;
	case UINT32_C(0x8869):
	case UINT32_C(0x8872):
	case UINT32_C(0x8b4c):
	case UINT32_C(0x8b4d): *value = 16; break;
	case UINT32_C(0x8ca6):
	case UINT32_C(0x8ca7): *value = (int)kiki_gl_draw_framebuffer; break;
	case UINT32_C(0x8caa): *value = (int)kiki_gl_read_framebuffer; break;
	case UINT32_C(0x8009): *value = (int)kiki_gl_blend_equation_rgb; break;
	case UINT32_C(0x883d): *value = (int)kiki_gl_blend_equation_alpha; break;
	case UINT32_C(0x80c9): *value = (int)kiki_gl_blend_source_rgb; break;
	case UINT32_C(0x80c8): *value = (int)kiki_gl_blend_destination_rgb; break;
	case UINT32_C(0x80cb): *value = (int)kiki_gl_blend_source_alpha; break;
	case UINT32_C(0x80ca): *value = (int)kiki_gl_blend_destination_alpha; break;
	case UINT32_C(0x0ba2): memcpy(value, kiki_gl_viewport,
	                            sizeof(kiki_gl_viewport)); break;
	case UINT32_C(0x0c10): memcpy(value, kiki_gl_scissor_box,
	                            sizeof(kiki_gl_scissor_box)); break;
	default: *value = 0; break;
	}
}

KIKI_GL_EXPORT void glGetBooleanv(unsigned name, unsigned char *value)
{
	if (!value)
		return;
	if (name == 0x0be2u)
		*value = kiki_gl_blend_enabled;
	else if (name == 0x0c11u)
		*value = kiki_gl_scissor_enabled;
	else
		*value = 0;
}

KIKI_GL_EXPORT unsigned char glIsEnabled(unsigned capability)
{
	if (capability == 0x0be2u)
		return kiki_gl_blend_enabled;
	if (capability == 0x0c11u)
		return kiki_gl_scissor_enabled;
	return 0;
}

KIKI_GL_EXPORT void *glFenceSync(unsigned condition, unsigned flags)
{
	(void)condition;
	(void)flags;
	return (void *)(uintptr_t)UINT32_C(0x6b53594e);
}

KIKI_GL_EXPORT unsigned glClientWaitSync(
	void *sync, unsigned flags, uint64_t timeout)
{
	(void)sync;
	(void)flags;
	(void)timeout;
	(void)flush_batch();
	return UINT32_C(0x911a);
}

KIKI_GL_EXPORT void glDeleteSync(void *sync)
{
	(void)sync;
}

KIKI_GL_EXPORT void kiki_gl_guest_present(void)
{
	struct kiki_direct_refresh {
		unsigned texture;
		int width;
		int height;
		uint32_t stream_cookie;
	} refreshes[KIKI_VIV_DIRECT_TEXTURE_CAPACITY];
	size_t refresh_count = 0;
	direct_lock();
	unsigned restore = kiki_gl_active_texture_unit < KIKI_GL_TEXTURE_UNIT_CAPACITY
		? kiki_gl_bound_texture_2d[kiki_gl_active_texture_unit] : 0;
	for (size_t index = 0;
	     index < KIKI_VIV_DIRECT_TEXTURE_CAPACITY; index++) {
		struct kiki_viv_direct_texture *direct =
			&kiki_viv_direct_textures[index];
		if (!direct->texture)
			continue;
		if (!direct->video_stream_cookie || direct->video_width <= 0 ||
		    direct->video_height <= 0)
			continue;
		refreshes[refresh_count++] = (struct kiki_direct_refresh){
			direct->texture, direct->video_width, direct->video_height,
			direct->video_stream_cookie,
		};
	}
	direct_unlock();
	for (size_t index = 0; index < refresh_count; index++) {
		struct kiki_direct_refresh *refresh = &refreshes[index];
		struct gl_payload_bind bind = { 0x0de1u, refresh->texture };
		SEND_STRUCT(GL_OP_GL_BIND_TEXTURE, bind);
		request_latest_video_frame(
			0x0de1u, refresh->width, refresh->height,
			0, refresh->stream_cookie);
	}
	if (refresh_count) {
		struct gl_payload_bind bind = { 0x0de1u, restore };
		SEND_STRUCT(GL_OP_GL_BIND_TEXTURE, bind);
	}
	resolve_display_geometry();
	struct gl_payload_present request = {
		0,
		kiki_lcd_width, kiki_lcd_height,
		GL_PRESENT_FLAG_NO_YFLIP,
	};
	SEND_STRUCT(GL_OP_GL_PRESENT, request);
	(void)flush_batch();
}

/* The secondary window's swap. Radium's DisplayRenderer renders the secondary
 * scene (attract video, gameplay info) into an offscreen render-to-texture, not
 * into the window's default framebuffer, and that FBO id changes every frame as
 * video frames allocate new textures. GL_PRESENT_FLAG_LATEST_SCENE makes the
 * host resolve the read FBO from the last scene binding at capture time, which
 * is that secondary render target, and capture its (0,0,width,height) corner. */
KIKI_GL_EXPORT void kiki_gl_guest_present_secondary(int width, int height)
{
	struct gl_payload_present request = {
		0,
		width, height,
		GL_PRESENT_FLAG_NO_YFLIP | GL_PRESENT_FLAG_PROJECTOR |
			GL_PRESENT_FLAG_LATEST_SCENE,
	};
	SEND_STRUCT(GL_OP_GL_PRESENT, request);
	(void)flush_batch();
}

static uint8_t *resize_zero_buffer(
	uint8_t **buffer, size_t *current_bytes, size_t required_bytes)
{
	if (!required_bytes)
		return (uint8_t *)0;
	if (*current_bytes != required_bytes) {
		uint8_t *resized = (uint8_t *)realloc(*buffer, required_bytes);
		if (!resized)
			return (uint8_t *)0;
		*buffer = resized;
		*current_bytes = required_bytes;
		memset(resized, 0, required_bytes);
	}
	return *buffer;
}

static unsigned canonical_texture_target(unsigned target)
{
	return target == 0x8d65u ? 0x0de1u : target;
}

static struct kiki_viv_direct_texture *direct_texture_for_bound_target_locked(
	unsigned target, int create)
{
	target = canonical_texture_target(target);
	if (target != 0x0de1u ||
	    kiki_gl_active_texture_unit >= KIKI_GL_TEXTURE_UNIT_CAPACITY)
		return (struct kiki_viv_direct_texture *)0;
	unsigned texture =
		kiki_gl_bound_texture_2d[kiki_gl_active_texture_unit];
	if (!texture)
		return (struct kiki_viv_direct_texture *)0;
	struct kiki_viv_direct_texture *available =
		(struct kiki_viv_direct_texture *)0;
	for (size_t index = 0;
	     index < KIKI_VIV_DIRECT_TEXTURE_CAPACITY; index++) {
		struct kiki_viv_direct_texture *direct =
			&kiki_viv_direct_textures[index];
		if (direct->texture == texture)
			return direct;
		if (!direct->texture && !direct->retired && !available)
			available = direct;
	}
	if (create && available)
		available->texture = texture;
	return create ? available : (struct kiki_viv_direct_texture *)0;
}

static void request_latest_video_frame(
	unsigned target, int width, int height, uint32_t token,
	uint32_t stream_cookie)
{
	struct gl_payload_tex_image_2d_video_stream request = {
		target,
		0x8058,
		width,
		height,
		0x1908,
		0x1401,
		token,
		stream_cookie,
	};
	SEND_STRUCT(GL_OP_GL_TEX_IMAGE_2D_VIDEO_STREAM, request);
}

unsigned kiki_gl_guest_tex_direct(
	unsigned target, int width, int height, unsigned format, void **pixels)
{
	(void)format;
	if (width <= 0 || height <= 0 ||
	    (size_t)width > SIZE_MAX / (size_t)height ||
	    (size_t)width * (size_t)height > SIZE_MAX / 4u)
		return UINT32_C(0x0505);
	size_t bytes = (size_t)width * (size_t)height * 4u;
	direct_lock();
	struct kiki_viv_direct_texture *direct =
		direct_texture_for_bound_target_locked(target, 1);
	if (!direct) {
		direct_unlock();
		return UINT32_C(0x0505);
	}
	uint8_t *buffer = resize_zero_buffer(
		&direct->pixels, &direct->bytes, bytes);
	if (!buffer) {
		if (!direct->pixels)
			memset(direct, 0, sizeof(*direct));
		direct_unlock();
		return UINT32_C(0x0505);
	}
	memset(buffer, 0, bytes);
	direct->width = width;
	direct->height = height;
	/* A new direct allocation has no decoder-stream affinity until its first
	 * map. Do not let a reused texture name refresh from the previous clip. */
	direct->video_width = 0;
	direct->video_height = 0;
	direct->video_stream_cookie = 0;
	if (pixels)
		*pixels = buffer;
	direct->readers++;
	direct_unlock();
	glTexImage2D(
		target, 0, 0x1908, width, height, 0,
		0x1908, 0x1401, buffer);
	direct_reader_release(direct);
	return 0;
}

unsigned kiki_gl_guest_tex_direct_map(
	unsigned target, int width, int height, unsigned format,
	void **logical, const unsigned *physical)
{
	(void)format;
	(void)physical;
	if (target == 0x8d65u)
		target = 0x0de1u;
	if (width <= 0 || height <= 0 ||
	    (size_t)width > SIZE_MAX / (size_t)height ||
	    (size_t)width * (size_t)height > SIZE_MAX / 4u)
		return UINT32_C(0x0505);
	/* The identity substitute hands the compressed GstBuffer data pointer back
	 * as *logical. It is a correlation token only and must never be read as an
	 * RGBA allocation. Resolve it immediately to the stable decoder-stream
	 * cookie: packet pointers and the host's bounded token routes are both
	 * shorter-lived than the direct texture. Present-time refreshes ask for that
	 * stream's newest frame without crossing same-sized clips. The game maps
	 * persistent decoder textures once and reuses them across later clips, so
	 * their affinity remains live until glDeleteTextures retires the texture.
	 * Video map dimensions are kept separate from any CPU allocation dimensions
	 * so an invalidate can never over-read the allocation. Map-only entries remain
	 * refreshable until the owning texture is deleted. */
	uint32_t token = logical ? (uint32_t)(uintptr_t)*logical : 0;
	/* A decoded-frame proxy from the vpudec substitute carries the host's
	 * frame sentinel. The texture then shows exactly that frame and is not
	 * refreshed to the stream's newest frame at present time: the game's own
	 * pipeline already chose the frame and when to show it. */
	if (token && kiki_video_token_is_frame_sentinel(token)) {
		direct_lock();
		struct kiki_viv_direct_texture *direct =
			direct_texture_for_bound_target_locked(target, 1);
		if (direct) {
			direct->video_width = width;
			direct->video_height = height;
			direct->video_stream_cookie = 0;
		}
		direct_unlock();
		request_latest_video_frame(target, width, height, token, 0);
		return 0;
	}
	uint32_t stream_cookie = kiki_video_stream_cookie_for_token(token);
	direct_lock();
	struct kiki_viv_direct_texture *direct =
		direct_texture_for_bound_target_locked(target, stream_cookie != 0);
	if (direct && stream_cookie) {
		direct->video_width = width;
		direct->video_height = height;
		direct->video_stream_cookie = stream_cookie;
	}
	direct_unlock();
	request_latest_video_frame(
		target, width, height, token, stream_cookie);
	return 0;
}

unsigned kiki_gl_guest_tex_direct_invalidate(unsigned target)
{
	direct_lock();
	struct kiki_viv_direct_texture *direct =
		direct_texture_for_bound_target_locked(target, 0);
	if (!direct || !direct->pixels) {
		direct_unlock();
		return 0;
	}
	uint8_t *upload = direct->pixels;
	int width = direct->width;
	int height = direct->height;
	int video_width = direct->video_width;
	int video_height = direct->video_height;
	uint32_t stream_cookie = direct->video_stream_cookie;
	direct->readers++;
	direct_unlock();
	glTexSubImage2D(
		target, 0, 0, 0, width, height,
		0x1908, 0x1401, upload);
	direct_reader_release(direct);
	if (stream_cookie && video_width > 0 && video_height > 0)
		request_latest_video_frame(
			canonical_texture_target(target),
			video_width, video_height, 0, stream_cookie);
	return 0;
}

#undef SEND_STRUCT
#undef KIKI_GL_EXPORT
