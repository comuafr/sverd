	.att_syntax
	.file	"dot.sverd"
	.text
	.globl	k_dot
	.p2align	4
	.type	k_dot,@function
k_dot:
	testq	%rdi, %rdi
	jle	.LBB0_1
	cmpq	$4, %rdi
	jae	.LBB0_5
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%eax, %eax
	jmp	.LBB0_4
.LBB0_1:
	vxorps	%xmm0, %xmm0, %xmm0
	retq
.LBB0_5:
	movabsq	$9223372036854775792, %rcx
	cmpq	$16, %rdi
	jae	.LBB0_7
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%eax, %eax
	jmp	.LBB0_11
.LBB0_7:
	movq	%rdi, %rax
	andq	%rcx, %rax
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%r8d, %r8d
	vxorpd	%xmm1, %xmm1, %xmm1
	vxorpd	%xmm2, %xmm2, %xmm2
	vxorpd	%xmm3, %xmm3, %xmm3
	.p2align	4
.LBB0_8:
	vmovupd	(%rsi,%r8,8), %ymm4
	vmovupd	32(%rsi,%r8,8), %ymm5
	vmovupd	64(%rsi,%r8,8), %ymm6
	vmovupd	96(%rsi,%r8,8), %ymm7
	vfmadd231pd	(%rdx,%r8,8), %ymm4, %ymm0
	vfmadd231pd	32(%rdx,%r8,8), %ymm5, %ymm1
	vfmadd231pd	64(%rdx,%r8,8), %ymm6, %ymm2
	vfmadd231pd	96(%rdx,%r8,8), %ymm7, %ymm3
	addq	$16, %r8
	cmpq	%r8, %rax
	jne	.LBB0_8
	vaddpd	%ymm0, %ymm1, %ymm0
	vaddpd	%ymm2, %ymm3, %ymm1
	vaddpd	%ymm0, %ymm1, %ymm0
	vextractf128	$1, %ymm0, %xmm1
	vaddpd	%xmm1, %xmm0, %xmm0
	vshufpd	$1, %xmm0, %xmm0, %xmm1
	vaddsd	%xmm1, %xmm0, %xmm0
	cmpq	%rax, %rdi
	je	.LBB0_15
	testb	$12, %dil
	je	.LBB0_4
.LBB0_11:
	movq	%rax, %r8
	addq	$12, %rcx
	movq	%rcx, %rax
	andq	%rdi, %rax
	vmovq	%xmm0, %xmm0
	.p2align	4
.LBB0_12:
	vmovupd	(%rsi,%r8,8), %ymm1
	vfmadd231pd	(%rdx,%r8,8), %ymm1, %ymm0
	addq	$4, %r8
	cmpq	%r8, %rax
	jne	.LBB0_12
	vextractf128	$1, %ymm0, %xmm1
	vaddpd	%xmm1, %xmm0, %xmm0
	vshufpd	$1, %xmm0, %xmm0, %xmm1
	vaddsd	%xmm1, %xmm0, %xmm0
	jmp	.LBB0_14
.LBB0_4:
	vmovsd	(%rsi,%rax,8), %xmm1
	vfmadd231sd	(%rdx,%rax,8), %xmm1, %xmm0
	incq	%rax
.LBB0_14:
	cmpq	%rax, %rdi
	jne	.LBB0_4
.LBB0_15:
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_dot, .Lfunc_end0-k_dot

	.section	".note.GNU-stack","",@progbits
