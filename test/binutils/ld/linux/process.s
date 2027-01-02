# Run with two arguments. Exits with 0, or with the number of the first failing check.
.globl _start
.text
_start: li s0, 1 # sp is a multiple of 16.
andi t0, sp, 15
bne t0, zero, exit

li s0, 2 # sp points to argc, then argv and its null terminator.
lw t0, 0(sp)
li t1, 3
bne t0, t1, exit
lw t0, 12(sp)
beq t0, zero, exit
lw t0, 16(sp)
bne t0, zero, exit

li s0, 3 # AT_PHDR, in the auxiliary vector after the environment, points to a PT_LOAD program header.
addi t0, sp, 20
environment: lw t1, 0(t0)
addi t0, t0, 4
bne t1, zero, environment
li t2, 3 # AT_PHDR
auxiliary: lw t1, 0(t0)
beq t1, zero, exit
addi t0, t0, 8
bne t1, t2, auxiliary
lw t0, -4(t0)
lw t0, 0(t0)
li t1, 1 # PT_LOAD
bne t0, t1, exit

li s0, 4 # Every byte of .bss is 0, both on the last page of .data and on later pages.
lui t0, %hi(zeros)
addi t0, t0, %lo(zeros)
lui t1, %hi(end)
addi t1, t1, %lo(end)
zero_word: lw t2, 0(t0)
bne t2, zero, exit
addi t0, t0, 4
bltu t0, t1, zero_word

li s0, 5 # .data holds its initial value and is writable.
lui t0, %hi(value)
lw t1, %lo(value)(t0)
li t2, 42
bne t1, t2, exit
sw zero, %lo(value)(t0)
lw t1, %lo(value)(t0)
bne t1, zero, exit

li s0, 6 # A failing system call returns a negated errno.
li a0, -1
li a1, 0
li a2, 0
li a7, 64 # write
ecall
li t0, -9 # EBADF
bne a0, t0, exit

li s0, 0
exit: mv a0, s0
li a7, 94 # exit_group
ecall
.data
value: .word 42
.bss
zeros: .zero 8192
end: .zero 4
