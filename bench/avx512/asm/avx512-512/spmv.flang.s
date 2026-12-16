	.att_syntax
	.file	"FIRModule"
	.text
	.globl	k_spmv
	.p2align	4
	.type	k_spmv,@function
k_spmv:
	testq	%rdi, %rdi
	jle	.LBB0_12
	pushq	%r15
	pushq	%r14
	pushq	%r12
	pushq	%rbx
	movl	(%rsi), %eax
	xorl	%r10d, %r10d
	jmp	.LBB0_2
	.p2align	4
.LBB0_3:
	vxorpd	%xmm0, %xmm0, %xmm0
.LBB0_10:
	vmovsd	%xmm0, (%r9,%r10,8)
	incq	%r10
	cmpq	%rdi, %r10
	je	.LBB0_11
.LBB0_2:
	movslq	%eax, %rbx
	movl	4(%rsi,%r10,4), %eax
	movq	%rbx, %r14
	notq	%r14
	movslq	%eax, %r15
	addq	%r15, %r14
	js	.LBB0_3
	leaq	1(%r14), %r11
	vxorpd	%xmm0, %xmm0, %xmm0
	movq	%r11, %r12
	andq	$7, %r12
	je	.LBB0_7
	.p2align	4
.LBB0_5:
	movslq	(%rdx,%rbx,4), %r11
	vmovsd	(%rcx,%rbx,8), %xmm1
	incq	%rbx
	decq	%r12
	vfmadd231sd	(%r8,%r11,8), %xmm1, %xmm0
	jne	.LBB0_5
	subq	%rbx, %r15
	movq	%r15, %r11
.LBB0_7:
	cmpq	$7, %r14
	jb	.LBB0_10
	leaq	28(,%rbx,4), %rbx
	addq	$8, %r11
	.p2align	4
.LBB0_9:
	movslq	-28(%rdx,%rbx), %r14
	vmovsd	-56(%rcx,%rbx,2), %xmm1
	vmovsd	-48(%rcx,%rbx,2), %xmm2
	addq	$-8, %r11
	vfmadd231sd	(%r8,%r14,8), %xmm1, %xmm0
	movslq	-24(%rdx,%rbx), %r14
	vmovsd	-40(%rcx,%rbx,2), %xmm1
	vfmadd231sd	(%r8,%r14,8), %xmm2, %xmm0
	movslq	-20(%rdx,%rbx), %r14
	vfmadd132sd	(%r8,%r14,8), %xmm0, %xmm1
	movslq	-16(%rdx,%rbx), %r14
	vmovsd	-32(%rcx,%rbx,2), %xmm0
	vfmadd132sd	(%r8,%r14,8), %xmm1, %xmm0
	movslq	-12(%rdx,%rbx), %r14
	vmovsd	-24(%rcx,%rbx,2), %xmm1
	vfmadd132sd	(%r8,%r14,8), %xmm0, %xmm1
	movslq	-8(%rdx,%rbx), %r14
	vmovsd	-16(%rcx,%rbx,2), %xmm0
	vfmadd132sd	(%r8,%r14,8), %xmm1, %xmm0
	movslq	-4(%rdx,%rbx), %r14
	vmovsd	-8(%rcx,%rbx,2), %xmm1
	vfmadd132sd	(%r8,%r14,8), %xmm0, %xmm1
	movslq	(%rdx,%rbx), %r14
	vmovsd	(%rcx,%rbx,2), %xmm0
	addq	$32, %rbx
	vfmadd132sd	(%r8,%r14,8), %xmm1, %xmm0
	cmpq	$8, %r11
	jg	.LBB0_9
	jmp	.LBB0_10
.LBB0_11:
	popq	%rbx
	popq	%r12
	popq	%r14
	popq	%r15
.LBB0_12:
	retq
.Lfunc_end0:
	.size	k_spmv, .Lfunc_end0-k_spmv
	.section	".note.GNU-stack","",@progbits
