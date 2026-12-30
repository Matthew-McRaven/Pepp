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
	lla	a5,.LC0
	lw	a0,0(a5)
	lw	a1,4(a5)
	ret
	.size	scale, .-scale
	.align	2
	.weak	adjust
	.type	adjust, @function
adjust:
	lw	a5,hits
	add	a0,a0,a5
	ret
	.size	adjust, .-adjust
	.globl	adjusted
	.set	adjusted,adjust
	.align	2
	.globl	record
	.type	record, @function
record:
	lw	a5,hits
	addi	a5,a5,1
	sw	a5,hits,a4
	bgt	a0,a1,.L8
	andi	a4,a1,3
	slli	a4,a4,2
	lla	a5,.LANCHOR0
	add	a5,a5,a4
	lw	a5,0(a5)
	addi	sp,sp,-32
	mv	a0,a1
	sw	ra,28(sp)
	sw	a5,12(sp)
	call	adjust
	lw	a5,12(sp)
	lw	a4,shared
	lw	ra,28(sp)
	add	a0,a5,a0
	add	a0,a0,a4
	addi	sp,sp,32
	jr	ra
.L8:
	tail	external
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
	bgtu	a0,a5,.L11
	lla	a4,.L13
	slli	a0,a0,2
	add	a0,a0,a4
	lw	a5,0(a0)
	add	a5,a5,a4
	jr	a5
	.section	.rodata
	.align	2
	.align	2
.L13:
	.word	.L18-.L13
	.word	.L17-.L13
	.word	.L19-.L13
	.word	.L15-.L13
	.word	.L14-.L13
	.word	.L12-.L13
	.text
.L19:
	li	a0,77
	ret
.L18:
	li	a0,5
	ret
.L17:
	li	a0,9
	tail	external
.L15:
	li	a0,1
	tail	external
.L14:
	lw	a0,hits
	ret
.L12:
	lbu	a0,buffer+5
	ret
.L11:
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
