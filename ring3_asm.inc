/* ring3_asm.inc - 64-битные примитивы CrashGuard, Ring 3 (iretq / syscall) и PIT IRQ0 вытеснения (CravgOS 0.17.0).
 * Единый формат r3_trap_frame (20 qwords = 160 байт):
 *   +0:rax +8:rbx +16:rcx +24:rdx +32:rsi +40:rdi +48:rbp
 *   +56:r8 +64:r9 +72:r10 +80:r11 +88:r12 +96:r13 +104:r14 +112:r15
 *   +120:rip +128:cs +136:rflags +144:rsp +152:ss
 * При каждом входе в ядро (syscall или IRQ0) CR3 переключается на 0x1000 (ядерный identity-map),
 * поэтому код ядра не пересекается с любыми пользовательскими адресами (0x400000..0x7FFFFFFFFFFF). */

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
    cli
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
    xorw %ax, %ax
    movw %ax, %fs             /* сбрасываем селектор FS/GS, затем выставляем IA32_FS_BASE из r3_enter_fs */
    movw %ax, %gs
    movl $0xC0000100, %ecx
    movl r3_enter_fs(%rip), %eax
    movl r3_enter_fs+4(%rip), %edx
    wrmsr
    movq r3_kern_rsp(%rip), %rsp
    pushq $0x1B               /* +152: ss (User Data, DPL=3) */
    pushq r3_enter_rsp(%rip)  /* +144: rsp */
    pushq $0x202              /* +136: rflags (IF=1: вытесняющая многозадачность по PIT IRQ0!) */
    pushq $0x23               /* +128: cs (User Code 64, DPL=3) */
    pushq r3_enter_rip(%rip)  /* +120: rip */
    /* 15 нулевых регистров общего назначения (r15..rax) */
    xorq %rax, %rax
    pushq %rax                /* r15 */
    pushq %rax                /* r14 */
    pushq %rax                /* r13 */
    pushq %rax                /* r12 */
    pushq %rax                /* r11 */
    pushq %rax                /* r10 */
    pushq %rax                /* r9 */
    pushq %rax                /* r8 */
    pushq %rax                /* rbp */
    pushq %rax                /* rdi */
    pushq %rax                /* rsi */
    pushq %rax                /* rdx */
    pushq %rax                /* rcx */
    pushq %rax                /* rbx */
    pushq %rax                /* rax */
    movq r3_enter_cr3(%rip), %rax
    movq %rax, r3_cur_cr3(%rip)
    jmp r3_iret_from_frame

.global syscall_entry
syscall_entry:
    /* IA32_FMASK сбросил IF=0. %rcx = user RIP, %r11 = user RFLAGS. */
    movq %rsp, r3_user_rsp(%rip)
    movq r3_kern_rsp(%rip), %rsp
    cld
    pushq $0x1B               /* +152: ss */
    pushq r3_user_rsp(%rip)   /* +144: rsp */
    orq   $0x202, %r11        /* гарантируем IF=1 в Ring 3 */
    pushq %r11                /* +136: rflags */
    pushq $0x23               /* +128: cs */
    pushq %rcx                /* +120: rip */
    pushq %r15                /* +112 */
    pushq %r14                /* +104 */
    pushq %r13                /* +96 */
    pushq %r12                /* +88 */
    pushq %r11                /* +80 */
    pushq %r10                /* +72 */
    pushq %r9                 /* +64 */
    pushq %r8                 /* +56 */
    pushq %rbp                /* +48 */
    pushq %rdi                /* +40 */
    pushq %rsi                /* +32 */
    pushq %rdx                /* +24 */
    pushq %rcx                /* +16 */
    pushq %rbx                /* +8 */
    pushq %rax                /* +0 */

    movw $0x10, %ax
    movw %ax, %ds
    movw %ax, %es
    movq $0x1000, %rax
    movq %rax, %cr3           /* ядерный PML4 (0..4 GiB identity map) */

    movq %rsp, %rdi           /* SysV arg1 = struct r3_trap_frame * */
    movq %rsp, %rcx           /* Win64 arg1 = struct r3_trap_frame * */
    movq %rsp, %rbx           /* callee-saved */
    andq $-16, %rsp
    subq $32, %rsp            /* Win64 shadow space */
    call r3_on_syscall
    movq %rbx, %rsp
    jmp r3_iret_from_frame

.global irq0_entry
irq0_entry:
    /* Аппаратный PIT IRQ0 (вектор 0x20): CPU уже положил [rip, cs, rflags, rsp, ss] на стек */
    testq $3, 8(%rsp)         /* проверяем DPL сохранённого CS: 3 = прервали Ring 3 */
    jz irq0_from_kernel
    cld
    pushq %r15                /* +112 */
    pushq %r14                /* +104 */
    pushq %r13                /* +96 */
    pushq %r12                /* +88 */
    pushq %r11                /* +80 */
    pushq %r10                /* +72 */
    pushq %r9                 /* +64 */
    pushq %r8                 /* +56 */
    pushq %rbp                /* +48 */
    pushq %rdi                /* +40 */
    pushq %rsi                /* +32 */
    pushq %rdx                /* +24 */
    pushq %rcx                /* +16 */
    pushq %rbx                /* +8 */
    pushq %rax                /* +0 */

    movw $0x10, %ax
    movw %ax, %ds
    movw %ax, %es
    movq $0x1000, %rax
    movq %rax, %cr3

    movq %rsp, %rdi
    movq %rsp, %rcx
    movq %rsp, %rbx
    andq $-16, %rsp
    subq $32, %rsp
    call r3_on_timer_irq
    movq %rbx, %rsp
    jmp r3_iret_from_frame

irq0_from_kernel:
    pushq %rax
    movb $0x20, %al
    outb %al, $0x20
    popq %rax
    iretq

.global irq_spurious_entry
irq_spurious_entry:
    iretq

r3_iret_from_frame:
    /* %rsp -> struct r3_trap_frame. НЕ трогаем %fs/%gs чтобы сохранить IA32_FS_BASE! */
    movq r3_cur_cr3(%rip), %rax
    movq %rax, %cr3
    movw $0x1B, %ax
    movw %ax, %ds
    movw %ax, %es
    popq %rax
    popq %rbx
    popq %rcx
    popq %rdx
    popq %rsi
    popq %rdi
    popq %rbp
    popq %r8
    popq %r9
    popq %r10
    popq %r11
    popq %r12
    popq %r13
    popq %r14
    popq %r15
    iretq

.section .bss
.align 16
.global guard_ctx_buf
guard_ctx_buf: .skip 80
.global r3_enter_cr3
r3_enter_cr3:  .skip 8
.global r3_cur_cr3
r3_cur_cr3:    .skip 8
.global r3_enter_rip
r3_enter_rip:  .skip 8
.global r3_enter_rsp
r3_enter_rsp:  .skip 8
.global r3_enter_fs
r3_enter_fs:   .skip 8
.global r3_user_rsp
r3_user_rsp:   .skip 8
.global r3_kern_rsp
r3_kern_rsp:   .skip 8
