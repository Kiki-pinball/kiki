#ifndef KIKI_OUTPUT_LEVELS_READER_H
#define KIKI_OUTPUT_LEVELS_READER_H

#include "api/kiki_output_ring.h"

/* Observation state owned by the single level consumer, never the producer.
 * Keep banks separate: querying GI must not acknowledge an unread lamp endpoint.
 * This is invalidated, not rewound, when the machine restores a checkpoint. */
typedef struct {
	uint8_t lamps_pending;
	uint8_t gi_pending;
} kiki_output_levels_reader_t;

static inline void kiki_output_levels_reader_reset(
	kiki_output_levels_reader_t *reader)
{
	reader->lamps_pending = 1;
	reader->gi_pending = 1;
}

/* Zero means unavailable; the sampler must leave caller arrays untouched. */
typedef int (*kiki_output_levels_sampler_t)(void *source, uint64_t now_ms,
	uint8_t *lamps, size_t lamp_capacity, uint8_t *gi, size_t gi_capacity,
	uint64_t *sequence, uint32_t *active_fades);

static inline int kiki_output_levels_sample_ring(void *source, uint64_t now_ms,
	uint8_t *lamps, size_t lamp_capacity, uint8_t *gi, size_t gi_capacity,
	uint64_t *sequence, uint32_t *active_fades)
{
	kiki_output_ring_read_levels(source, now_ms, lamps, lamp_capacity,
		gi, gi_capacity, sequence, active_fades);
	return 1;
}

/* The runtime supplies its current clock; tests supply exact instants. This
 * helper is the public level API's complete sampling/acknowledgement path. */
static inline int kiki_output_levels_reader_sample(
	kiki_output_levels_reader_t *reader, kiki_output_levels_sampler_t sample, void *source,
	uint64_t now_ms, uint64_t after_sequence,
	uint8_t *lamps, size_t lamp_capacity, uint8_t *gi, size_t gi_capacity,
	kiki_output_levels_t *levels)
{
	int read_lamps = lamps && lamp_capacity;
	int read_gi = gi && gi_capacity;
	levels->struct_size = (uint32_t)sizeof(*levels);
	levels->lamp_count = 0;
	levels->gi_count = 0;
	if (!sample(source, now_ms, NULL, 0, NULL, 0,
		&levels->sequence, &levels->active_fades)) {
		kiki_output_levels_reader_reset(reader);
		levels->sequence = after_sequence;
		levels->active_fades = 1;
		return 0;
	}
	if (levels->sequence != after_sequence || levels->active_fades) {
		reader->lamps_pending = 1;
		reader->gi_pending = 1;
	}
	if (levels->sequence == after_sequence && !levels->active_fades &&
	    !(read_lamps && reader->lamps_pending) &&
	    !(read_gi && reader->gi_pending))
		return 1;
	if (!read_lamps && !read_gi)
		return 1;
	uint64_t probed_sequence = levels->sequence;
	if (!sample(source, now_ms,
		read_lamps ? lamps : NULL, read_lamps ? lamp_capacity : 0,
		read_gi ? gi : NULL, read_gi ? gi_capacity : 0,
		&levels->sequence, &levels->active_fades)) {
		kiki_output_levels_reader_reset(reader);
		levels->sequence = after_sequence;
		levels->active_fades = 1;
		return 0;
	}
	/* A producer can publish after an array element was copied but before the
	 * final sequence read. Keep even copied banks pending until a stable sample
	 * follows, so adopting that new sequence cannot hide its actual levels. */
	int still_pending = levels->active_fades || levels->sequence != probed_sequence;
	if (still_pending) {
		reader->lamps_pending = 1;
		reader->gi_pending = 1;
	}
	if (read_lamps) {
		levels->lamp_count = (uint32_t)(lamp_capacity < KIKI_OUTPUT_LEVEL_LAMPS
			? lamp_capacity : KIKI_OUTPUT_LEVEL_LAMPS);
		reader->lamps_pending = still_pending;
	}
	if (read_gi) {
		levels->gi_count = (uint32_t)(gi_capacity < KIKI_OUTPUT_LEVEL_GI
			? gi_capacity : KIKI_OUTPUT_LEVEL_GI);
		reader->gi_pending = still_pending;
	}
	return 1;
}

static inline int kiki_output_levels_reader_read(
	kiki_output_levels_reader_t *reader, kiki_output_ring_t *ring,
	uint64_t now_ms, uint64_t after_sequence,
	uint8_t *lamps, size_t lamp_capacity, uint8_t *gi, size_t gi_capacity,
	kiki_output_levels_t *levels)
{
	return kiki_output_levels_reader_sample(reader, kiki_output_levels_sample_ring, ring,
		now_ms, after_sequence, lamps, lamp_capacity, gi, gi_capacity, levels);
}

#endif
