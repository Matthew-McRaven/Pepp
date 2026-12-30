# Writes a message to stdout, then exits with the number of bytes written, using Linux system calls.
.globl _start
.text
_start: li a0, 1
lui a1, %hi(message)
addi a1, a1, %lo(message)
li a2, 8
li a7, 64 # write
ecall
lui t0, %hi(status)
sw a0, %lo(status)(t0)
lw a0, %lo(status)(t0)
li a7, 94 # exit_group
ecall
.section ".rodata", "a"
message: .ascii "goodbye\n"
.data
.word 1
.bss
status: .zero 4
