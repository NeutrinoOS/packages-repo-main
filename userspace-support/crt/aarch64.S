.section .text
.global _start
.type _start, %function
_start:
    mov x29, xzr
    bl main
1:
    mov x8, #3 // SystemCall::Exit; x0 carries the result.
    svc #0
    b 1b
.size _start, . - _start
.section .note.GNU-stack,"",%progbits
