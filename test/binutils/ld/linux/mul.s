.globl _start
.text
_start: .word 0x02b50533 # mul a0, a0, a1
li a0, 0
li a7, 94 # exit_group
ecall
