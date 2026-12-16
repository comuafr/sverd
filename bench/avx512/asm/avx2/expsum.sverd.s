	.att_syntax
	.file	"expsum.sverd"
	.text
	.globl	k_expsum
	.p2align	4
	.type	k_expsum,@function
k_expsum:
	testq	%rdi, %rdi
	jle	.LBB0_1
	pushq	%r15
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%rbx
	subq	$256, %rsp
	movq	%rsi, %rbx
	movq	%rdi, %r14
	cmpq	$4, %rdi
	jae	.LBB0_6
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%r15d, %r15d
	jmp	.LBB0_5
.LBB0_1:
	vxorps	%xmm0, %xmm0, %xmm0
	retq
.LBB0_6:
	movabsq	$9223372036854775792, %r12
	cmpq	$16, %r14
	jae	.LBB0_8
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%r15d, %r15d
	jmp	.LBB0_12
.LBB0_8:
	movq	%r14, %r15
	andq	%r12, %r15
	vxorpd	%xmm1, %xmm1, %xmm1
	xorl	%r13d, %r13d
	vxorpd	%xmm2, %xmm2, %xmm2
	vxorpd	%xmm3, %xmm3, %xmm3
	vxorpd	%xmm4, %xmm4, %xmm4
	.p2align	4
.LBB0_9:
	vmovupd	%ymm4, 160(%rsp)
	vmovupd	%ymm3, 192(%rsp)
	vmovupd	%ymm2, 224(%rsp)
	vmovupd	%ymm1, (%rsp)
	vmovups	(%rbx,%r13,8), %ymm0
	vmovups	32(%rbx,%r13,8), %ymm1
	vmovups	%ymm1, 32(%rsp)
	vmovups	64(%rbx,%r13,8), %ymm1
	vmovups	%ymm1, 64(%rsp)
	vmovups	96(%rbx,%r13,8), %ymm1
	vmovups	%ymm1, 128(%rsp)
	callq	_ZGVdN4v_exp@PLT
	vmovups	%ymm0, 96(%rsp)
	vmovups	32(%rsp), %ymm0
	callq	_ZGVdN4v_exp@PLT
	vmovups	%ymm0, 32(%rsp)
	vmovups	64(%rsp), %ymm0
	callq	_ZGVdN4v_exp@PLT
	vmovups	%ymm0, 64(%rsp)
	vmovupd	128(%rsp), %ymm0
	callq	_ZGVdN4v_exp@PLT
	vmovupd	160(%rsp), %ymm4
	vmovupd	192(%rsp), %ymm3
	vmovupd	224(%rsp), %ymm2
	vmovupd	(%rsp), %ymm1
	vaddpd	96(%rsp), %ymm1, %ymm1
	vaddpd	32(%rsp), %ymm2, %ymm2
	vaddpd	64(%rsp), %ymm3, %ymm3
	vaddpd	%ymm4, %ymm0, %ymm4
	addq	$16, %r13
	cmpq	%r13, %r15
	jne	.LBB0_9
	vaddpd	%ymm1, %ymm2, %ymm0
	vaddpd	%ymm0, %ymm3, %ymm0
	vaddpd	%ymm0, %ymm4, %ymm0
	vextractf128	$1, %ymm0, %xmm1
	vaddpd	%xmm1, %xmm0, %xmm0
	vshufpd	$1, %xmm0, %xmm0, %xmm1
	vaddsd	%xmm1, %xmm0, %xmm0
	cmpq	%r15, %r14
	je	.LBB0_16
	testb	$12, %r14b
	je	.LBB0_5
.LBB0_12:
	movq	%r15, %r13
	addq	$12, %r12
	movq	%r12, %r15
	andq	%r14, %r15
	vmovq	%xmm0, %xmm1
	.p2align	4
.LBB0_13:
	vmovdqu	%ymm1, (%rsp)
	vmovupd	(%rbx,%r13,8), %ymm0
	callq	_ZGVdN4v_exp@PLT
	vmovupd	(%rsp), %ymm1
	vaddpd	%ymm1, %ymm0, %ymm1
	addq	$4, %r13
	cmpq	%r13, %r15
	jne	.LBB0_13
	vextracti128	$1, %ymm1, %xmm0
	vaddpd	%xmm0, %xmm1, %xmm0
	vshufpd	$1, %xmm0, %xmm0, %xmm1
	vaddsd	%xmm1, %xmm0, %xmm0
	jmp	.LBB0_15
.LBB0_5:
	vmovapd	%xmm0, (%rsp)
	vmovsd	(%rbx,%r15,8), %xmm0
	vzeroupper
	callq	exp@PLT
	vmovapd	(%rsp), %xmm1
	vaddsd	%xmm1, %xmm0, %xmm1
	vmovapd	%xmm1, (%rsp)
	vmovapd	(%rsp), %xmm0
	incq	%r15
.LBB0_15:
	cmpq	%r15, %r14
	jne	.LBB0_5
.LBB0_16:
	addq	$256, %rsp
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%r15
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_expsum, .Lfunc_end0-k_expsum

	.section	".note.GNU-stack","",@progbits
