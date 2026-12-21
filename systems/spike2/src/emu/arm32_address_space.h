#ifndef KIKI_EMU_ARM32_ADDRESS_SPACE_H
#define KIKI_EMU_ARM32_ADDRESS_SPACE_H

/* The host implements the kernel outside guest memory. There is no need to
 * reserve the upper 1 GiB for an in-guest Linux kernel. Keep the ABI's kuser
 * helper page (and the syscall-error range above it) out of ordinary mappings,
 * with the main stack immediately below it and the mmap arena below the stack.
 * This layout is shared by both CPU backends for ARM32 Linux processes. */
#define ARM32_KUSER_PAGE_BASE 0xffff0000u
#define ARM32_PROCESS_STACK_SIZE 0x01000000u
#define ARM32_PROCESS_STACK_BASE (ARM32_KUSER_PAGE_BASE - ARM32_PROCESS_STACK_SIZE)

#endif
