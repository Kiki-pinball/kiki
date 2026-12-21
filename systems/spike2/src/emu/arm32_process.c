#include "emu/arm32_process_cpu.h"

#include "loader/elf.h"

#include <stddef.h>
#include <string.h>

#define ARM32_MAX_VECTOR_ITEMS 63
#define ARM32_VECTOR_BUFFER_SIZE 2048
#define ARM32_CORTEX_A9_HWCAP 0x0008b8d7u
/* ARMv5TE (ARM926EJ-S) Linux process capabilities: SWP,
 * half-word loads, Thumb, fast multiply, and the DSP (E) extension. Notably NO
 * VFP (0x40) or NEON — the CPU has no FPU and the binaries are soft-float, so this
 * keeps glibc off VFP ifunc paths. */
#define ARM32_ARMV5TE_HWCAP 0x00000097u

static uint32_t supported_hwcap(const kiki_cpu_t *cpu, uint32_t requested)
{
	static const struct { uint64_t feature; uint32_t hwcap; } mapping[] = {
		{KIKI_CPU_FEATURE_ARM_SWP,       1u << 0},
		{KIKI_CPU_FEATURE_ARM_HALF,      1u << 1},
		{KIKI_CPU_FEATURE_ARM_THUMB,     1u << 2},
		{KIKI_CPU_FEATURE_ARM_FAST_MULT, 1u << 4},
		{KIKI_CPU_FEATURE_ARM_VFP,       1u << 6},
		{KIKI_CPU_FEATURE_ARM_EDSP,      1u << 7},
		{KIKI_CPU_FEATURE_ARM_THUMBEE,   1u << 11},
		{KIKI_CPU_FEATURE_ARM_NEON,      1u << 12},
		{KIKI_CPU_FEATURE_ARM_VFPV3,     1u << 13},
		{KIKI_CPU_FEATURE_ARM_TLS,       1u << 15},
		{KIKI_CPU_FEATURE_ARM_VFPD32,    1u << 19}
	};
	uint64_t features = kiki_cpu_features(cpu);
	uint32_t supported = 0;
	for (size_t i = 0; i < sizeof(mapping) / sizeof(mapping[0]); i++)
		if (features & mapping[i].feature)
			supported |= mapping[i].hwcap;
	return requested & supported;
}

static int push_bytes(guest_mem_t *stack, uint32_t *cursor,
	                  const void *data, size_t length, uint32_t *address)
{
	if (length > *cursor || (uint64_t)*cursor - length < stack->base)
		return -1;
	*cursor -= (uint32_t)length;
	void *destination = guest_to_host(stack, *cursor);
	if (!destination || (uint64_t)*cursor + length > stack->base + stack->size)
		return -1;
	memcpy(destination, data, length);
	if (address)
		*address = *cursor;
	return 0;
}

static int push_string(guest_mem_t *stack, uint32_t *cursor,
	                   const char *text, uint32_t *address)
{
	return push_bytes(stack, cursor, text, strlen(text) + 1, address);
}

static void put_word(uint8_t *buffer, size_t *offset, uint32_t value)
{
	memcpy(buffer + *offset, &value, sizeof(value));
	*offset += sizeof(value);
}

static int setup_stack_impl(
	kiki_cpu_t *cpu,
	guest_mem_t *stack,
	const elf32_image_t *main_image,
	const elf32_image_t *interpreter,
	const char *exec_path,
	int argc,
	const char *const *argv,
	const char *const *envp,
	const char *at_platform_string,
	uint32_t at_hwcap,
	arm32_process_start_t *start,
	const char **error)
{
#define FAIL(message) do { if (error) *error = message; return -1; } while (0)
	if (!cpu || !stack || !stack->host || !main_image || !start || argc < 0)
		FAIL("invalid ARM32 process arguments");
	if (stack->base > UINT32_MAX || stack->size > UINT32_MAX ||
	    stack->base + stack->size > UINT32_MAX)
		FAIL("ARM32 stack is outside the 32-bit address space");
	if (argc > ARM32_MAX_VECTOR_ITEMS)
		FAIL("too many ARM32 argv entries");

	int environment_count = 0;
	if (envp) {
		while (envp[environment_count]) {
			if (++environment_count > ARM32_MAX_VECTOR_ITEMS)
				FAIL("too many ARM32 environment entries");
		}
	}

	uint32_t cursor = (uint32_t)(stack->base + stack->size);
	cursor &= ~15u;
	uint32_t argument_addresses[ARM32_MAX_VECTOR_ITEMS];
	uint32_t environment_addresses[ARM32_MAX_VECTOR_ITEMS];
	for (int index = 0; index < argc; index++) {
		if (!argv || !argv[index] ||
		    push_string(stack, &cursor, argv[index], &argument_addresses[index]) != 0)
			FAIL("ARM32 argv does not fit the stack");
	}
	for (int index = 0; index < environment_count; index++) {
		if (push_string(stack, &cursor, envp[index], &environment_addresses[index]) != 0)
			FAIL("ARM32 environment does not fit the stack");
	}

	static const uint8_t random_bytes[16] = {
		0x9e, 0x37, 0x79, 0xb9, 0x7f, 0x4a, 0x7c, 0x15,
		0xf3, 0x9c, 0xc0, 0x60, 0x5c, 0xed, 0xc8, 0x34,
	};
	uint32_t at_random = 0;
	uint32_t at_platform = 0;
	uint32_t at_execfn = 0;
	const char *effective_exec_path = exec_path ? exec_path :
		(argc > 0 && argv ? argv[0] : "game");
	if (push_bytes(stack, &cursor, random_bytes, sizeof(random_bytes), &at_random) != 0 ||
	    push_string(stack, &cursor, at_platform_string, &at_platform) != 0 ||
	    push_string(stack, &cursor, effective_exec_path, &at_execfn) != 0)
		FAIL("ARM32 auxiliary data does not fit the stack");
	cursor &= ~15u;

	uint32_t auxiliary[64];
	int auxiliary_count = 0;
#define AUX(type, value) do { \
	auxiliary[auxiliary_count++] = (uint32_t)(type); \
	auxiliary[auxiliary_count++] = (uint32_t)(value); \
} while (0)
	AUX(AT_PHDR, main_image->phdr_addr);
	AUX(AT_PHENT, main_image->phent);
	AUX(AT_PHNUM, main_image->phnum);
	AUX(AT_PAGESZ, ARM32_PROCESS_PAGE_SIZE);
	AUX(AT_BASE, interpreter ? interpreter->load_bias : 0);
	AUX(AT_FLAGS, 0);
	AUX(AT_ENTRY, main_image->entry);
	AUX(AT_UID, 0);
	AUX(AT_EUID, 0);
	AUX(AT_GID, 0);
	AUX(AT_EGID, 0);
	AUX(AT_SECURE, 0);
	AUX(AT_CLKTCK, 100);
	/* Retain the profile's established mask, filtered by the backend's
	 * complete guest-advertisable groups, not by its current FP enable bit. */
	AUX(AT_HWCAP, supported_hwcap(cpu, at_hwcap));
	AUX(AT_HWCAP2, 0);
	AUX(AT_RANDOM, at_random);
	AUX(AT_PLATFORM, at_platform);
	AUX(AT_EXECFN, at_execfn);
	AUX(AT_NULL, 0);
#undef AUX

	size_t vector_bytes = sizeof(uint32_t) +
		(size_t)(argc + 1) * sizeof(uint32_t) +
		(size_t)(environment_count + 1) * sizeof(uint32_t) +
		(size_t)auxiliary_count * sizeof(uint32_t);
	if (vector_bytes > ARM32_VECTOR_BUFFER_SIZE || vector_bytes > cursor)
		FAIL("ARM32 initial vector is too large");
	uint32_t sp = (cursor - (uint32_t)vector_bytes) & ~15u;
	uint8_t vector[ARM32_VECTOR_BUFFER_SIZE];
	memset(vector, 0, sizeof(vector));
	size_t offset = 0;
	put_word(vector, &offset, (uint32_t)argc);
	for (int index = 0; index < argc; index++)
		put_word(vector, &offset, argument_addresses[index]);
	put_word(vector, &offset, 0);
	for (int index = 0; index < environment_count; index++)
		put_word(vector, &offset, environment_addresses[index]);
	put_word(vector, &offset, 0);
	for (int index = 0; index < auxiliary_count; index++)
		put_word(vector, &offset, auxiliary[index]);
	void *vector_destination = guest_to_host(stack, sp);
	if (!vector_destination || (uint64_t)sp + offset > stack->base + stack->size)
		FAIL("ARM32 initial vector does not fit the stack");
	memcpy(vector_destination, vector, offset);

	uint32_t entry = interpreter ? interpreter->entry : main_image->entry;
	uint32_t pc = entry & ~1u;
	uint32_t cpsr = 0;
	if (kiki_cpu_read_register(cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0},
	        &cpsr, sizeof(cpsr)) != KIKI_CPU_OK)
		FAIL("cannot read ARM CPSR");
	/* Linux enters ELF userspace in unprivileged user mode. Preserve condition
	 * flags, select mode 0x10, and follow bit zero of the entry for Thumb. */
	cpsr = (cpsr & ~0x3fu) | 0x10u | ((entry & 1u) ? 0x20u : 0u);
	uint32_t zero = 0;
	/* Select the banked user register set before writing SP. Writing SP first
	 * would initialize the emulator's default privileged SP and leave USR SP=0. */
	if (kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0},
	        &cpsr, sizeof(cpsr)) != KIKI_CPU_OK ||
	    kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 0},
	        &zero, sizeof(zero)) != KIKI_CPU_OK ||
	    kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 1},
	        &zero, sizeof(zero)) != KIKI_CPU_OK ||
	    kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_GPR, 2},
	        &zero, sizeof(zero)) != KIKI_CPU_OK ||
	    kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_SP, 0},
	        &sp, sizeof(sp)) != KIKI_CPU_OK ||
	    kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_PC, 0},
	        &pc, sizeof(pc)) != KIKI_CPU_OK)
		FAIL("cannot initialize ARM entry registers");
	/* Native PC writes may change T. Restore the requested execution state
	 * after PC, while keeping the user-bank selection above ahead of SP. */
	if (kiki_cpu_write_register(cpu, (kiki_cpu_register_t){KIKI_CPU_STATUS, 0},
	        &cpsr, sizeof(cpsr)) != KIKI_CPU_OK)
		FAIL("cannot initialize ARM entry execution state");

	memset(start, 0, sizeof(*start));
	start->sp = sp;
	start->pc = pc;
	start->cpsr = cpsr;
	start->at_random = at_random;
	start->at_platform = at_platform;
	start->at_execfn = at_execfn;
	if (error) *error = NULL;
	return 0;
#undef FAIL
}

int arm32_process_setup_stack_cpu(
	kiki_cpu_t *cpu,
	guest_mem_t *stack,
	const elf32_image_t *main_image,
	const elf32_image_t *interpreter,
	const char *exec_path,
	int argc,
	const char *const *argv,
	const char *const *envp,
	arm32_process_start_t *start,
	const char **error)
{
	if (!cpu || kiki_cpu_model(cpu) != KIKI_CPU_ARMV7) {
		if (error) *error = "invalid ARM32 process CPU model";
		return -1;
	}
	return setup_stack_impl(cpu, stack, main_image, interpreter, exec_path,
		argc, argv, envp, "v7l", ARM32_CORTEX_A9_HWCAP, start, error);
}

int arm32_process_setup_stack_armv5_cpu(
	kiki_cpu_t *cpu,
	guest_mem_t *stack,
	const elf32_image_t *main_image,
	const elf32_image_t *interpreter,
	const char *exec_path,
	int argc,
	const char *const *argv,
	const char *const *envp,
	arm32_process_start_t *start,
	const char **error)
{
	if (!cpu || kiki_cpu_model(cpu) != KIKI_CPU_ARMV5TE) {
		if (error) *error = "invalid ARM32 process CPU model";
		return -1;
	}
	return setup_stack_impl(cpu, stack, main_image, interpreter, exec_path,
		argc, argv, envp, "v5l", ARM32_ARMV5TE_HWCAP, start, error);
}
