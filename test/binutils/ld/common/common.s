# other.s declares buffer with a larger size and a smaller alignment.
.globl _start
.text
_start: lui a0, %hi(buffer)
sw zero, %lo(buffer)(a0)
.comm buffer, 4, 8
.comm small, 2, 2
.bss
zeros: .zero 4
