#include "platforms/spike/kernel/nodebus_lamp_command.h"

static int select_channels(uint8_t command, const uint8_t *payload,
	size_t length, unsigned channels, unsigned last_group, nodebus_lamp_command_t *events,
	size_t capacity, size_t *count, size_t *used, size_t *layout_count)
{
	if (!length) return 0;
	size_t position = 1;
	int ws_last_group = 0;
	unsigned last_mask = 0;
	*count = 0;
	if (!(payload[0] & 0x80u)) {
		if (!capacity) return 0;
		events[(*count)++].channel = payload[0];
		if (command & 0x20u) {
			uint8_t item;
			do {
				if (position >= length || *count >= capacity) return 0;
				item = payload[position++];
				events[(*count)++].channel = item & 0x7fu;
			} while (!(item & 0x80u));
		}
		for (size_t item = 0; item < *count; ++item)
			if (events[item].channel >= channels) return 0;
	} else {
		if (length < 2) return 0;
		unsigned start = payload[1] >> 4;
		unsigned end = payload[1] & 0x0fu;
		/* Plain pin group 12 overruns its lamp array. WS permits group 12
		 * (scalar 96..103 before banking), but later groups overwrite the
		 * parser's local selection storage. Reject those malformed spans. */
		if (start > end || end > last_group) return 0;
		ws_last_group = last_group == 12 && end == 12;
		unsigned groups = end - start + 1;
		unsigned selectors = payload[0] & 0x3fu;
		uint8_t default_mask = payload[0] & 0x40u ? 0xffu : 0u;
		position = 2;
		if (groups > 8) {
			if (command & 0x20u) {
				if (position >= length) return 0;
				selectors |= (unsigned)payload[position++] << 4;
			} else {
				selectors |= 0xff0u;
			}
		}
		for (unsigned offset = 0; offset < groups; ++offset) {
			/* Span length selects the grammar, never bytes remaining. Short
			 * spans always carry endpoint masks; long spans select every mask.
			 * The low six and extended eight selector bits overlap. */
			int explicit_mask = groups > 8
				? (selectors & (1u << offset)) != 0
				: offset == 0 || offset == groups - 1 ||
				  (selectors & (1u << (offset - 1))) != 0;
			uint8_t mask = default_mask;
			if (explicit_mask) {
				if (position >= length) return 0;
				mask = payload[position++];
			}
			last_mask = mask;
			for (unsigned bit = 0; bit < 8; ++bit) {
				if (!(mask & (1u << bit))) continue;
				if (*count >= capacity) return 0;
				events[(*count)++].channel = (uint16_t)((start + offset) * 8 + bit);
			}
		}
	}
	/* WS group 12 shares the original temporary selected-count byte. The
	 * final mask supplies data offsets; emitted event count stays separate. */
	*layout_count = ws_last_group ? last_mask : *count;
	*used = position;
	return 1;
}

static int parse_multiple2(nodebus_lamp_grammar_t grammar, uint8_t command,
	const uint8_t *payload, size_t length, nodebus_lamp_command_t *events,
	size_t capacity, size_t *count, int strict_embedded_mode)
{
	if (!length) return 0;
	unsigned channels = grammar == NODEBUS_LAMP_GRAMMAR_PIN1112 ? 64 : 96;
	uint8_t mode = command & 0x1cu;
	uint16_t base = 0;
	if (mode == 0x10u) {
		/* Exact 1.43 rejects reserved low bits and a nested mode escape.
		 * Earlier images ignore these bits; preserve their grammar. */
		if (strict_embedded_mode && ((payload[0] & 3u) ||
			(payload[0] & 0x1cu) == 0x10u)) return 0;
		unsigned bank = payload[0] >> 5;
		/* WS-only 1.43 dropped the bank bound and calls its setter for banks
		 * 5-7. Those channels lie beyond the 464-entry arrays, so the channel
		 * check below still refuses every command that selects one. */
		if (bank > (grammar == NODEBUS_LAMP_GRAMMAR_WS1313 && strict_embedded_mode ? 7u :
		    grammar == NODEBUS_LAMP_GRAMMAR_COMPAT ||
		    grammar == NODEBUS_LAMP_GRAMMAR_BRIDGE0985 ||
		    grammar == NODEBUS_LAMP_GRAMMAR_WS1313 ? 4u : 0u)) return 0;
		base = (uint16_t)(bank * 96u);
		mode = payload[0] & 0x1cu;
		++payload;
		--length;
	}
	size_t selected, position, layout_count;
	if (!select_channels(command, payload, length, channels,
		grammar == NODEBUS_LAMP_GRAMMAR_WS1313 ? 12u : channels / 8u - 1u, events,
		capacity, &selected, &position, &layout_count)) return 0;
	/* The bridge stores the explicit-list count in one byte after scanning
	 * the terminator. Level/time data still begins after the complete list. */
	if (grammar == NODEBUS_LAMP_GRAMMAR_BRIDGE0985 && !(payload[0] & 0x80u)) {
		selected &= 0xffu;
		layout_count = selected;
	}
	int grouped = (payload[0] & 0x80u) != 0;
	const uint8_t *bits = NULL;
	if (grouped && (mode & 0x08u)) {
		size_t packed_length = (layout_count + 7) / 8;
		if ((selected + 7) / 8 > length - position) return 0;
		bits = payload + position;
		position += packed_length;
	}
	unsigned brightness = command & 3u;
	size_t level_bytes = brightness == 2 ? layout_count : brightness == 3 ? 1 : 0;
	size_t level_reads = brightness == 2 ? selected : brightness == 3 ? 1 : 0;
	/* Group12 can advance an unused tail pointer beyond the payload. Bound
	 * actual reads, not that skipped span; later time reads are checked below. */
	if (level_reads && (position > length || level_reads > length - position)) return 0;
	for (size_t item = 0; item < selected; ++item)
		events[item].level = brightness == 2 ? payload[position + item] :
			brightness == 3 ? payload[position] : brightness == 1 ? 255 : 0;
	position += level_bytes;
	uint8_t common = 0, alternate = 0;
	if (mode & 0x10u) {
		if (position >= length) return 0;
		common = payload[position++];
	}
	if ((mode & 0x0cu) == 0x08u) {
		if (position >= length) return 0;
		alternate = payload[position++];
	}
	for (size_t item = 0; item < selected; ++item) {
		int overridden = bits && (bits[item / 8] & (1u << (item % 8)));
		events[item].time = common;
		if (mode == 0 || ((mode & 0x0cu) == 0x0cu && (!grouped || overridden))) {
			if (position >= length) return 0;
			events[item].time = payload[position++];
		} else if ((mode & 0x0cu) == 0x08u && overridden) {
			events[item].time = alternate;
		}
		events[item].channel += base;
		if (grammar == NODEBUS_LAMP_GRAMMAR_WS1313 &&
		    events[item].channel >= NODEBUS_LAMP_WS_MAX_EVENTS) return 0;
	}
	/* Trailing bytes are ignored by the original grammar. */
	*count = selected;
	return 1;
}

static int parse_contiguous(unsigned channels, const uint8_t *payload, size_t length,
	nodebus_lamp_command_t *events, size_t capacity, size_t *count)
{
	if (length < 3) return 0;
	unsigned first = (unsigned)payload[0] | ((unsigned)payload[1] << 8);
	uint8_t common = payload[2];
	size_t tail = length - 3;
	if (common == 255 && (tail & 1u)) return 0;
	size_t selected = common == 255 ? tail / 2 : tail;
	if (first >= channels || selected > channels - first || selected > capacity) return 0;
	for (size_t item = 0; item < selected; ++item) {
		events[item].channel = (uint16_t)(first + item);
		events[item].time = common == 255 ? payload[3 + 2 * item] : common;
		events[item].level = common == 255 ? payload[4 + 2 * item] : payload[3 + item];
	}
	*count = selected;
	return 1;
}

static int parse_rgb_range(const uint8_t *payload, size_t length,
	nodebus_lamp_command_t *events, size_t capacity, size_t *count)
{
	if (length < 6) return 0;
	unsigned first = payload[0], last = payload[1];
	if (first > last) { unsigned swap = first; first = last; last = swap; }
	size_t selected = (last - first + 1u) * 3u;
	/* Original C1 writes all three legs even for pixel 154, which overruns
	 * its 464-channel arrays. Reject the whole range before applying it. */
	if (last >= NODEBUS_LAMP_WS_MAX_EVENTS / 3u || selected > capacity) return 0;
	for (size_t item = 0; item < selected; ++item) {
		events[item].channel = (uint16_t)(first * 3u + item);
		events[item].level = payload[2 + item % 3u];
		events[item].time = payload[5];
	}
	*count = selected;
	return 1;
}

nodebus_lamp_grammar_t nodebus_lamp_grammar_base(nodebus_lamp_grammar_t grammar)
{
	if (grammar == NODEBUS_LAMP_GRAMMAR_PIN1112_143) return NODEBUS_LAMP_GRAMMAR_PIN1112;
	if (grammar == NODEBUS_LAMP_GRAMMAR_PIN1313_143) return NODEBUS_LAMP_GRAMMAR_PIN1313;
	if (grammar == NODEBUS_LAMP_GRAMMAR_WS1313_143) return NODEBUS_LAMP_GRAMMAR_WS1313;
	return grammar;
}

int nodebus_lamp_command_parse(nodebus_lamp_grammar_t grammar,
	uint8_t command, const uint8_t *payload, size_t length,
	nodebus_lamp_command_t *events, size_t capacity, size_t *count)
{
	if (!count) return NODEBUS_LAMP_PARSE_INVALID;
	*count = 0;
	int strict_embedded_mode = grammar == NODEBUS_LAMP_GRAMMAR_PIN1112_143 ||
		grammar == NODEBUS_LAMP_GRAMMAR_PIN1313_143 ||
		grammar == NODEBUS_LAMP_GRAMMAR_WS1313_143;
	grammar = nodebus_lamp_grammar_base(grammar);
	size_t payload_limit = grammar == NODEBUS_LAMP_GRAMMAR_BRIDGE0985
		? NODEBUS_LAMP_BRIDGE_MAX_EVENTS : NODEBUS_LAMP_COMMAND_MAX_EVENTS;
	size_t maximum = grammar == NODEBUS_LAMP_GRAMMAR_WS1313
		? NODEBUS_LAMP_WS_MAX_EVENTS : payload_limit;
	if (!events || (!payload && length) || length > payload_limit ||
	    grammar < NODEBUS_LAMP_GRAMMAR_COMPAT || grammar > NODEBUS_LAMP_GRAMMAR_WS1313)
		return NODEBUS_LAMP_PARSE_INVALID;
	if (capacity > maximum) capacity = maximum;
	/* Unqualified boards retain the former decoder's event bound until their
	 * application is selected explicitly. Qualified lists use the wire bound. */
	if (grammar == NODEBUS_LAMP_GRAMMAR_COMPAT && capacity > 96) capacity = 96;
	if (command >= 0x80 && command <= 0xbf)
		return parse_multiple2(grammar, command, payload, length, events, capacity, count, strict_embedded_mode)
			? NODEBUS_LAMP_PARSE_OK : NODEBUS_LAMP_PARSE_INVALID;
	if ((command >= 0xc0 && command <= 0xcf && grammar == NODEBUS_LAMP_GRAMMAR_PIN1313) ||
	    (command == 0xc0 && grammar == NODEBUS_LAMP_GRAMMAR_WS1313))
		return parse_contiguous(grammar == NODEBUS_LAMP_GRAMMAR_WS1313 ? 464u : 96u,
			payload, length, events, capacity, count)
			? NODEBUS_LAMP_PARSE_OK : NODEBUS_LAMP_PARSE_INVALID;
	if (command == 0xc1 && grammar == NODEBUS_LAMP_GRAMMAR_WS1313)
		return parse_rgb_range(payload, length, events, capacity, count)
			? NODEBUS_LAMP_PARSE_OK : NODEBUS_LAMP_PARSE_INVALID;
	return NODEBUS_LAMP_PARSE_UNSUPPORTED;
}
