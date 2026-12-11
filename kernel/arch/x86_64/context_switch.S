/*
 * kernel/arch/x86_64/context_switch.S - minimal context switch
 *
 * void context_switch(uint64_t *old_rsp, uint64_t new_rsp)
 *   rdi = pointer to save location for old RSP
 *   rsi = new RSP value to load
 *
 * Saves callee-saved registers on the current stack, swaps stacks, restores
 * callee-saved registers from the new stack, and returns.
 */

.section .text
.global context_switch
.type context_switch, @function
context_switch:
    pushq %rbp
    pushq %rbx
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15

    mov %rsp, (%rdi)    /* save old RSP */
    mov %rsi, %rsp      /* load new RSP */

    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbx
    popq %rbp
    ret
.size context_switch, . - context_switch

.section .note.GNU-stack,"",@progbits
