	.att_syntax
	.file	"integrate.sverd"
	.section	.rodata.cst32,"aM",@progbits,32
	.p2align	5, 0x0
.LCPI0_0:
	.quad	0
	.quad	1
	.quad	2
	.quad	3
	.section	.rodata.cst8,"aM",@progbits,8
	.p2align	3, 0x0
.LCPI0_1:
	.quad	4
.LCPI0_2:
	.quad	8
.LCPI0_3:
	.quad	12
.LCPI0_4:
	.quad	0x3fe0000000000000
.LCPI0_5:
	.quad	16
	.text
	.globl	k_integrate
	.p2align	4
	.type	k_integrate,@function
k_integrate:
	testq	%rdi, %rdi
	jle	.LBB0_1
	vsubsd	%xmm0, %xmm1, %xmm1
	vcvtsi2sd	%rdi, %xmm15, %xmm3
	vdivsd	%xmm3, %xmm1, %xmm3
	cmpq	$4, %rdi
	jae	.LBB0_4
	vxorpd	%xmm1, %xmm1, %xmm1
	xorl	%eax, %eax
	jmp	.LBB0_13
.LBB0_1:
	vxorps	%xmm0, %xmm0, %xmm0
	retq
.LBB0_4:
	movabsq	$9223372036854775792, %rcx
	cmpq	$16, %rdi
	jae	.LBB0_6
	vxorpd	%xmm1, %xmm1, %xmm1
	xorl	%eax, %eax
	jmp	.LBB0_10
.LBB0_6:
	movq	%rdi, %rax
	andq	%rcx, %rax
	vbroadcastsd	%xmm3, %ymm1
	vbroadcastsd	%xmm0, %ymm4
	vbroadcastsd	%xmm2, %ymm5
	vmovdqa	.LCPI0_0(%rip), %ymm6
	vpbroadcastq	.LCPI0_1(%rip), %ymm7
	vpbroadcastq	.LCPI0_2(%rip), %ymm8
	vpbroadcastq	.LCPI0_3(%rip), %ymm9
	vbroadcastsd	.LCPI0_4(%rip), %ymm11
	vxorpd	%xmm10, %xmm10, %xmm10
	vpbroadcastq	.LCPI0_5(%rip), %ymm12
	movq	%rax, %rdx
	vxorpd	%xmm13, %xmm13, %xmm13
	vxorpd	%xmm14, %xmm14, %xmm14
	vxorpd	%xmm15, %xmm15, %xmm15
	.p2align	4
.LBB0_7:
	vpaddq	%ymm7, %ymm6, %ymm16
	vpaddq	%ymm8, %ymm6, %ymm17
	vpaddq	%ymm9, %ymm6, %ymm18
	vcvtqq2pd	%ymm6, %ymm19
	vcvtqq2pd	%ymm16, %ymm16
	vcvtqq2pd	%ymm17, %ymm17
	vcvtqq2pd	%ymm18, %ymm18
	vaddpd	%ymm11, %ymm19, %ymm19
	vaddpd	%ymm11, %ymm16, %ymm16
	vaddpd	%ymm11, %ymm17, %ymm17
	vaddpd	%ymm11, %ymm18, %ymm18
	vfmadd213pd	%ymm4, %ymm1, %ymm19
	vfmadd213pd	%ymm4, %ymm1, %ymm16
	vfmadd213pd	%ymm4, %ymm1, %ymm17
	vfmadd213pd	%ymm4, %ymm1, %ymm18
	vmulpd	%ymm19, %ymm5, %ymm20
	vmulpd	%ymm16, %ymm5, %ymm21
	vmulpd	%ymm17, %ymm5, %ymm22
	vmulpd	%ymm18, %ymm5, %ymm23
	vmulpd	%ymm20, %ymm19, %ymm19
	vmulpd	%ymm21, %ymm16, %ymm16
	vmulpd	%ymm22, %ymm17, %ymm17
	vmulpd	%ymm23, %ymm18, %ymm18
	vfmadd231pd	%ymm19, %ymm1, %ymm10
	vfmadd231pd	%ymm16, %ymm1, %ymm13
	vfmadd231pd	%ymm17, %ymm1, %ymm14
	vfmadd231pd	%ymm18, %ymm1, %ymm15
	vpaddq	%ymm6, %ymm12, %ymm6
	addq	$-16, %rdx
	jne	.LBB0_7
	vaddpd	%ymm10, %ymm13, %ymm1
	vaddpd	%ymm14, %ymm15, %ymm4
	vaddpd	%ymm1, %ymm4, %ymm1
	vextractf128	$1, %ymm1, %xmm4
	vaddpd	%xmm4, %xmm1, %xmm1
	vshufpd	$1, %xmm1, %xmm1, %xmm4
	vaddsd	%xmm4, %xmm1, %xmm1
	cmpq	%rax, %rdi
	je	.LBB0_15
	testb	$12, %dil
	je	.LBB0_13
.LBB0_10:
	movq	%rax, %rdx
	addq	$12, %rcx
	movq	%rcx, %rax
	andq	%rdi, %rax
	vmovq	%xmm1, %xmm1
	vbroadcastsd	%xmm3, %ymm4
	vbroadcastsd	%xmm0, %ymm5
	vpbroadcastq	%rdx, %ymm6
	vpor	.LCPI0_0(%rip), %ymm6, %ymm6
	vbroadcastsd	%xmm2, %ymm7
	subq	%rax, %rdx
	vbroadcastsd	.LCPI0_4(%rip), %ymm8
	vpbroadcastq	.LCPI0_1(%rip), %ymm9
	.p2align	4
.LBB0_11:
	vcvtqq2pd	%ymm6, %ymm10
	vaddpd	%ymm8, %ymm10, %ymm10
	vfmadd213pd	%ymm5, %ymm4, %ymm10
	vmulpd	%ymm7, %ymm10, %ymm11
	vmulpd	%ymm11, %ymm10, %ymm10
	vfmadd231pd	%ymm10, %ymm4, %ymm1
	vpaddq	%ymm6, %ymm9, %ymm6
	addq	$4, %rdx
	jne	.LBB0_11
	vextractf128	$1, %ymm1, %xmm4
	vaddpd	%xmm4, %xmm1, %xmm1
	vshufpd	$1, %xmm1, %xmm1, %xmm4
	vaddsd	%xmm4, %xmm1, %xmm1
	cmpq	%rax, %rdi
	je	.LBB0_15
.LBB0_13:
	vmovsd	.LCPI0_4(%rip), %xmm4
	.p2align	4
.LBB0_14:
	vcvtsi2sd	%rax, %xmm31, %xmm5
	vaddsd	%xmm4, %xmm5, %xmm5
	vfmadd213sd	%xmm0, %xmm3, %xmm5
	vmulsd	%xmm5, %xmm2, %xmm6
	vmulsd	%xmm6, %xmm5, %xmm5
	vfmadd231sd	%xmm5, %xmm3, %xmm1
	incq	%rax
	cmpq	%rax, %rdi
	jne	.LBB0_14
.LBB0_15:
	vmovapd	%xmm1, %xmm0
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_integrate, .Lfunc_end0-k_integrate

	.section	".note.GNU-stack","",@progbits
