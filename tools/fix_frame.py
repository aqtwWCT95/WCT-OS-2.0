# -*- coding: utf-8 -*-
import io
p = r"H:\wctos\wctos-multicolor-lcs\kernel\boot.S"
s = io.open(p, encoding="utf-8").read()
old = '''    movq %rax, %rcx       /* nr */
    movq 16(%rsp), %rdx   /* a1 */
    movq 24(%rsp), %r8    /* a2 */
    movq 32(%rsp), %r9    /* a3 */
    subq $32, %rsp
    movq 32+40(%rsp), %rax
    movq %rax, 32(%rsp)   /* a4 */
    movq 32+48(%rsp), %rax
    movq %rax, 40(%rsp)   /* a5 */
    movq 32+56(%rsp), %rax
    movq %rax, 48(%rsp)   /* a6 */
    call lx_syscall'''
new = '''    movq %rax, %rcx       /* nr */
    movq 40(%rsp), %rdx   /* a1 (rdi) */
    movq 32(%rsp), %r8    /* a2 (rsi) */
    movq 24(%rsp), %r9    /* a3 (rdx) */
    subq $32, %rsp
    movq 32(%rsp), %r10   /* a6 (r9) */
    movq 48(%rsp), %rax   /* a4 (r10) */
    movq %rax, 32(%rsp)
    movq %r10, 48(%rsp)
    movq 40(%rsp), %rax   /* a5 (r8) stays at 40 */
    movq %rax, 40(%rsp)
    call lx_syscall'''
assert old in s
s = s.replace(old, new)
io.open(p, "w", encoding="utf-8", newline="\n").write(s)
print("syscall frame fixed")