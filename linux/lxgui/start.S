/* Minimal Linux x86-64 entry for the WCT built-in GUI demo (Win64 C ABI internally). */
.section .text
.globl _start
_start:
    xorq %rbp, %rbp
    andq $-16, %rsp
    subq $32, %rsp
    call gui_main
    movl $231, %eax
    xorl %edi, %edi
    syscall
1:  jmp 1b

/* long lx_syscall6(n,a1,a2,a3,a4,a5,a6) using the Linux SYSCALL instruction.
   Win64 args: rcx,rdx,r8,r9,[rsp+40],[rsp+48],[rsp+56]. Preserves Win64 callee-saved rdi/rsi. */
.globl lx_syscall6
lx_syscall6:
    pushq %rdi
    pushq %rsi
    movq %rcx, %rax
    movq %rdx, %rdi
    movq %r8,  %rsi
    movq %r9,  %rdx
    movq 56(%rsp), %r10
    movq 64(%rsp), %r8
    movq 72(%rsp), %r9
    syscall
    popq %rsi
    popq %rdi
    ret
