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
	movabsq	$9223372036854775776, %rcx
	cmpq	$32, %rdi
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
	vmovupd	(%rsi,%r8,8), %zmm4
	vmovupd	64(%rsi,%r8,8), %zmm5
	vmovupd	128(%rsi,%r8,8), %zmm6
	vmovupd	192(%rsi,%r8,8), %zmm7
	vfmadd231pd	(%rdx,%r8,8), %zmm4, %zmm0
	vfmadd231pd	64(%rdx,%r8,8), %zmm5, %zmm1
	vfmadd231pd	128(%rdx,%r8,8), %zmm6, %zmm2
	vfmadd231pd	192(%rdx,%r8,8), %zmm7, %zmm3
	addq	$32, %r8
	cmpq	%r8, %rax
	jne	.LBB0_8
	vaddpd	%zmm0, %zmm1, %zmm0
	vaddpd	%zmm2, %zmm3, %zmm2
	vaddpd	%zmm0, %zmm2, %zmm0
	vextractf64x4	$1, %zmm0, %ymm1
	vaddpd	%zmm1, %zmm0, %zmm0
	vextractf128	$1, %ymm0, %xmm1
	vaddpd	%xmm1, %xmm0, %xmm0
	vshufpd	$1, %xmm0, %xmm0, %xmm1
	vaddsd	%xmm1, %xmm0, %xmm0
	cmpq	%rax, %rdi
	je	.LBB0_15
	testb	$28, %dil
	je	.LBB0_4
.LBB0_11:
	addq	$28, %rcx
	movq	%rax, %r8
	vmovq	%xmm0, %xmm0
	movq	%rcx, %rax
	andq	%rdi, %rax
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
