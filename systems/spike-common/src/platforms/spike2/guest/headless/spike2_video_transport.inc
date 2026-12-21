#define KIKI_VIDEO_MESSAGE_MAX_BYTES \
	((uint32_t)sizeof(kiki_video_message_header_t) + \
	 (uint32_t)sizeof(kiki_video_packet_payload_t) + \
	 KIKI_VIDEO_MAX_PACKET_BYTES)

/* Each thread owns its response channel. Reopening it for every packet or
 * frame adds two guest syscalls without changing the transport semantics.
 * Keep it until thread teardown; nested calls and processes without pthread
 * key support retain a temporary channel. Never share unread responses. */
struct video_channel {
	int descriptor;
	int busy;
	uint8_t *message;
	uint32_t capacity;
};
static unsigned video_channel_key;
static int video_channel_key_ready;

static void video_channel_destroy(void *value)
{
	struct video_channel *channel = value;
	if (channel->descriptor >= 0)
		(void)close(channel->descriptor);
	free(channel->message);
	free(channel);
}

__attribute__((constructor)) static void video_channel_initialize(void)
{
	if (pthread_key_create && pthread_setspecific && pthread_getspecific &&
	    pthread_key_create(&video_channel_key, video_channel_destroy) == 0)
		video_channel_key_ready = 1;
}

static int video_channel_acquire(struct video_channel **owner)
{
	*owner = (void *)0;
	if (video_channel_key_ready) {
		struct video_channel *channel = pthread_getspecific(video_channel_key);
		if (!channel) {
			channel = malloc(sizeof(*channel));
			if (channel) {
				channel->descriptor = -1;
				channel->busy = 0;
				channel->message = (void *)0;
				channel->capacity = 0;
				if (pthread_setspecific(video_channel_key, channel) != 0) {
					free(channel);
					channel = (void *)0;
				}
			}
		}
		if (channel && !channel->busy) {
			channel->busy = 1;
			if (channel->descriptor < 0)
				channel->descriptor = open("/dev/kiki-video", 2);
			*owner = channel;
			return channel->descriptor;
		}
	}
	return open("/dev/kiki-video", 2);
}

static void video_channel_release(struct video_channel *owner, int descriptor,
	int success)
{
	/* A partial write/read may leave a response pending. Discard that channel
	 * on any failure, so a retry starts from an empty response queue. */
	if ((!owner || !success) && descriptor >= 0)
		(void)close(descriptor);
	if (owner) {
		if (!success)
			owner->descriptor = -1;
		owner->busy = 0;
	}
}

static int transfer_video_message(
	uint16_t operation, const void *payload, uint32_t payload_bytes,
	const void *trailing, uint32_t trailing_bytes,
	void *response, uint32_t response_bytes)
{
	if (payload_bytes > KIKI_VIDEO_MESSAGE_MAX_BYTES ||
	    trailing_bytes > KIKI_VIDEO_MESSAGE_MAX_BYTES - payload_bytes ||
	    sizeof(kiki_video_message_header_t) >
	        KIKI_VIDEO_MESSAGE_MAX_BYTES - payload_bytes - trailing_bytes)
		return -1;
	uint32_t body_bytes = payload_bytes + trailing_bytes;
	uint32_t message_bytes =
		(uint32_t)sizeof(kiki_video_message_header_t) + body_bytes;
	struct video_channel *owner;
	int descriptor = video_channel_acquire(&owner);
	if (descriptor < 0) {
		video_channel_release(owner, descriptor, 0);
		return -1;
	}
	/* Reuse thread-owned storage after synchronous writes. Nested calls
	 * have their own channel and storage, so they cannot overwrite it. */
	if (owner && owner->capacity < message_bytes) {
		uint8_t *replacement = (uint8_t *)malloc(message_bytes);
		if (!replacement) {
			video_channel_release(owner, descriptor, 1);
			return -1;
		}
		free(owner->message);
		owner->message = replacement;
		owner->capacity = message_bytes;
	}
	uint8_t *message = owner ? owner->message : (uint8_t *)malloc(message_bytes);
	if (!message) {
		video_channel_release(owner, descriptor, 1);
		return -1;
	}
	kiki_video_message_header_t header = {
		KIKI_VIDEO_PROTOCOL_MAGIC,
		KIKI_VIDEO_PROTOCOL_VERSION,
		operation,
		body_bytes,
	};
	memcpy(message, &header, sizeof(header));
	if (payload_bytes)
		memcpy(message + sizeof(header), payload, payload_bytes);
	if (trailing_bytes)
		memcpy(
			message + sizeof(header) + payload_bytes,
			trailing, trailing_bytes);
	long written = write(descriptor, message, message_bytes);
	uint32_t received = 0;
	while (written == (long)message_bytes && received < response_bytes) {
		long count = read(descriptor,
			(uint8_t *)response + received, response_bytes - received);
		if (count <= 0)
			break;
		received += (uint32_t)count;
	}
	int success = written == (long)message_bytes && received == response_bytes;
	video_channel_release(owner, descriptor, success);
	if (!owner)
		free(message);
	return success ? 0 : -1;
}

static int send_video_message(
	uint16_t operation, const void *payload, uint32_t payload_bytes,
	const void *trailing, uint32_t trailing_bytes)
{
	return transfer_video_message(operation, payload, payload_bytes,
		trailing, trailing_bytes, (void *)0, 0);
}

/* Synchronous host exchange: the runtime answers acquire, release, reset and
 * close on the same descriptor. The write returns once the host has acted. */
static int exchange_video_message(
	uint16_t operation, const void *payload, uint32_t payload_bytes,
	void *response, uint32_t response_bytes)
{
	uint8_t message[sizeof(kiki_video_message_header_t) + 16u];
	if (payload_bytes > 16u)
		return -1;
	kiki_video_message_header_t header = {
		KIKI_VIDEO_PROTOCOL_MAGIC,
		KIKI_VIDEO_PROTOCOL_VERSION,
		operation,
		payload_bytes,
	};
	memcpy(message, &header, sizeof(header));
	if (payload_bytes)
		memcpy(message + sizeof(header), payload, payload_bytes);
	uint32_t message_bytes =
		(uint32_t)sizeof(header) + payload_bytes;
	struct video_channel *owner;
	int descriptor = video_channel_acquire(&owner);
	if (descriptor < 0) {
		video_channel_release(owner, descriptor, 0);
		return -1;
	}
	long written = write(descriptor, message, message_bytes);
	int result = written == (long)message_bytes ? 0 : -1;
	if (result == 0 && response && response_bytes) {
		uint32_t received = 0;
		while (received < response_bytes) {
			long count = read(
				descriptor, (uint8_t *)response + received,
				response_bytes - received);
			if (count <= 0)
				break;
			received += (uint32_t)count;
		}
		if (received != response_bytes)
			result = -1;
	}
	video_channel_release(owner, descriptor, result == 0);
	return result;
}
