#include "host/sha256.h"

#include <stdint.h>
#include <string.h>

typedef struct {
	uint32_t state[8];
	uint64_t byte_count;
	uint8_t block[64];
	size_t block_length;
} kiki_sha256_t;

static const uint32_t round_constants[64] = {
	0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
	0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
	0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
	0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
	0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
	0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
	0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
	0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
	0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
	0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
	0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
	0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
	0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
	0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
	0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
	0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

static uint32_t rotate_right(uint32_t value, unsigned count)
{
	return (value >> count) | (value << (32u - count));
}

static uint32_t load_big_endian_u32(const uint8_t *bytes)
{
	return ((uint32_t)bytes[0] << 24) |
	       ((uint32_t)bytes[1] << 16) |
	       ((uint32_t)bytes[2] << 8) |
	       (uint32_t)bytes[3];
}

static void transform(kiki_sha256_t *hash, const uint8_t block[64])
{
	uint32_t words[64];
	for (size_t index = 0; index < 16; ++index)
		words[index] = load_big_endian_u32(block + index * 4u);
	for (size_t index = 16; index < 64; ++index) {
		uint32_t first = rotate_right(words[index - 15], 7) ^
		                 rotate_right(words[index - 15], 18) ^
		                 (words[index - 15] >> 3);
		uint32_t second = rotate_right(words[index - 2], 17) ^
		                  rotate_right(words[index - 2], 19) ^
		                  (words[index - 2] >> 10);
		words[index] = words[index - 16] + first + words[index - 7] + second;
	}

	uint32_t a = hash->state[0];
	uint32_t b = hash->state[1];
	uint32_t c = hash->state[2];
	uint32_t d = hash->state[3];
	uint32_t e = hash->state[4];
	uint32_t f = hash->state[5];
	uint32_t g = hash->state[6];
	uint32_t h = hash->state[7];
	for (size_t index = 0; index < 64; ++index) {
		uint32_t choose = (e & f) ^ (~e & g);
		uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
		uint32_t upper_e = rotate_right(e, 6) ^ rotate_right(e, 11) ^
		                   rotate_right(e, 25);
		uint32_t upper_a = rotate_right(a, 2) ^ rotate_right(a, 13) ^
		                   rotate_right(a, 22);
		uint32_t first = h + upper_e + choose + round_constants[index] +
		                 words[index];
		uint32_t second = upper_a + majority;
		h = g;
		g = f;
		f = e;
		e = d + first;
		d = c;
		c = b;
		b = a;
		a = first + second;
	}
	hash->state[0] += a;
	hash->state[1] += b;
	hash->state[2] += c;
	hash->state[3] += d;
	hash->state[4] += e;
	hash->state[5] += f;
	hash->state[6] += g;
	hash->state[7] += h;
}

static void initialize(kiki_sha256_t *hash)
{
	static const uint32_t initial_state[8] = {
		0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
		0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u,
	};
	memset(hash, 0, sizeof(*hash));
	memcpy(hash->state, initial_state, sizeof(initial_state));
}

static void update(kiki_sha256_t *hash, const uint8_t *bytes, size_t length)
{
	hash->byte_count += length;
	while (length > 0) {
		size_t available = sizeof(hash->block) - hash->block_length;
		size_t count = length < available ? length : available;
		memcpy(hash->block + hash->block_length, bytes, count);
		hash->block_length += count;
		bytes += count;
		length -= count;
		if (hash->block_length == sizeof(hash->block)) {
			transform(hash, hash->block);
			hash->block_length = 0;
		}
	}
}

static void finish(kiki_sha256_t *hash, uint8_t digest[32])
{
	uint64_t bit_count = hash->byte_count * 8u;
	hash->block[hash->block_length++] = 0x80u;
	if (hash->block_length > 56u) {
		memset(hash->block + hash->block_length, 0,
		       sizeof(hash->block) - hash->block_length);
		transform(hash, hash->block);
		hash->block_length = 0;
	}
	memset(hash->block + hash->block_length, 0, 56u - hash->block_length);
	for (size_t index = 0; index < 8; ++index)
		hash->block[63u - index] = (uint8_t)(bit_count >> (index * 8u));
	transform(hash, hash->block);
	for (size_t index = 0; index < 8; ++index) {
		digest[index * 4u] = (uint8_t)(hash->state[index] >> 24);
		digest[index * 4u + 1u] = (uint8_t)(hash->state[index] >> 16);
		digest[index * 4u + 2u] = (uint8_t)(hash->state[index] >> 8);
		digest[index * 4u + 3u] = (uint8_t)hash->state[index];
	}
}

void kiki_sha256_hex(
	const void *bytes, size_t length, char output[KIKI_SHA256_HEX_CAPACITY])
{
	static const char digits[] = "0123456789abcdef";
	kiki_sha256_t hash;
	uint8_t digest[32];
	initialize(&hash);
	update(&hash, (const uint8_t *)bytes, length);
	finish(&hash, digest);
	for (size_t index = 0; index < sizeof(digest); ++index) {
		output[index * 2u] = digits[digest[index] >> 4];
		output[index * 2u + 1u] = digits[digest[index] & 0x0fu];
	}
	output[64] = '\0';
}

int kiki_sha256_matches_hex(
	const void *bytes, size_t length, const char *expected)
{
	char actual[KIKI_SHA256_HEX_CAPACITY];
	if (!expected || strlen(expected) != KIKI_SHA256_HEX_CAPACITY - 1u)
		return 0;
	kiki_sha256_hex(bytes, length, actual);
	return memcmp(actual, expected, KIKI_SHA256_HEX_CAPACITY) == 0;
}
