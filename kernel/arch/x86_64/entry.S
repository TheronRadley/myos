/*
 * kernel/arch/x86_64/entry.S - kernel entry point
 *
 * Limine enters the kernel in 64-bit long mode with paging enabled.
 * The bootloader provides a stack, but we switch to our own so the size and
 * location are known.
 *
 * Entry state (per Limine protocol, simplified):
 *   - Long mode, interrupts disabled (we must not assume otherwise)
 *   - Paging enabled, higher-half mapping available
 *   - RSP = bootloader-provided 64-byte aligned stack
 *   - RIP = kernel entry point
 *
 * We keep this stub minimal and jump into C as soon as possible.
 */

.section .bss
.align 16
.global boot_stack_bottom
boot_stack_bottom:
    .skip 16384          /* 16 KiB initial kernel stack */
.global boot_stack_top
boot_stack_top:

.section .text
.global _start
.type _start, @function
_start:
    /* Disable interrupts until we have a valid IDT. */
    cli

    /* Load our own stack. System V ABI expects RSP % 16 == 8 at function
     * entry (after 'call' pushes return address). We set RSP to 16-byte
     * aligned top, then 'call' will make it 8-mod-16 inside kmain. */
    lea boot_stack_top(%rip), %rsp
    xor %rbp, %rbp          /* Clear frame pointer for clean stack traces */

    /* Clear direction flag (ABI expectation). */
    cld

    /* Pass no arguments; boot info is gathered via Limine requests in C. */
    call kmain

    /* kmain should never return. If it does, halt the CPU. */
.Lhang:
    cli
    hlt
    jmp .Lhang

.size _start, . - _start

/* Mark stack as non-executable (suppresses linker warning). */
.section .note.GNU-stack,"",@progbits
