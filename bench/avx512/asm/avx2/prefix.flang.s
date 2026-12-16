	.att_syntax
	.file	"FIRModule"
	.text
	.globl	k_prefix
	.p2align	4
	.type	k_prefix,@function
k_prefix:
	testq	%rdi, %rdi
	jle	.LBB0_9
	movl	%edi, %eax
	andl	$7, %eax
	cmpq	$8, %rdi
	jae	.LBB0_3
	vxorpd	%xmm0, %xmm0, %xmm0
	movl	$1, %ecx
	jmp	.LBB0_7
.LBB0_3:
	movabsq	$9223372036854775800, %rcx
	andq	%rcx, %rdi
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%ecx, %ecx
	.p2align	4
.LBB0_4:
	vaddsd	(%rsi,%rcx,8), %xmm0, %xmm0
	vmovsd	%xmm0, (%rdx,%rcx,8)
	vaddsd	8(%rsi,%rcx,8), %xmm0, %xmm0
	vmovsd	%xmm0, 8(%rdx,%rcx,8)
	vaddsd	16(%rsi,%rcx,8), %xmm0, %xmm0
	vmovsd	%xmm0, 16(%rdx,%rcx,8)
	vaddsd	24(%rsi,%rcx,8), %xmm0, %xmm0
	vmovsd	%xmm0, 24(%rdx,%rcx,8)
	vaddsd	32(%rsi,%rcx,8), %xmm0, %xmm0
	vmovsd	%xmm0, 32(%rdx,%rcx,8)
	vaddsd	40(%rsi,%rcx,8), %xmm0, %xmm0
	vmovsd	%xmm0, 40(%rdx,%rcx,8)
	vaddsd	48(%rsi,%rcx,8), %xmm0, %xmm0
	vmovsd	%xmm0, 48(%rdx,%rcx,8)
	vaddsd	56(%rsi,%rcx,8), %xmm0, %xmm0
	vmovsd	%xmm0, 56(%rdx,%rcx,8)
	addq	$8, %rcx
	cmpq	%rcx, %rdi
	jne	.LBB0_4
	testq	%rax, %rax
	je	.LBB0_9
	incq	%rcx
.LBB0_7:
	leaq	(%rdx,%rcx,8), %rdx
	addq	$-8, %rdx
	leaq	(%rsi,%rcx,8), %rcx
	addq	$-8, %rcx
	xorl	%esi, %esi
	.p2align	4
.LBB0_8:
	vaddsd	(%rcx,%rsi,8), %xmm0, %xmm0
	vmovsd	%xmm0, (%rdx,%rsi,8)
	incq	%rsi
	cmpq	%rsi, %rax
	jne	.LBB0_8
.LBB0_9:
	retq
.Lfunc_end0:
	.size	k_prefix, .Lfunc_end0-k_prefix
	.section	".note.GNU-stack","",@progbits
