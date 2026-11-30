# One note with owner "pepp", type 1, and a 4-byte description.
.section .note.pepp,"a",@note
.balign 4
.word 2f - 1f
.word 4f - 3f
.word 1
1: .asciz "pepp"
2: .balign 4
3: .byte 1, 2, 3, 4
4: .balign 4
