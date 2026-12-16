	.att_syntax
	.file	"expert.cpp"
	.text
	.globl	k_prefix                        # -- Begin function k_prefix
	.p2align	4
	.type	k_prefix,@function
k_prefix:                               # @k_prefix
# %bb.0:
	testq	%rdi, %rdi
	jle	.LBB0_6
# %bb.1:
	movl	%edi, %eax
	andl	$7, %eax
	cmpq	$8, %rdi
	jae	.LBB0_7
# %bb.2:
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%ecx, %ecx
	jmp	.LBB0_4
.LBB0_7:
	movabsq	$9223372036854775800, %rcx      # imm = 0x7FFFFFFFFFFFFFF8
	andq	%rcx, %rdi
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%ecx, %ecx
	.p2align	4
.LBB0_8:                                # =>This Inner Loop Header: Depth=1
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
	jne	.LBB0_8
# %bb.3:
	testq	%rax, %rax
	je	.LBB0_6
.LBB0_4:
	leaq	(%rdx,%rcx,8), %rdx
	leaq	(%rsi,%rcx,8), %rcx
	xorl	%esi, %esi
	.p2align	4
.LBB0_5:                                # =>This Inner Loop Header: Depth=1
	vaddsd	(%rcx,%rsi,8), %xmm0, %xmm0
	vmovsd	%xmm0, (%rdx,%rsi,8)
	incq	%rsi
	cmpq	%rsi, %rax
	jne	.LBB0_5
.LBB0_6:
	retq
.Lfunc_end0:
	.size	k_prefix, .Lfunc_end0-k_prefix
                                        # -- End function
	.section	".note.GNU-stack","",@progbits
