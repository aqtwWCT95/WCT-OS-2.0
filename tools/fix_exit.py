# -*- coding: utf-8 -*-
import io
r = r"H:\wctos\wctos-multicolor-lcs"
b = io.open(r + r"\kernel\boot.S", encoding="utf-8").read()
old = '''.global lx_exit_trampoline
lx_exit_trampoline:
    movl %eax, lx_exit_code(%rip)
    movq lx_kernel_rsp(%rip), %rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbp
    popq %rbx
    ret'''
new = '''.global lx_exit_trampoline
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
    ret'''
assert old in b
b = b.replace(old, new)
io.open(r + r"\kernel\boot.S", "w", encoding="utf-8", newline="\n").write(b)

h = io.open(r + r"\kernel\lxabi.h", encoding="utf-8").read()
old = "    case 231: case 60: return a1 & 0xff; /* exit / exit_group -> caller trampoline */"
new = "    case 231: case 60: ((void (*)(int))lx_exit_trampoline)((int)(a1 & 0xff)); return 0; /* exit / exit_group */"
assert old in h
h = h.replace(old, new)
io.open(r + r"\kernel\lxabi.h", "w", encoding="utf-8", newline="\n").write(h)
print("patched exit")