/* ring3_asm.inc - 64-битные примитивы защиты от падений (guard_save/restore) и Ring 3 (iretq / syscall / sysretq).
 * Независимо от Win64/SysV ABI: параметры передаются через глобальные переменные, а диспетчер получает frame в RDI и RCX. */

.section .text
.code64

.global guard_save
guard_save:
    leaq guard_ctx_buf(%rip), %rax
    movq %rbx,  0(%rax)
    movq %rbp,  8(%rax)
    movq %rdi, 16(%rax)
    movq %rsi, 24(%rax)
    movq %r12, 32(%rax)
    movq %r13, 40(%rax)
    movq %r14, 48(%rax)
    movq %r15, 56(%rax)
    leaq 8(%rsp), %rdx
    movq %rdx, 64(%rax)       /* RSP вызывающего кода */
    movq (%rsp), %rdx
    movq %rdx, 72(%rax)       /* RIP возврата */
    xorl %eax, %eax
    ret

.global guard_restore
guard_restore:
    movw $0x10, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    movq $0x1000, %rax
    movq %rax, %cr3           /* гарантированно возвращаем PML4 ядра */
    leaq guard_ctx_buf(%rip), %rax
    movq  0(%rax), %rbx
    movq  8(%rax), %rbp
    movq 16(%rax), %rdi
    movq 24(%rax), %rsi
    movq 32(%rax), %r12
    movq 40(%rax), %r13
    movq 48(%rax), %r14
    movq 56(%rax), %r15
    movq 64(%rax), %rsp
    movq 72(%rax), %rdx
    movl $1, %eax
    jmp *%rdx

.global ring3_enter
ring3_enter:
    cli
    movq r3_enter_cr3(%rip), %rax
    movq %rax, %cr3
    movw $0x1B, %ax           /* User Data (DPL=3) */
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %fs
    movw %ax, %gs
    pushq $0x1B               /* SS (User Data) */
    pushq r3_enter_rsp(%rip)  /* User RSP */
    pushq $0x002              /* RFLAGS (IF=0: ядро работает без IRQ-таймера) */
    pushq $0x23               /* CS (User Code 64, DPL=3) */
    pushq r3_enter_rip(%rip)  /* User RIP */
    xorq %rax, %rax
    xorq %rbx, %rbx
    xorq %rcx, %rcx
    xorq %rdx, %rdx
    xorq %rsi, %rsi
    xorq %rdi, %rdi
    xorq %rbp, %rbp
    xorq %r8,  %r8
    xorq %r9,  %r9
    xorq %r10, %r10
    xorq %r11, %r11
    xorq %r12, %r12
    xorq %r13, %r13
    xorq %r14, %r14
    xorq %r15, %r15
    iretq

.global syscall_entry
syscall_entry:
    movq %rsp, r3_user_rsp(%rip)
    movq r3_kern_rsp(%rip), %rsp
    cld
    pushq %r11                /* +112: user RFLAGS */
    pushq %rcx                /* +104: user RIP */
    pushq %r15                /* +96 */
    pushq %r14                /* +88 */
    pushq %r13                /* +80 */
    pushq %r12                /* +72 */
    pushq %rbp                /* +64 */
    pushq %rbx                /* +56 */
    pushq %r9                 /* +48: arg6 */
    pushq %r8                 /* +40: arg5 */
    pushq %r10                /* +32: arg4 */
    pushq %rdx                /* +24: arg3 */
    pushq %rsi                /* +16: arg2 */
    pushq %rdi                /* +8 : arg1 */
    pushq %rax                /* +0 : syscall number */

    movq %rsp, %rdi           /* SysV arg1 */
    movq %rsp, %rcx           /* Win64 arg1 */
    movq %rsp, %rbx           /* сохраняем фрейм (callee-saved) */
    andq $-16, %rsp
    subq $32, %rsp            /* Win64 shadow space */
    call syscall_dispatch
    movq %rbx, %rsp
    movq %rax, 0(%rsp)        /* возвращаем результат в RAX */

    popq %rax
    popq %rdi
    popq %rsi
    popq %rdx
    popq %r10
    popq %r8
    popq %r9
    popq %rbx
    popq %rbp
    popq %r12
    popq %r13
    popq %r14
    popq %r15
    popq %rcx
    popq %r11
    movq r3_user_rsp(%rip), %rsp
    sysretq

.section .bss
.align 16
.global guard_ctx_buf
guard_ctx_buf: .skip 80
.global r3_enter_cr3
r3_enter_cr3:  .skip 8
.global r3_enter_rip
r3_enter_rip:  .skip 8
.global r3_enter_rsp
r3_enter_rsp:  .skip 8
.global r3_user_rsp
r3_user_rsp:   .skip 8
.global r3_kern_rsp
r3_kern_rsp:   .skip 8
