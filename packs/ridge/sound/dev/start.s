.section .text.start
.global _start
_start:
    SP.H = stack_top; SP.L = stack_top;
    FP = SP;
    SP += -12;
    P0.H = _run; P0.L = _run;
    JUMP (P0);
.section .bss
.balign 8
    .space 65536
stack_top:
    .space 16
