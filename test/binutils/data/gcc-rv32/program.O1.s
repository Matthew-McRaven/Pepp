	.file	"program.c"
	.option nopic
	.attribute arch, "rv32i2p1"
	.attribute unaligned_access, 0
	.attribute stack_align, 16
	.text
	.align	2
	.globl	scale
	.type	scale, @function
scale:
	lui	a5,%hi(.LC0)
	lw	a0,%lo(.LC0)(a5)
	lw	a1,%lo(.LC0+4)(a5)
	ret
	.size	scale, .-scale
	.align	2
	.weak	adjust
	.type	adjust, @function
adjust:
	lui	a5,%hi(hits)
	lw	a5,%lo(hits)(a5)
	add	a0,a0,a5
	ret
	.size	adjust, .-adjust
	.globl	adjusted
	.set	adjusted,adjust
	.align	2
	.globl	record
	.type	record, @function
record:
	addi	sp,sp,-16
	sw	ra,12(sp)
	lui	a4,%hi(hits)
	lw	a5,%lo(hits)(a4)
	addi	a5,a5,1
	sw	a5,%lo(hits)(a4)
	bgt	a0,a1,.L7
	sw	s0,8(sp)
	andi	a4,a1,3
	slli	a4,a4,2
	lui	a5,%hi(.LANCHOR0)
	addi	a5,a5,%lo(.LANCHOR0)
	add	a5,a5,a4
	lw	a5,0(a5)
	mv	s0,a5
	mv	a0,a1
	call	adjust
	add	a0,s0,a0
	lui	a5,%hi(shared)
	lw	a5,%lo(shared)(a5)
	add	a0,a0,a5
	lw	s0,8(sp)
.L3:
	lw	ra,12(sp)
	addi	sp,sp,16
	jr	ra
.L7:
	call	external
	j	.L3
	.size	record, .-record
	.align	2
	.globl	is_above
	.type	is_above, @function
is_above:
	sgtu	a0,a0,a1
	ret
	.size	is_above, .-is_above
	.align	2
	.globl	select
	.type	select, @function
select:
	li	a5,5
	bgtu	a0,a5,.L10
	addi	sp,sp,-16
	sw	ra,12(sp)
	slli	a0,a0,2
	lui	a5,%hi(.L12)
	addi	a5,a5,%lo(.L12)
	add	a0,a0,a5
	lw	a5,0(a0)
	jr	a5
	.section	.rodata
	.align	2
	.align	2
.L12:
	.word	.L17
	.word	.L16
	.word	.L18
	.word	.L14
	.word	.L13
	.word	.L11
	.text
.L17:
	li	a0,5
.L9:
	lw	ra,12(sp)
	addi	sp,sp,16
	jr	ra
.L16:
	li	a0,9
	call	external
	j	.L9
.L14:
	li	a0,1
	call	external
	j	.L9
.L13:
	lui	a5,%hi(hits)
	lw	a0,%lo(hits)(a5)
	j	.L9
.L11:
	lui	a5,%hi(buffer+5)
	lbu	a0,%lo(buffer+5)(a5)
	j	.L9
.L10:
	li	a0,0
	ret
.L18:
	li	a0,77
	j	.L9
	.size	select, .-select
	.globl	names
	.section	.rodata.str1.4,"aMS",@progbits,1
	.align	2
.LC1:
	.string	"first"
	.align	2
.LC2:
	.string	"\0012\033[0m"
	.globl	table
	.globl	buffer
	.comm	shared,4,4
	.section	.srodata.cst8,"aM",@progbits,8
	.align	3
.LC0:
	.word	0
	.word	1073217536
	.data
	.align	2
	.set	.LANCHOR0,. + 0
	.type	table, @object
	.size	table, 16
table:
	.word	1
	.word	2
	.word	3
	.word	4
	.bss
	.align	2
	.type	buffer, @object
	.size	buffer, 4096
buffer:
	.zero	4096
	.section	.sbss,"aw",@nobits
	.align	2
	.type	hits, @object
	.size	hits, 4
hits:
	.zero	4
	.section	.sdata,"aw"
	.align	2
	.type	names, @object
	.size	names, 8
names:
	.word	.LC1
	.word	.LC2
	.ident	"GCC: (GNU) 15.2.0"
	.section	.note.GNU-stack,"",@progbits
