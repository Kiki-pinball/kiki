/* A normal push-mode decoder boundary. The upstream queue's streaming thread
 * submits an access unit, receives all output made ready by it, and pushes
 * those proxies to the game's sink. That sink owns preroll and clock waits.
 * No second source, output task or synthetic seek/segment is needed. */
typedef void *(*video_pad_new_t)(const char *, int);
typedef void (*video_pad_set_function_t)(void *, void *);
typedef int (*video_pad_transfer_t)(void *, void *);
static video_pad_transfer_t video_pad_push;
static video_pad_transfer_t video_pad_event_default;
static void *(*video_caps_new_any)(void);

static void *chained_caps(void *pad)
{
	(void)pad;
	return video_caps_new_any();
}

static int chained_setcaps(void *pad, void *caps)
{
	struct kiki_video_decoder *decoder = decoder_for_pad(pad);
	if (!decoder)
		return 0;
	uint32_t bytes = 0;
	uint8_t *extradata = video_caps_extradata(caps, &bytes);
	if (!extradata || !bytes)
		return 1; /* Annex-B streams can carry configuration in-band. */
	uint8_t *pending = malloc(bytes);
	if (!pending)
		return 0;
	memcpy(pending, extradata, bytes);
	/* Negotiation and chain callbacks share the pad's streaming lock.
	 * Stage once per caps change; the first packet submits this AFTER its
	 * discontinuity reset, without inspecting caps again. */
	free(decoder->pending_config);
	decoder->pending_config = pending;
	decoder->pending_config_bytes = bytes;
	return 1;
}

static int chained_deliver(struct kiki_video_decoder *decoder,
	const kiki_video_acquire_response_t *first)
{
	int synchronize = first == (void *)0;
	for (;;) {
		kiki_video_acquire_response_t frame;
		if (first) {
			frame = *first;
			first = (void *)0;
		} else {
			if (!decoder->running || decoder->flushing)
				return -2; /* GST_FLOW_WRONG_STATE */
			kiki_video_acquire_payload_t request = {
				decoder->stream_cookie,
				synchronize ? KIKI_VIDEO_ACQUIRE_TOKEN_SYNC : 0,
			};
			memset(&frame, 0, sizeof(frame));
			if (exchange_video_message(KIKI_VIDEO_OP_ACQUIRE_FRAME,
			    &request, sizeof(request), &frame, sizeof(frame)))
				return -5; /* GST_FLOW_ERROR */
		}
		synchronize = 0;
		if (!decoder->running || decoder->flushing) {
			if (frame.status == KIKI_VIDEO_FRAME_RESPONSE_READY)
				release_video_sentinel(frame.sentinel);
			return -2;
		}
		if (frame.status == KIKI_VIDEO_FRAME_RESPONSE_EAGAIN ||
		    frame.status == KIKI_VIDEO_FRAME_RESPONSE_EOF)
			return 0;
		if (frame.status != KIKI_VIDEO_FRAME_RESPONSE_READY)
			return -5;
		live_sentinel_note(frame.sentinel, 1, decoder);
		decoder->frames_acquired++;
		decoder_set_caps(decoder, frame.width, frame.height);
		void *proxy = decoder_make_proxy(decoder, &frame);
		if (!proxy) {
			release_video_sentinel(frame.sentinel);
			return -5;
		}
		/* gst_pad_push takes ownership, including on a flushing return.
		 * The sink can block here for pause, pacing or downstream pressure. */
		int result = video_pad_push(decoder->appsrc_src_pad, proxy);
		if (result != 0)
			return result;
		/* SYNC completed this stream's submitted packet. pending_frames
		 * includes the frame just acquired; once it was the last one,
		 * another exchange would only ask the host to confirm emptiness.
		 * The next packet or EOS drain invokes delivery again. */
		if (frame.pending_frames <= 1u && frame.queued_packets == 0u)
			return 0;
	}
}

static int chained_packet(void *pad, void *buffer)
{
	struct kiki_video_decoder *decoder = decoder_for_pad(pad);
	int result = -2;
	if (decoder && decoder->running && !decoder->flushing) {
		kiki_video_acquire_response_t frame;
		memset(&frame, 0, sizeof(frame));
		frame.status = KIKI_VIDEO_FRAME_RESPONSE_EAGAIN;
		result = video_process_buffer(decoder, pad, buffer, &frame) == 0
			? chained_deliver(decoder, &frame) : -5;
	}
	kiki_gst_mini_object_unref(buffer);
	return result;
}

static int chained_event(void *pad, void *event)
{
	struct kiki_video_decoder *decoder = decoder_for_pad(pad);
	if (decoder) {
		(void)video_event_probe(pad, event, (void *)0);
		if (KIKI_GST_EVENT_TYPE(event) == KIKI_GST_EVENT_EOS &&
		    chained_deliver(decoder, (void *)0) != 0) {
			kiki_gst_mini_object_unref(event);
			return 0;
		}
	}
	/* Preserve the demuxer's original segments, flushes and EOS. The default
	 * source event handler similarly forwards the game's seeks upstream. */
	return video_pad_event_default(pad, event);
}

static struct kiki_video_decoder *create_chained_decoder(const char *name)
{
	void *next = (void *)(intptr_t)-1;
	video_pad_new_t pad_new = (video_pad_new_t)dlsym(next, "gst_pad_new");
	video_pad_set_function_t set_chain = (video_pad_set_function_t)dlsym(
		next, "gst_pad_set_chain_function");
	video_pad_set_function_t set_event = (video_pad_set_function_t)dlsym(
		next, "gst_pad_set_event_function");
	video_pad_set_function_t set_getcaps = (video_pad_set_function_t)dlsym(
		next, "gst_pad_set_getcaps_function");
	video_pad_set_function_t set_setcaps = (video_pad_set_function_t)dlsym(
		next, "gst_pad_set_setcaps_function");
	video_caps_new_any = (void *(*)(void))dlsym(next, "gst_caps_new_any");
	video_pad_push = (video_pad_transfer_t)dlsym(next, "gst_pad_push");
	video_pad_event_default = (video_pad_transfer_t)dlsym(
		next, "gst_pad_event_default");
	if (!pad_new || !set_chain || !set_event || !set_getcaps || !set_setcaps ||
	    !video_caps_new_any || !video_pad_push ||
	    !video_pad_event_default || !kiki_gst_bin_new ||
	    !kiki_gst_element_add_pad || !kiki_gst_mini_object_unref)
		return (void *)0;
	struct kiki_video_decoder *decoder = malloc(sizeof(*decoder));
	if (!decoder)
		return (void *)0;
	memset(decoder, 0, sizeof(*decoder));
	decoder->references = 1;
	decoder->chained = 1;
	decoder->bin = kiki_gst_bin_new(name);
	void *sink = pad_new("sink", 2); /* GST_PAD_SINK */
	void *source = pad_new("src", 1); /* GST_PAD_SRC */
	if (!decoder->bin || !sink || !source) {
		if (sink) kiki_gst_object_unref(sink);
		if (source) kiki_gst_object_unref(source);
		if (decoder->bin) kiki_gst_object_unref(decoder->bin);
		free(decoder);
		return (void *)0;
	}
	decoder->identity_sink_pad = sink;
	decoder->appsrc_src_pad = source;
	decoder->stream_cookie = (uint32_t)(uintptr_t)sink;
	set_chain(sink, (void *)chained_packet);
	set_event(sink, (void *)chained_event);
	set_getcaps(sink, (void *)chained_caps);
	set_setcaps(sink, (void *)chained_setcaps);
	set_getcaps(source, (void *)chained_caps);
	if (!kiki_gst_element_add_pad(decoder->bin, sink)) {
		kiki_gst_object_unref(sink);
		kiki_gst_object_unref(source);
		kiki_gst_object_unref(decoder->bin);
		free(decoder);
		return (void *)0;
	}
	if (!kiki_gst_element_add_pad(decoder->bin, source)) {
		kiki_gst_object_unref(source);
		kiki_gst_object_unref(decoder->bin);
		free(decoder);
		return (void *)0;
	}
	decoder->running = 1;
	decoder->pending_reset = 1;
	track_vpudec_substitute(decoder->bin, decoder);
	send_video_reset(decoder->stream_cookie);
	return decoder;
}
