	.att_syntax
	.file	"FIRModule"
	.text
	.globl	k_expsum
	.p2align	4
	.type	k_expsum,@function
k_expsum:
	testq	%rdi, %rdi
	jle	.LBB0_1
	pushq	%r15
	pushq	%r14
	pushq	%r12
	pushq	%rbx
	subq	$24, %rsp
	movq	%rsi, %rbx
	movq	%rdi, %r14
	movl	%r14d, %r15d
	andl	$7, %r15d
	cmpq	$8, %rdi
	jae	.LBB0_5
	movl	$1, %r12d
	vxorpd	%xmm0, %xmm0, %xmm0
	jmp	.LBB0_9
.LBB0_1:
	vxorps	%xmm0, %xmm0, %xmm0
	retq
.LBB0_5:
	movabsq	$9223372036854775800, %rax
	andq	%rax, %r14
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%r12d, %r12d
	.p2align	4
.LBB0_6:
	vmovsd	%xmm0, 8(%rsp)
	vmovsd	(%rbx,%r12,8), %xmm0
	vmovsd	8(%rbx,%r12,8), %xmm1
	vmovsd	%xmm1, 16(%rsp)
	callq	exp@PLT
	vaddsd	8(%rsp), %xmm0, %xmm0
	vmovsd	%xmm0, 8(%rsp)
	vmovsd	16(%rsp), %xmm0
	callq	exp@PLT
	vaddsd	8(%rsp), %xmm0, %xmm0
	vmovsd	%xmm0, 8(%rsp)
	vmovsd	16(%rbx,%r12,8), %xmm0
	callq	exp@PLT
	vaddsd	8(%rsp), %xmm0, %xmm0
	vmovsd	%xmm0, 8(%rsp)
	vmovsd	24(%rbx,%r12,8), %xmm0
	callq	exp@PLT
	vaddsd	8(%rsp), %xmm0, %xmm0
	vmovsd	%xmm0, 8(%rsp)
	vmovsd	32(%rbx,%r12,8), %xmm0
	callq	exp@PLT
	vaddsd	8(%rsp), %xmm0, %xmm0
	vmovsd	%xmm0, 8(%rsp)
	vmovsd	40(%rbx,%r12,8), %xmm0
	callq	exp@PLT
	vaddsd	8(%rsp), %xmm0, %xmm0
	vmovsd	%xmm0, 8(%rsp)
	vmovsd	48(%rbx,%r12,8), %xmm0
	callq	exp@PLT
	vaddsd	8(%rsp), %xmm0, %xmm0
	vmovsd	%xmm0, 8(%rsp)
	vmovsd	56(%rbx,%r12,8), %xmm0
	callq	exp@PLT
	vaddsd	8(%rsp), %xmm0, %xmm0
	addq	$8, %r12
	cmpq	%r12, %r14
	jne	.LBB0_6
	testq	%r15, %r15
	je	.LBB0_11
	incq	%r12
.LBB0_9:
	leaq	(%rbx,%r12,8), %rbx
	addq	$-8, %rbx
	xorl	%r14d, %r14d
	.p2align	4
.LBB0_10:
	vmovsd	%xmm0, 8(%rsp)
	vmovsd	(%rbx,%r14,8), %xmm0
	callq	exp@PLT
	vmovsd	8(%rsp), %xmm1
	vaddsd	%xmm0, %xmm1, %xmm1
	vmovsd	%xmm1, 8(%rsp)
	vmovsd	8(%rsp), %xmm0
	incq	%r14
	cmpq	%r14, %r15
	jne	.LBB0_10
.LBB0_11:
	addq	$24, %rsp
	popq	%rbx
	popq	%r12
	popq	%r14
	popq	%r15
	retq
.Lfunc_end0:
	.size	k_expsum, .Lfunc_end0-k_expsum
	.section	".note.GNU-stack","",@progbits
