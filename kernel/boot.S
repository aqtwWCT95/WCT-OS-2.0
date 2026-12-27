/* WCT-OS native kernel bootstrap: Multiboot2 -> long mode
   No firmware services are used after this point. */
.set MB2_MAGIC, 0xE85250D6
.set MB2_ARCH,  0
.section .multiboot2, "a"
.align 8
mb2_start:
    .long MB2_MAGIC
    .long MB2_ARCH
    .long mb2_end - mb2_start
    .long -(MB2_MAGIC + MB2_ARCH + (mb2_end - mb2_start))
    .align 8
    .word 5, 0
    .long 20
    .long 1920, 1080, 32
    .align 8
    .word 0, 0
    .long 8
mb2_end:

.section .text
.code32
.global _start
_start:
    cli
    movl %eax, mb_magic
    movl %ebx, mb_info
    movl $stack_top32, %esp

    /* zero page tables */
    movl $pml4, %edi
    xorl %eax, %eax
    movl $(4096*6/4), %ecx
    rep stosl

    /* pml4[0] -> pdpt */
    movl $pml4, %edi
    movl $pdpt, %eax
    orl $0x03, %eax
    movl %eax, 0(%edi)

    /* pdpt[0..3] -> pd0..pd3 */
    movl $pdpt, %edi
    movl $pd0, %eax
    orl $0x03, %eax
    movl %eax, 0(%edi)
    movl $pd1, %eax
    orl $0x03, %eax
    movl %eax, 8(%edi)
    movl $pd2, %eax
    orl $0x03, %eax
    movl %eax, 16(%edi)
    movl $pd3, %eax
    orl $0x03, %eax
    movl %eax, 24(%edi)

    /* 2048 x 2MB identity pages = 4GB */
    xorl %ebx, %ebx
    movl $pd0, %edi
1:
    xorl %ecx, %ecx
2:
    movl %ebx, %eax
    shll $30, %eax
    movl %ecx, %edx
    shll $21, %edx
    addl %edx, %eax
    orl $0x87, %eax       /* P|RW|PS */
    movl %eax, (%edi, %ecx, 8)
    incl %ecx
    cmpl $512, %ecx
    jb 2b
    addl $4096, %edi
    incl %ebx
    cmpl $4, %ebx
    jb 1b

    movl $pml4, %eax
    movl %eax, %cr3

    movl %cr4, %eax
    orl $0x20, %eax       /* PAE */
    movl %eax, %cr4

    movl $0xC0000080, %ecx
    rdmsr
    orl $0x101, %eax      /* EFER.LME | EFER.SCE */
    wrmsr

    movl %cr0, %eax
    orl $0x80010000, %eax /* PG | PE */
    movl %eax, %cr0

    lgdt gdt64_desc
    ljmp $0x08, $long_entry

.code64
long_entry:
    movw $0x10, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    xorw %ax, %ax
    movw %ax, %fs
    movw %ax, %gs

    movl mb_magic(%rip), %ecx
    movl mb_info(%rip), %edx
    movq $stack_top64, %rsp
    cmpq $0x36d76289, %rcx
    je 3f
    movq $mb_bad, %rcx
    call kernel_main
    cli
    hlt
3:
    call kernel_main
4:
    cli
    hlt
    jmp 4b

/* ---------------------------------------------------------------- */
/* void lx_enter(void *entry, void *user_stack)                      */
/* Windows x64 ABI: rcx = entry, rdx = user stack top                */
.global lx_enter
lx_enter:
    pushq %rbx
    pushq %rbp
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    movq %rsp, lx_kernel_rsp(%rip)
    movq %rdx, %rsp
    xorq %rbp, %rbp
    jmpq *%rcx

/* exit trampoline: eax = exit code, stack back to lx_enter frame */
.global lx_exit_trampoline
lx_exit_trampoline:
    movl %ecx, %eax
    movl %eax, lx_exit_code(%rip)
    movq lx_kernel_rsp(%rip), %rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbp
    popq %rbx
    ret

/* cooperative coroutine context switch (used by the WCT window manager)
   void wct_ctx_switch(void **old_sp, void *new_sp)  -- Win64 ABI: rcx, rdx */
.global wct_ctx_switch
wct_ctx_switch:
    pushq %rbp
    pushq %rbx
    pushq %rdi
    pushq %rsi
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    movq %rsp, (%rcx)
    movq %rdx, %rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rsi
    popq %rdi
    popq %rbx
    popq %rbp
    ret

/* syscall entry: rax = nr, rdi,rsi,rdx,r10,r8,r9 = args
   Linux ABI: only rax (return), rcx and r11 (clobbered by syscall insn) may change;
   every other user register is preserved across the call. */
.global lx_syscall_entry
lx_syscall_entry:
    movq %rsp, lx_user_rsp(%rip)
    movq lx_kstack_top(%rip), %rsp
    pushq %rbx
    pushq %rbp
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    pushq %rdi
    pushq %rsi
    pushq %rdx
    pushq %r10
    pushq %r8
    pushq %r9
    pushq %rcx            /* return rip */
    pushq %r11            /* rflags */
    /* Win64 call frame: shadow[0..31], arg4 [32], arg5 [40], arg6 [48] */
    subq $64, %rsp
    movq %rax, %rcx       /* nr */
    movq 96(%rsp), %rax   /* a4 (r10) */
    movq %rax, 32(%rsp)
    movq 88(%rsp), %rax   /* a5 (r8) */
    movq %rax, 40(%rsp)
    movq 80(%rsp), %rax   /* a6 (r9) */
    movq %rax, 48(%rsp)
    movq 120(%rsp), %rdx  /* a1 (rdi) */
    movq 112(%rsp), %r8   /* a2 (rsi) */
    movq 104(%rsp), %r9   /* a3 (rdx) */
    call lx_syscall
    addq $64, %rsp
    popq %r11
    popq %rcx
    popq %r9
    popq %r8
    popq %r10
    popq %rdx
    popq %rsi
    popq %rdi
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbp
    popq %rbx
    andq $-513, %r11      /* keep IF=0: kernel polls the keyboard */
    pushq %r11
    popfq
    pushq %rax
    pushq %rcx
    subq $32, %rsp
    call lx_dbg_print
    addq $32, %rsp
    popq %rcx
    popq %rax
    movq lx_user_rsp(%rip), %rsp
    jmpq *%rcx

.section .rodata
mb_bad: .asciz "bad multiboot2 magic"
gdt64:
    .quad 0
    .quad 0x00AF9A000000FFFF  /* 0x08 code64 */
    .quad 0x00CF92000000FFFF  /* 0x10 data */
gdt64_desc:
    .word gdt64_desc - gdt64 - 1
    .long gdt64

.section .bss
.align 16
stack64:
    .skip 262144
stack_top64:
stack32:
    .skip 16384
stack_top32:
.section .data
.globl mb_magic, mb_info
mb_magic: .long 0
mb_info:  .long 0
.align 4096
.globl pml4
pml4: .skip 4096
pdpt: .skip 4096
pd0:  .skip 4096
pd1:  .skip 4096
pd2:  .skip 4096
pd3:  .skip 4096