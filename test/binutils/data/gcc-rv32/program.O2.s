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
	lui	a4,%hi(hits)
	lw	a5,%lo(hits)(a4)
	addi	a5,a5,1
	sw	a5,%lo(hits)(a4)
	bgt	a0,a1,.L8
	andi	a4,a1,3
	lui	a5,%hi(.LANCHOR0)
	slli	a4,a4,2
	addi	a5,a5,%lo(.LANCHOR0)
	add	a5,a5,a4
	lw	a5,0(a5)
	addi	sp,sp,-32
	mv	a0,a1
	sw	ra,28(sp)
	sw	a5,12(sp)
	call	adjust
	lw	a5,12(sp)
	lui	a4,%hi(shared)
	lw	a4,%lo(shared)(a4)
	lw	ra,28(sp)
	add	a0,a5,a0
	add	a0,a0,a4
	addi	sp,sp,32
	jr	ra
.L8:
	tail	external
	.size	record, .-record
	.align	2
	.globl	select
	.type	select, @function
select:
	li	a5,5
	bgtu	a0,a5,.L10
	lui	a5,%hi(.L12)
	addi	a5,a5,%lo(.L12)
	slli	a0,a0,2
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
.L18:
	li	a0,77
	ret
.L17:
	li	a0,5
	ret
.L16:
	li	a0,9
	tail	external
.L14:
	li	a0,1
	tail	external
.L13:
	lui	a5,%hi(hits)
	lw	a0,%lo(hits)(a5)
	ret
.L11:
	lui	a5,%hi(buffer+5)
	lbu	a0,%lo(buffer+5)(a5)
	ret
.L10:
	li	a0,0
	ret
	.size	select, .-select
	.globl	names
	.section	.rodata.str1.4,"aMS",@progbits,1
	.align	2
.LC1:
	.string	"first"
	.align	2
.LC2:
	.string	"second"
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
