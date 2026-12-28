.section .text
.code64
.global _start
_start:
    movl $2, %eax          /* getpid */
    int $0x80
    movl %eax, %r12d
    leaq r3msg(%rip), %rdi
    movl $19, %esi
    movl $1, %eax          /* write serial */
    int $0x80
    xorl %r13d, %r13d
1:
    incl %r13d
    cmpl $200000000, %r13d
    jb 1b
    xorl %edi, %edi
    xorl %eax, %eax        /* exit */
    int $0x80
2:  jmp 2b
r3msg: .ascii "Hello from RING 3!\n"

