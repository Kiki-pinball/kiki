/* Synthetic ARM and Thumb instruction contracts. */
#ifndef KIKI_CPU_CONTRACT_ARM32_H
#define KIKI_CPU_CONTRACT_ARM32_H

#include "cpu_contract_fixture.h"

static void test_arm32_core_lane_moves(const kiki_cpu_backend_t *backend,
                                       kiki_cpu_model_t model)
{
	if (model != KIKI_CPU_ARMV7) return;
	fixture_t fixture;
	if (!fixture_open(&fixture, backend, model)) goto done;
	/* Literal A32 encodings from DDI 0406C.d A8.8.342/343. T32 uses
	 * the same fields with the first halfword stored first. */
	const struct { uint32_t word; unsigned d, offset, bytes; bool read, zero; } cases[] = {
		{0xee013b90, 17, 0, 4, false, false}, {0xee213b90, 17, 4, 4, false, false},
		{0xee6f3bf0, 31, 7, 1, false, false}, {0xee203bb0, 16, 4, 2, false, false},
		{0xee113b90, 17, 0, 4, true, false}, {0xee313b90, 17, 4, 4, true, false},
		{0xee7f3bf0, 31, 7, 1, true, false}, {0xeeff3bf0, 31, 7, 1, true, true},
		{0xee303bb0, 16, 4, 2, true, false}, {0xeeb03bb0, 16, 4, 2, true, true}
	};
	for (unsigned thumb = 0; thumb < 2; ++thumb) {
		for (unsigned c = 0; c < sizeof(cases) / sizeof(cases[0]); ++c) {
			for (unsigned high = 0; high < 2; ++high) {
				uint8_t expected[16][16];
				for (unsigned q = 0; q < 16; ++q) {
					for (unsigned b = 0; b < 16; ++b)
						expected[q][b] = (uint8_t)((q * 17u + b * 3u) % 128u + high * 128u);
					REQUIRE_OK(kiki_cpu_write_register(fixture.cpu, reg(KIKI_CPU_VECTOR, q), expected[q], 16));
				}
				uint32_t input = high ? UINT32_C(0x89abcdef) : UINT32_C(0x12345678);
				uint32_t cpsr = UINT32_C(0x90000010) | (thumb ? 32u : 0u);
				REQUIRE_OK(write_value(fixture.cpu, KIKI_CPU_STATUS, 0, cpsr));
				for (unsigned r = 0; r < 15; ++r)
					REQUIRE_OK(write_value(fixture.cpu, KIKI_CPU_GPR, r, input + r));
				uint32_t fpscr = UINT32_C(0xa837009f), enable = UINT32_C(0x40000000);
				REQUIRE_OK(kiki_cpu_write_register(fixture.cpu, reg(KIKI_CPU_FP_ENABLE, 0), &enable, 4));
				REQUIRE_OK(kiki_cpu_write_register(fixture.cpu, reg(KIKI_CPU_FP_STATUS, 0), &fpscr, 4));
				uint32_t word = cases[c].word;
				emit32(fixture.ram, thumb ? (word << 16) | (word >> 16) : word);
				REQUIRE_OK(kiki_cpu_invalidate(fixture.cpu, fixture.code, 4));
				REQUIRE_OK(execute(fixture.cpu, fixture.code | thumb, 4));
				uint8_t *element = expected[cases[c].d / 2] + (cases[c].d % 2) * 8 + cases[c].offset;
				uint32_t core = input + 3;
				if (cases[c].read) {
					core = 0;
					for (unsigned b = 0; b < cases[c].bytes; ++b) core |= (uint32_t)element[b] << (b * 8);
					if (!cases[c].zero && cases[c].bytes < 4 && (element[cases[c].bytes - 1] & 128u))
						core |= UINT32_MAX << (cases[c].bytes * 8);
				} else {
					for (unsigned b = 0; b < cases[c].bytes; ++b) element[b] = (uint8_t)(core >> (b * 8));
				}
				for (unsigned q = 0; q < 16; ++q) {
					uint8_t actual[16];
					REQUIRE_OK(kiki_cpu_read_register(fixture.cpu, reg(KIKI_CPU_VECTOR, q), actual, 16));
					REQUIRE(memcmp(actual, expected[q], 16) == 0);
				}
				uint64_t actual;
				for (unsigned r = 0; r < 15; ++r) {
					REQUIRE_OK(read_value(fixture.cpu, KIKI_CPU_GPR, r, &actual));
					REQUIRE(actual == (r == 3 ? core : input + r));
				}
				REQUIRE_OK(read_value(fixture.cpu, KIKI_CPU_PC, 0, &actual));
				REQUIRE(actual == fixture.code + 4);
				REQUIRE_OK(read_value(fixture.cpu, KIKI_CPU_STATUS, 0, &actual));
				REQUIRE(actual == cpsr);
				uint32_t observed;
				REQUIRE_OK(kiki_cpu_read_register(fixture.cpu, reg(KIKI_CPU_FP_STATUS, 0), &observed, 4));
				REQUIRE(observed == fpscr);
				REQUIRE_OK(kiki_cpu_read_register(fixture.cpu, reg(KIKI_CPU_FP_ENABLE, 0), &observed, 4));
				REQUIRE(observed == enable);
			}
		}
	}
done:
	fixture_close(&fixture);
}

static void test_thumb_compare_branch(const kiki_cpu_backend_t *backend,
                                      kiki_cpu_model_t model)
{
	if (model != KIKI_CPU_ARMV7) return;
	fixture_t fixture;
	if (!fixture_open(&fixture, backend, model)) goto done;
	/* ARM DDI 0406C.d A8.8.29: T1 uses i:imm5:0, relative to PC+4.
	 * Exercise every offset and low register, independent of condition flags. */
	const uint32_t inputs[] = {0, 1, UINT32_C(0x80000000)};
	for (unsigned op = 0; op < 2; ++op) {
		for (unsigned displacement = 0; displacement <= 126; displacement += 2) {
			for (unsigned rn = 0; rn < 8; ++rn) {
				uint16_t word = (uint16_t)(0xb100u | (op << 11) | rn |
					((displacement & 64u) << 3) | ((displacement & 62u) << 2));
				fixture.ram[0] = (uint8_t)word;
				fixture.ram[1] = (uint8_t)(word >> 8);
				REQUIRE_OK(kiki_cpu_invalidate(fixture.cpu, fixture.code, 2));
				for (unsigned input = 0; input < 3; ++input) {
					for (unsigned flags = 0; flags < 2; ++flags) {
						uint32_t cpsr = flags ? UINT32_C(0xa0000030) : UINT32_C(0x50000030);
						REQUIRE_OK(write_value(fixture.cpu, KIKI_CPU_GPR, rn, inputs[input]));
						REQUIRE_OK(write_value(fixture.cpu, KIKI_CPU_STATUS, 0, cpsr));
						kiki_cpu_run_t run = {fixture.code | 1u, fixture.code + 256, 1000000, 1};
						REQUIRE_OK(kiki_cpu_execute(fixture.cpu, &run));
						bool taken = (inputs[input] != 0) == (op != 0);
						uint64_t actual, expected = fixture.code + (taken ? 4 + displacement : 2);
						REQUIRE_OK(read_value(fixture.cpu, KIKI_CPU_PC, 0, &actual));
						if (actual != expected)
							fprintf(stderr, "  Thumb compare branch: word=%04x input=%08x flags=%08x PC=%llx expected=%llx\n",
							        word, inputs[input], cpsr, (unsigned long long)actual,
							        (unsigned long long)expected);
						REQUIRE(actual == expected);
						REQUIRE_OK(read_value(fixture.cpu, KIKI_CPU_GPR, rn, &actual));
						REQUIRE(actual == inputs[input]);
						REQUIRE_OK(read_value(fixture.cpu, KIKI_CPU_STATUS, 0, &actual));
						REQUIRE(actual == cpsr);
					}
				}
			}
		}
	}
done:
	fixture_close(&fixture);
}

static void test_arm32_dsp_results(const kiki_cpu_backend_t *backend,
                                    kiki_cpu_model_t model)
{
	/* Literal DDI0406C.d programs with independent integer results, also run
	 * in the no-Unicorn build. The larger DSP matrix adds oracle comparison.
	 * R1/R2 are sources, R3 is the accumulator or high half, R0 is the result
	 * or low half. Halfword suffixes select signed bottom/top source halves. */
	typedef struct {
		const char *name;
		uint32_t arm, thumb, x, y, initial0, initial3, result0, result3, q;
	} result_case_t;
	static const result_case_t halfword_cases[] = {
		{"SMULBB", 0xe1600281, 0xfb11f002, 0x80007fff, 0x0002ffff,
		 0, 0x7fffffff, 0xffff8001, 0x7fffffff, 0},
		{"SMULBT", 0xe16002c1, 0xfb11f012, 0x80007fff, 0x0002ffff,
		 0, 0x7fffffff, 0x0000fffe, 0x7fffffff, 0},
		{"SMULTB", 0xe16002a1, 0xfb11f022, 0x80007fff, 0x0002ffff,
		 0, 0x7fffffff, 0x00008000, 0x7fffffff, 0},
		{"SMULTT", 0xe16002e1, 0xfb11f032, 0x80007fff, 0x0002ffff,
		 0, 0x7fffffff, 0xffff0000, 0x7fffffff, 0},
		{"SMLABB", 0xe1003281, 0xfb113002, 0x80007fff, 0x0002ffff,
		 0, 0x7fffffff, 0x7fff8000, 0x7fffffff, 0},
		{"SMLABT", 0xe10032c1, 0xfb113012, 0x80007fff, 0x0002ffff,
		 0, 0x7fffffff, 0x8000fffd, 0x7fffffff, 0x08000000},
		{"SMLATB", 0xe10032a1, 0xfb113022, 0x80007fff, 0x0002ffff,
		 0, 0x7fffffff, 0x80007fff, 0x7fffffff, 0x08000000},
		{"SMLATT", 0xe10032e1, 0xfb113032, 0x80007fff, 0x0002ffff,
		 0, 0x7fffffff, 0x7ffeffff, 0x7fffffff, 0},
		{"SMULWB", 0xe12002a1, 0xfb31f002, 0xfffeffff, 0x0001ffff,
		 0, 0x7fffffff, 1, 0x7fffffff, 0},
		{"SMULWT floor negative", 0xe12002e1, 0xfb31f012, 0xfffeffff, 0x0001ffff,
		 0, 0x7fffffff, 0xfffffffe, 0x7fffffff, 0},
		{"SMLAWB overflow", 0xe1203281, 0xfb313002, 0xfffeffff, 0x0001ffff,
		 0, 0x7fffffff, 0x80000000, 0x7fffffff, 0x08000000},
		{"SMLAWT floor negative", 0xe12032c1, 0xfb313012, 0xfffeffff, 0x0001ffff,
		 0, 0x7fffffff, 0x7ffffffd, 0x7fffffff, 0},
		{"SMLALBB wrap", 0xe1430281, 0xfbc10382, 1, 1,
		 0xffffffff, 0xffffffff, 0, 0, 0},
		{"SMLALBT sign boundary", 0xe14302c1, 0xfbc10392, 0x80007fff, 0x0002ffff,
		 0, 0x80000000, 0x0000fffe, 0x80000000, 0},
		{"SMLALTB carry", 0xe14302a1, 0xfbc103a2, 0x80007fff, 0x0002ffff,
		 0xffffffff, 0, 0x00007fff, 1, 0},
		{"SMLALTT negative", 0xe14302e1, 0xfbc103b2, 0x80007fff, 0x0002ffff,
		 0, 0, 0xffff0000, 0xffffffff, 0},
		{"SMLABB negative overflow", 0xe1003281, 0xfb113002, 0x00008000, 0x00007fff,
		 0, 0x80000000, 0x40008000, 0x80000000, 0x08000000},
		{"SMLAWB negative fractional", 0xe1203281, 0xfb313002, 0xfffeffff, 1,
		 0, 5, 3, 5, 0}
	};
	/* ARMv7-only media arithmetic preserves every application status bit,
	 * including Q on overflowing accumulations and GE on byte differences. */
	static const result_case_t media_cases[] = {
		{"SMLALD negative", 0xe7430211, 0xfbc103c2, 0x80007fff, 0x0002ffff,
		 0, 0, 0xfffe8001, 0xffffffff, 0},
		{"SMLALDX exchange", 0xe7430231, 0xfbc103d2, 0x80007fff, 0x0002ffff,
		 0, 0, 0x00017ffe, 0, 0},
		{"SMLSLD difference", 0xe7430251, 0xfbd103c2, 0x80007fff, 0x0002ffff,
		 0, 0, 0x00008001, 0, 0},
		{"SMLSLDX exchange", 0xe7430271, 0xfbd103d2, 0x80007fff, 0x0002ffff,
		 0, 0, 0x00007ffe, 0, 0},
		{"SMLALD positive 33-bit sum", 0xe7430211, 0xfbc103c2, 0x80008000, 0x80008000,
		 0, 0, 0x80000000, 0, 0},
		{"SMLALD carry", 0xe7430211, 0xfbc103c2, 0x00010001, 0x00010001,
		 0xffffffff, 0, 1, 1, 0},
		{"SMLALD modulo wrap", 0xe7430211, 0xfbc103c2, 0x00010001, 0x00010001,
		 0xffffffff, 0xffffffff, 1, 0, 0},
		{"SMLALD signed boundary", 0xe7430211, 0xfbc103c2, 0x00010001, 0x00010001,
		 0xffffffff, 0x7fffffff, 1, 0x80000000, 0},
		{"SMMUL positive tie", 0xe750f211, 0xfb51f002, 0x40000000, 2,
		 0, 5, 0, 5, 0},
		{"SMMULR positive tie", 0xe750f231, 0xfb51f012, 0x40000000, 2,
		 0, 5, 1, 5, 0},
		{"SMMUL negative tie", 0xe750f211, 0xfb51f002, 0xc0000000, 2,
		 0, 5, 0xffffffff, 5, 0},
		{"SMMULR negative tie", 0xe750f231, 0xfb51f012, 0xc0000000, 2,
		 0, 5, 0, 5, 0},
		{"SMMUL signed extremes", 0xe750f211, 0xfb51f002, 0x80000000, 0x80000000,
		 0, 5, 0x40000000, 5, 0},
		{"SMMLA signed wrap", 0xe7503211, 0xfb513002, 0x80000000, 0x80000000,
		 0, 0x7fffffff, 0xbfffffff, 0x7fffffff, 0},
		{"SMMLAR rounded wrap", 0xe7503231, 0xfb513012, 0x40000000, 2,
		 0, 0x7fffffff, 0x80000000, 0x7fffffff, 0},
		{"SMMLS low-word borrow", 0xe75032d1, 0xfb613002, 1, 1,
		 0, 0, 0xffffffff, 0, 0},
		{"SMMLSR low-word rounding", 0xe75032f1, 0xfb613012, 1, 1,
		 0, 0, 0, 0, 0},
		{"SMMLS subtract negative", 0xe75032d1, 0xfb613002, 0xffffffff, 1,
		 0, 0, 0, 0, 0},
		{"SMMLSR subtract negative tie", 0xe75032f1, 0xfb613012, 0xc0000000, 2,
		 0, 0, 1, 0, 0},
		{"SMMLS negative tie", 0xe75032d1, 0xfb613002, 0x40000000, 2,
		 0, 0, 0xffffffff, 0, 0},
		{"SMMLSR negative tie", 0xe75032f1, 0xfb613012, 0x40000000, 2,
		 0, 0, 0, 0, 0},
		{"SMMLS 64-bit wrap", 0xe75032d1, 0xfb613002, 0x80000000, 0x80000000,
		 0, 0x80000000, 0x40000000, 0x80000000, 0},
		{"USAD8 maximum", 0xe780f211, 0xfb71f002, 0, 0xffffffff,
		 0, 5, 1020, 5, 0},
		{"USAD8 unsigned bytes", 0xe780f211, 0xfb71f002, 0x807fff00, 0x008001ff,
		 0, 5, 638, 5, 0},
		{"USADA8 modulo wrap", 0xe7803211, 0xfb713002, 0, 0xffffffff,
		 0, 0xffffffff, 1019, 0xffffffff, 0},
		{"USADA8 signed boundary", 0xe7803211, 0xfb713002, 0, 0xffffffff,
		 0, 0x7fffffff, 0x800003fb, 0x7fffffff, 0},
		{"PKHBT no shift", 0xe6810012, 0xeac10002, 0x12345678, 0x89abcdef,
		 0, 5, 0x89ab5678, 5, 0},
		{"PKHBT shift 31", 0xe6810f92, 0xeac170c2, 0x12345678, 1,
		 0, 5, 0x80005678, 5, 0},
		{"PKHTB ASR 32 negative", 0xe6810052, 0xeac10022, 0x12345678, 0x80000000,
		 0, 5, 0x1234ffff, 5, 0},
		{"PKHTB ASR 32 positive", 0xe6810052, 0xeac10022, 0x12345678, 0x7fffffff,
		 0, 5, 0x12340000, 5, 0},
		{"PKHTB ASR 16", 0xe6810852, 0xeac14022, 0x12345678, 0x89abcdef,
		 0, 5, 0x123489ab, 5, 0},
		{"SXTB rotate 8", 0xe6af0471, 0xfa4ff091, 0x80ff7f01, 0,
		 0, 5, 0x7f, 5, 0},
		{"SXTB rotate 24 negative", 0xe6af0c71, 0xfa4ff0b1, 0x80ff7f01, 0,
		 0, 5, 0xffffff80, 5, 0},
		{"SXTH rotate 8", 0xe6bf0471, 0xfa0ff091, 0x80ff7f01, 0,
		 0, 5, 0xffffff7f, 5, 0},
		{"SXTB16 rotate 8", 0xe68f0471, 0xfa2ff091, 0x80ff7f01, 0,
		 0, 5, 0xff80007f, 5, 0},
		{"UXTB rotate 24", 0xe6ef0c71, 0xfa5ff0b1, 0x80ff7f01, 0,
		 0, 5, 0x80, 5, 0},
		{"UXTH rotate 8", 0xe6ff0471, 0xfa1ff091, 0x80ff7f01, 0,
		 0, 5, 0xff7f, 5, 0},
		{"UXTB16 rotate 8", 0xe6cf0471, 0xfa3ff091, 0x80ff7f01, 0,
		 0, 5, 0x0080007f, 5, 0},
		{"SXTAB signed wrap", 0xe6a10072, 0xfa41f082, 0x80000000, 0x80,
		 0, 5, 0x7fffff80, 5, 0},
		{"SXTAH negative halfword", 0xe6b10072, 0xfa01f082, 0x7fff0001, 0xffff8000,
		 0, 5, 0x7ffe8001, 5, 0},
		{"SXTAB16 independent carry", 0xe6810072, 0xfa21f082, 0x1234ffff, 0x00ff0001,
		 0, 5, 0x12330000, 5, 0},
		{"SXTAB16 independent borrow", 0xe6810072, 0xfa21f082, 0x12340000, 0x000100ff,
		 0, 5, 0x1235ffff, 5, 0},
		{"UXTAB modulo wrap", 0xe6e10072, 0xfa51f082, 0xffffffff, 0xff,
		 0, 5, 0xfe, 5, 0},
		{"UXTAH modulo wrap", 0xe6f10072, 0xfa11f082, 0xffff8001, 0xffff,
		 0, 5, 0x8000, 5, 0},
		{"UXTAB16 independent carry", 0xe6c10072, 0xfa31f082, 0xffffffff, 0x00010001,
		 0, 5, 0, 5, 0},
		{"REV bytes", 0xe6bf0f31, 0xfa91f081, 0x12345680, 0,
		 0, 5, 0x80563412, 5, 0},
		{"REV16 halfwords", 0xe6bf0fb1, 0xfa91f091, 0x12345680, 0,
		 0, 5, 0x34128056, 5, 0},
		{"REVSH negative", 0xe6ff0fb1, 0xfa91f0b1, 0xdead0080, 0,
		 0, 5, 0xffff8000, 5, 0},
		{"REVSH positive", 0xe6ff0fb1, 0xfa91f0b1, 0xdead8000, 0,
		 0, 5, 0x80, 5, 0},
		{"RBIT", 0xe6ff0f31, 0xfa91f0a1, 0x01234567, 0,
		 0, 5, 0xe6a2c480, 5, 0},
		{"SBFX negative byte", 0xe7a70251, 0xf3411007, 0x89abcdef, 0,
		 0, 5, 0xffffffde, 5, 0},
		{"UBFX byte", 0xe7e70251, 0xf3c11007, 0x89abcdef, 0,
		 0, 5, 0xde, 5, 0},
		{"SBFX top bit", 0xe7a00fd1, 0xf34170c0, 0x89abcdef, 0,
		 0, 5, 0xffffffff, 5, 0},
		{"UBFX top bit", 0xe7e00fd1, 0xf3c170c0, 0x89abcdef, 0,
		 0, 5, 1, 5, 0},
		{"SBFX full word", 0xe7bf0051, 0xf341001f, 0x89abcdef, 0,
		 0, 5, 0x89abcdef, 5, 0},
		{"UBFX full word", 0xe7ff0051, 0xf3c1001f, 0x89abcdef, 0,
		 0, 5, 0x89abcdef, 5, 0},
		{"BFI byte", 0xe7cf0411, 0xf361200f, 0x12345678, 0,
		 0xa5a5a5a5, 5, 0xa5a578a5, 5, 0},
		{"BFI full word", 0xe7df0011, 0xf361001f, 0x12345678, 0,
		 0xa5a5a5a5, 5, 0x12345678, 5, 0},
		{"BFI top bit", 0xe7df0f91, 0xf36170df, 0, 0,
		 0xa5a5a5a5, 5, 0x25a5a5a5, 5, 0},
		{"BFC byte", 0xe7cf041f, 0xf36f200f, 0, 0,
		 0xa5a5a5a5, 5, 0xa5a500a5, 5, 0},
		{"BFC full word", 0xe7df001f, 0xf36f001f, 0, 0,
		 0xa5a5a5a5, 5, 0, 5, 0},
		{"BFC top bit", 0xe7df0f9f, 0xf36f70df, 0, 0,
		 0xa5a5a5a5, 5, 0x25a5a5a5, 5, 0},
		{"MLS negative result", 0xe0603291, 0xfb013012, 3, 7,
		 0, 5, 0xfffffff0, 5, 0},
		{"MLS wrapped product", 0xe0603291, 0xfb013012, 0xffffffff, 2,
		 0, 1, 3, 1, 0},
		{"MLS discarded high product", 0xe0603291, 0xfb013012, 0x80000000, 2,
		 0, 5, 5, 5, 0},
		{"UMAAL separate addends", 0xe0430291, 0xfbe10362, 0, 0,
		 5, 7, 12, 0, 0},
		{"UMAAL carry", 0xe0430291, 0xfbe10362, 1, 1,
		 0xffffffff, 0, 0, 1, 0},
		{"UMAAL addend carry", 0xe0430291, 0xfbe10362, 0, 0,
		 0xffffffff, 0xffffffff, 0xfffffffe, 1, 0},
		{"UMAAL largest product", 0xe0430291, 0xfbe10362, 0xffffffff, 0xffffffff,
		 0, 0, 1, 0xfffffffe, 0},
		{"UMAAL maximum result", 0xe0430291, 0xfbe10362, 0xffffffff, 0xffffffff,
		 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0},
		{"UMAAL unsigned source", 0xe0430291, 0xfbe10362, 0x80000000, 2,
		 0, 0, 0, 1, 0},
		{"UMAAL bit 62 product", 0xe0430291, 0xfbe10362, 0x80000000, 0x80000000,
		 1, 2, 3, 0x40000000, 0},
		{"UMAAL mixed carry", 0xe0430291, 0xfbe10362, 0xffffffff, 2,
		 1, 0, 0xffffffff, 1, 0},
		{"UMAAL signedness boundary", 0xe0430291, 0xfbe10362, 0x80000000, 0xffffffff,
		 0, 0, 0x80000000, 0x7fffffff, 0},
		{"UMAAL unsigned addends", 0xe0430291, 0xfbe10362, 0, 0xffffffff,
		 0x80000000, 0x80000000, 0, 1, 0}
	};
	const unsigned halfword_count = sizeof(halfword_cases) / sizeof(*halfword_cases);
	const unsigned case_count = halfword_count +
		(model == KIKI_CPU_ARMV7 ? sizeof(media_cases) / sizeof(*media_cases) : 0);
	fixture_t fixture;
	if (!fixture_open(&fixture, backend, model))
		goto done;
	uint8_t data_before[KIKI_CPU_PAGE_SIZE];
	memset(data_before, 0x5a, sizeof(data_before));
	memcpy(fixture.ram + KIKI_CPU_PAGE_SIZE, data_before, sizeof(data_before));
	for (unsigned thumb = 0; thumb < (model == KIKI_CPU_ARMV7 ? 2u : 1u); ++thumb) {
		for (unsigned c = 0; c < case_count; ++c) {
			const result_case_t *current = c < halfword_count ?
				&halfword_cases[c] : &media_cases[c - halfword_count];
			for (unsigned sticky = 0; sticky < 2; ++sticky) {
				unsigned before = failures;
				uint32_t instruction = thumb ? current->thumb : current->arm;
				if (thumb) instruction = (instruction << 16) | (instruction >> 16);
				emit32(fixture.ram, instruction);
				REQUIRE_OK(kiki_cpu_invalidate(fixture.cpu, fixture.code, 4));
				uint32_t expected[16];
				for (unsigned r = 0; r < 16; ++r)
					expected[r] = 0x12345678u ^ (r * 0x01010101u);
				expected[0] = current->initial0;
				expected[1] = current->x;
				expected[2] = current->y;
				expected[3] = current->initial3;
				expected[15] = (uint32_t)fixture.code;
				uint32_t status = 0xa0000010u | (sticky ? 0x08000000u : 0) |
					(thumb ? 0x20u : 0) | (model == KIKI_CPU_ARMV7 ? 0x00090000u : 0);
				/* Select the bank before seeding SP/LR; restore T after PC. */
				REQUIRE_OK(write_value(fixture.cpu, KIKI_CPU_STATUS, 0, status));
				for (unsigned r = 0; r < 16; ++r)
					REQUIRE_OK(write_value(fixture.cpu, KIKI_CPU_GPR, r, expected[r]));
				REQUIRE_OK(write_value(fixture.cpu, KIKI_CPU_STATUS, 0, status));
				REQUIRE_OK(execute(fixture.cpu, fixture.code | thumb, 4));
				expected[0] = current->result0;
				expected[3] = current->result3;
				expected[15] += 4;
				uint64_t actual = 0;
				for (unsigned r = 0; r < 16; ++r) {
					REQUIRE_OK(read_value(fixture.cpu, KIKI_CPU_GPR, r, &actual));
					CHECK(actual == expected[r]);
				}
				REQUIRE_OK(read_value(fixture.cpu, KIKI_CPU_STATUS, 0, &actual));
				CHECK(actual == (status | current->q));
				CHECK(!memcmp(fixture.ram + KIKI_CPU_PAGE_SIZE, data_before, sizeof(data_before)));
				if (before != failures)
					fprintf(stderr, "%s mode=%s sticky-Q=%u\n", current->name,
					        thumb ? "T32" : "A32", sticky);
			}
		}
	}
done:
	fixture_close(&fixture);
}

static void test_arm32_arithmetic(const kiki_cpu_backend_t *backend, kiki_cpu_model_t model)
{
	fixture_t fixture;
	if (!fixture_open(&fixture, backend, model))
		goto done;
	uint64_t value = 0;
	/* mov r0,#41; add r0,r0,#1; str r0,[r1]. */
	emit32(fixture.ram, UINT32_C(0xe3a00029));
	emit32(fixture.ram + 4, UINT32_C(0xe2800001));
	emit32(fixture.ram + 8, UINT32_C(0xe5810000));
	REQUIRE_OK(write_value(fixture.cpu, KIKI_CPU_GPR, 1, fixture.data));
	REQUIRE_OK(execute(fixture.cpu, fixture.code, 12));
	REQUIRE_OK(read_value(fixture.cpu, KIKI_CPU_GPR, 0, &value));
	CHECK(value == 42);
	CHECK(fixture.ram[KIKI_CPU_PAGE_SIZE] == 42);
	/* movs r0,#41; adds r0,#1; str r0,[r1] in Thumb-1. */
	const uint8_t thumb[] = { 0x29, 0x20, 0x01, 0x30, 0x08, 0x60 };
	memcpy(fixture.ram + 0x100, thumb, sizeof(thumb));
	REQUIRE_OK(execute(fixture.cpu, (fixture.code + 0x100) | 1u, sizeof(thumb)));
	REQUIRE_OK(read_value(fixture.cpu, KIKI_CPU_GPR, 0, &value));
	CHECK(value == 42);
	REQUIRE_OK(read_value(fixture.cpu, KIKI_CPU_STATUS, 0, &value));
	CHECK((value & 0x20u) != 0);
done:
	fixture_close(&fixture);
}

#endif
