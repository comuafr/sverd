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
	movabsq	$9223372036854775792, %rcx
	cmpq	$16, %rdi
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
	vmovupd	(%rsi,%rdx,8), %ymm4
	vmovupd	32(%rsi,%rdx,8), %ymm5
	vmovupd	64(%rsi,%rdx,8), %ymm6
	vmovupd	96(%rsi,%rdx,8), %ymm7
	vfmadd231pd	%ymm4, %ymm4, %ymm0
	vfmadd231pd	%ymm5, %ymm5, %ymm1
	vfmadd231pd	%ymm6, %ymm6, %ymm2
	vfmadd231pd	%ymm7, %ymm7, %ymm3
	addq	$16, %rdx
	cmpq	%rdx, %rax
	jne	.LBB0_7
	vaddpd	%ymm0, %ymm1, %ymm0
	vaddpd	%ymm2, %ymm3, %ymm1
	vaddpd	%ymm0, %ymm1, %ymm0
	vextractf128	$1, %ymm0, %xmm1
	vaddpd	%xmm1, %xmm0, %xmm0
	vshufpd	$1, %xmm0, %xmm0, %xmm1
	vaddsd	%xmm1, %xmm0, %xmm0
	cmpq	%rax, %rdi
	je	.LBB0_14
	testb	$12, %dil
	je	.LBB0_3
.LBB0_10:
	movq	%rax, %rdx
	addq	$12, %rcx
	movq	%rcx, %rax
	andq	%rdi, %rax
	vmovq	%xmm0, %xmm0
	.p2align	4
.LBB0_11:
	vmovupd	(%rsi,%rdx,8), %ymm1
	vfmadd231pd	%ymm1, %ymm1, %ymm0
	addq	$4, %rdx
	cmpq	%rdx, %rax
	jne	.LBB0_11
	vextractf128	$1, %ymm0, %xmm1
	vaddpd	%xmm1, %xmm0, %xmm0
	vshufpd	$1, %xmm0, %xmm0, %xmm1
	vaddsd	%xmm1, %xmm0, %xmm0
	jmp	.LBB0_13
.LBB0_3:
	vmovsd	(%rsi,%rax,8), %xmm1
	vfmadd231sd	%xmm1, %xmm1, %xmm0
	incq	%rax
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
