	.file	"program.c"
	.option nopic
	.attribute arch, "rv32i2p1"
	.attribute unaligned_access, 0
	.attribute stack_align, 16
	.text
	.local	hits
	.comm	hits,4,4
	.local	history
	.comm	history,32,4
	.comm	shared,4,4
	.globl	buffer
	.bss
	.align	2
	.type	buffer, @object
	.size	buffer, 4096
buffer:
	.zero	4096
	.globl	table
	.data
	.align	2
	.type	table, @object
	.size	table, 16
table:
	.word	1
	.word	2
	.word	3
	.word	4
	.globl	names
	.section	.rodata
	.align	2
.LC0:
	.string	"first"
	.align	2
.LC1:
	.string	"\0012\033[0m"
	.section	.sdata,"aw"
	.align	2
	.type	names, @object
	.size	names, 8
names:
	.word	.LC0
	.word	.LC1
	.section	.srodata,"a"
	.align	3
	.type	ratio, @object
	.size	ratio, 8
ratio:
	.word	0
	.word	1073217536
	.text
	.align	2
	.globl	scale
	.type	scale, @function
scale:
	addi	sp,sp,-16
	sw	ra,12(sp)
	sw	s0,8(sp)
	addi	s0,sp,16
	lui	a5,%hi(.LC2)
	lw	a4,%lo(.LC2)(a5)
	lw	a5,%lo(.LC2+4)(a5)
	mv	a0,a4
	mv	a1,a5
	lw	ra,12(sp)
	lw	s0,8(sp)
	addi	sp,sp,16
	jr	ra
	.size	scale, .-scale
	.align	2
	.weak	adjust
	.type	adjust, @function
adjust:
	addi	sp,sp,-32
	sw	ra,28(sp)
	sw	s0,24(sp)
	addi	s0,sp,32
	sw	a0,-20(s0)
	lui	a5,%hi(hits)
	lw	a4,%lo(hits)(a5)
	lw	a5,-20(s0)
	add	a5,a4,a5
	mv	a0,a5
	lw	ra,28(sp)
	lw	s0,24(sp)
	addi	sp,sp,32
	jr	ra
	.size	adjust, .-adjust
	.globl	adjusted
	.set	adjusted,adjust
	.align	2
	.globl	record
	.type	record, @function
record:
	addi	sp,sp,-32
	sw	ra,28(sp)
	sw	s0,24(sp)
	sw	s1,20(sp)
	addi	s0,sp,32
	sw	a0,-20(s0)
	sw	a1,-24(s0)
	lui	a5,%hi(hits)
	lw	a5,%lo(hits)(a5)
	addi	a3,a5,1
	lui	a4,%hi(hits)
	sw	a3,%lo(hits)(a4)
	andi	a5,a5,7
	lui	a4,%hi(history)
	addi	a4,a4,%lo(history)
	slli	a5,a5,2
	add	a5,a4,a5
	lw	a4,-20(s0)
	sw	a4,0(a5)
	lw	a4,-20(s0)
	lw	a5,-24(s0)
	ble	a4,a5,.L6
	lw	a0,-20(s0)
	call	external
	mv	a5,a0
	j	.L7
.L6:
	lw	a5,-24(s0)
	andi	a5,a5,3
	lui	a4,%hi(table)
	addi	a4,a4,%lo(table)
	slli	a5,a5,2
	add	a5,a4,a5
	lw	s1,0(a5)
	lw	a0,-24(s0)
	call	adjust
	mv	a5,a0
	add	a4,s1,a5
	lui	a5,%hi(shared)
	lw	a5,%lo(shared)(a5)
	add	a5,a4,a5
.L7:
	mv	a0,a5
	lw	ra,28(sp)
	lw	s0,24(sp)
	lw	s1,20(sp)
	addi	sp,sp,32
	jr	ra
	.size	record, .-record
	.align	2
	.globl	is_above
	.type	is_above, @function
is_above:
	addi	sp,sp,-32
	sw	ra,28(sp)
	sw	s0,24(sp)
	addi	s0,sp,32
	sw	a0,-20(s0)
	sw	a1,-24(s0)
	lw	a4,-20(s0)
	lw	a5,-24(s0)
	sgtu	a5,a4,a5
	andi	a5,a5,0xff
	mv	a0,a5
	lw	ra,28(sp)
	lw	s0,24(sp)
	addi	sp,sp,32
	jr	ra
	.size	is_above, .-is_above
	.align	2
	.globl	select
	.type	select, @function
select:
	addi	sp,sp,-32
	sw	ra,28(sp)
	sw	s0,24(sp)
	addi	s0,sp,32
	sw	a0,-20(s0)
	lw	a4,-20(s0)
	li	a5,5
	beq	a4,a5,.L11
	lw	a4,-20(s0)
	li	a5,5
	bgt	a4,a5,.L12
	lw	a4,-20(s0)
	li	a5,4
	beq	a4,a5,.L13
	lw	a4,-20(s0)
	li	a5,4
	bgt	a4,a5,.L12
	lw	a4,-20(s0)
	li	a5,3
	beq	a4,a5,.L14
	lw	a4,-20(s0)
	li	a5,3
	bgt	a4,a5,.L12
	lw	a4,-20(s0)
	li	a5,2
	beq	a4,a5,.L15
	lw	a4,-20(s0)
	li	a5,2
	bgt	a4,a5,.L12
	lw	a5,-20(s0)
	beq	a5,zero,.L16
	lw	a4,-20(s0)
	li	a5,1
	beq	a4,a5,.L17
	j	.L12
.L16:
	li	a5,5
	j	.L18
.L17:
	li	a0,9
	call	external
	mv	a5,a0
	j	.L18
.L15:
	li	a5,77
	j	.L18
.L14:
	li	a0,1
	call	external
	mv	a5,a0
	j	.L18
.L13:
	lui	a5,%hi(hits)
	lw	a5,%lo(hits)(a5)
	j	.L18
.L11:
	lui	a5,%hi(buffer)
	addi	a4,a5,%lo(buffer)
	lw	a5,-20(s0)
	add	a5,a4,a5
	lbu	a5,0(a5)
	j	.L18
.L12:
	li	a5,0
.L18:
	mv	a0,a5
	lw	ra,28(sp)
	lw	s0,24(sp)
	addi	sp,sp,32
	jr	ra
	.size	select, .-select
	.section	.rodata
	.align	3
.LC2:
	.word	0
	.word	1073217536
	.ident	"GCC: (GNU) 15.2.0"
	.section	.note.GNU-stack,"",@progbits
