/*
 * kernel/arch/x86_64/gdt_load.S - GDT/TSS load helpers
 */

.section .text

.global gdt_flush
.type gdt_flush, @function
gdt_flush:
    lgdt (%rdi)

    /* Reload data segment registers with kernel data selector (0x10). */
    mov $0x10, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %ss

    /* FS/GS left null for now (per-CPU GS base will be set later). */
    xor %ax, %ax
    mov %ax, %fs
    mov %ax, %gs

    /* Reload CS using a far return to the next instruction. */
    pushq $0x08
    leaq 1f(%rip), %rax
    pushq %rax
    lretq
1:
    ret
.size gdt_flush, . - gdt_flush

.global tss_flush
.type tss_flush, @function
tss_flush:
    ltr %di
    ret
.size tss_flush, . - tss_flush

.section .note.GNU-stack,"",@progbits
