	.att_syntax
	.file	"norm.sverd"
	.text
	.globl	k_norm
	.p2align	4
	.type	k_norm,@function
k_norm:
	testq	%rdi, %rdi
	jle	.LBB0_15
	cmpq	$4, %rdi
	jae	.LBB0_4
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%eax, %eax
	jmp	.LBB0_3
.LBB0_15:
	vxorps	%xmm0, %xmm0, %xmm0
	retq
.LBB0_4:
	movabsq	$9223372036854775776, %rcx
	cmpq	$32, %rdi
	jae	.LBB0_6
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%eax, %eax
	jmp	.LBB0_10
.LBB0_6:
	movq	%rdi, %rax
	andq	%rcx, %rax
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%edx, %edx
	vxorpd	%xmm1, %xmm1, %xmm1
	vxorpd	%xmm2, %xmm2, %xmm2
	vxorpd	%xmm3, %xmm3, %xmm3
	.p2align	4
.LBB0_7:
	vmovupd	(%rsi,%rdx,8), %zmm4
	vmovupd	64(%rsi,%rdx,8), %zmm5
	vmovupd	128(%rsi,%rdx,8), %zmm6
	vmovupd	192(%rsi,%rdx,8), %zmm7
	addq	$32, %rdx
	vfmadd231pd	%zmm4, %zmm4, %zmm0
	vfmadd231pd	%zmm5, %zmm5, %zmm1
	vfmadd231pd	%zmm6, %zmm6, %zmm2
	vfmadd231pd	%zmm7, %zmm7, %zmm3
	cmpq	%rdx, %rax
	jne	.LBB0_7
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
	je	.LBB0_14
	testb	$28, %dil
	je	.LBB0_3
.LBB0_10:
	addq	$28, %rcx
	movq	%rax, %rdx
	vmovq	%xmm0, %xmm0
	movq	%rcx, %rax
	andq	%rdi, %rax
	.p2align	4
.LBB0_11:
	vmovupd	(%rsi,%rdx,8), %ymm1
	addq	$4, %rdx
	vfmadd231pd	%ymm1, %ymm1, %ymm0
	cmpq	%rdx, %rax
	jne	.LBB0_11
	vextractf128	$1, %ymm0, %xmm1
	vaddpd	%xmm1, %xmm0, %xmm0
	vshufpd	$1, %xmm0, %xmm0, %xmm1
	vaddsd	%xmm1, %xmm0, %xmm0
	jmp	.LBB0_13
.LBB0_3:
	vmovsd	(%rsi,%rax,8), %xmm1
	incq	%rax
	vfmadd231sd	%xmm1, %xmm1, %xmm0
.LBB0_13:
	cmpq	%rax, %rdi
	jne	.LBB0_3
.LBB0_14:
	vsqrtsd	%xmm0, %xmm0, %xmm0
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_norm, .Lfunc_end0-k_norm

	.section	".note.GNU-stack","",@progbits
