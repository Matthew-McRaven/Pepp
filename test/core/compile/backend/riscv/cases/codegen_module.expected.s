         .section ".text", "ax", @progbits
         .globl  large_frame
large_frame:
         addi    x2, x2, -2032
         sw      x1, 2028(x2)
         lui     x31, 1048574
         addi    x31, x31, 2016
         add     x2, x2, x31
         lui     x17, 2
         add     x17, x17, x2
         lw      x17, 16(x17)
         lui     x31, 2
         add     x31, x31, x2
         sw      x17, 0(x31)
         lui     x17, 2
         add     x17, x17, x2
         addi    x17, x17, 0
         sw      x17, 0(x2)
         addi    x17, x2, 4
         call    g
         lui     x31, 2
         addi    x31, x31, -2016
         add     x2, x2, x31
         lw      x1, 2028(x2)
         addi    x2, x2, 2032
         jalr    x0, 0(x1)
         .size   large_frame, . - large_frame
         .globl  count
count:
         addi    x2, x2, -16
         sw      x1, 12(x2)
         sw      x8, 8(x2)
         addi    x11, x0, 0
         lui     x8, 16
.L0:
         lui     x12, %hi(words)
         addi    x12, x12, %lo(words)
         add     x12, x11, x12
         lbu     x12, 0(x12)
         add     x8, x8, x12
         lui     x31, %hi(words + 4)
         sw      x8, %lo(words + 4)(x31)
         addi    x11, x11, 1
         blt     x11, x10, .L0
.L1:
         lui     x10, %hi(words)
         lw      x10, %lo(words)(x10)
         jalr    x1, 0(x10)
         addi    x10, x8, 0
         lw      x1, 12(x2)
         lw      x8, 8(x2)
         addi    x2, x2, 16
         jalr    x0, 0(x1)
         .size   count, . - count
         .section ".data", "aw", @progbits
         .balign 4
         .globl  words
words:
         .word   0xFFFFFFFE
         .word   words+4
         .half   0x0102
         .ascii  "hi"
         .size   words, 12
