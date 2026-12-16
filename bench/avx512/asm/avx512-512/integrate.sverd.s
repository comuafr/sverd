	.att_syntax
	.file	"integrate.sverd"
	.section	.rodata,"a",@progbits
	.p2align	6, 0x0
.LCPI0_0:
	.quad	0
	.quad	1
	.quad	2
	.quad	3
	.quad	4
	.quad	5
	.quad	6
	.quad	7
	.section	.rodata.cst8,"aM",@progbits,8
	.p2align	3, 0x0
.LCPI0_1:
	.quad	8
.LCPI0_2:
	.quad	16
.LCPI0_3:
	.quad	24
.LCPI0_4:
	.quad	0x3fe0000000000000
.LCPI0_5:
	.quad	32
.LCPI0_7:
	.quad	4
	.section	.rodata.cst32,"aM",@progbits,32
	.p2align	5, 0x0
.LCPI0_6:
	.quad	0
	.quad	1
	.quad	2
	.quad	3
	.text
	.globl	k_integrate
	.p2align	4
	.type	k_integrate,@function
k_integrate:
	testq	%rdi, %rdi
	jle	.LBB0_1
	vcvtsi2sd	%rdi, %xmm15, %xmm3
	vsubsd	%xmm0, %xmm1, %xmm1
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
	movabsq	$9223372036854775776, %rcx
	cmpq	$32, %rdi
	jae	.LBB0_6
	vxorpd	%xmm1, %xmm1, %xmm1
	xorl	%eax, %eax
	jmp	.LBB0_10
.LBB0_6:
	vbroadcastsd	.LCPI0_4(%rip), %zmm10
	vmovdqa64	.LCPI0_0(%rip), %zmm7
	vpbroadcastq	.LCPI0_1(%rip), %zmm8
	vpbroadcastq	.LCPI0_2(%rip), %zmm9
	vpbroadcastq	.LCPI0_3(%rip), %zmm11
	vpbroadcastq	.LCPI0_5(%rip), %zmm12
	vbroadcastsd	%xmm3, %zmm1
	vbroadcastsd	%xmm0, %zmm4
	vbroadcastsd	%xmm2, %zmm6
	movq	%rdi, %rax
	andq	%rcx, %rax
	vxorpd	%xmm5, %xmm5, %xmm5
	vxorpd	%xmm13, %xmm13, %xmm13
	vxorpd	%xmm14, %xmm14, %xmm14
	vxorpd	%xmm15, %xmm15, %xmm15
	movq	%rax, %rdx
	.p2align	4
.LBB0_7:
	vpaddq	%zmm8, %zmm7, %zmm17
	vpaddq	%zmm9, %zmm7, %zmm18
	vpaddq	%zmm11, %zmm7, %zmm19
	vcvtqq2pd	%zmm7, %zmm16
	vpaddq	%zmm12, %zmm7, %zmm7
	addq	$-32, %rdx
	vcvtqq2pd	%zmm17, %zmm17
	vcvtqq2pd	%zmm18, %zmm18
	vcvtqq2pd	%zmm19, %zmm19
	vaddpd	%zmm10, %zmm16, %zmm16
	vaddpd	%zmm10, %zmm17, %zmm17
	vaddpd	%zmm10, %zmm18, %zmm18
	vaddpd	%zmm10, %zmm19, %zmm19
	vfmadd213pd	%zmm4, %zmm1, %zmm16
	vfmadd213pd	%zmm4, %zmm1, %zmm17
	vfmadd213pd	%zmm4, %zmm1, %zmm18
	vfmadd213pd	%zmm4, %zmm1, %zmm19
	vmulpd	%zmm16, %zmm6, %zmm20
	vmulpd	%zmm17, %zmm6, %zmm21
	vmulpd	%zmm18, %zmm6, %zmm22
	vmulpd	%zmm19, %zmm6, %zmm23
	vmulpd	%zmm20, %zmm16, %zmm16
	vmulpd	%zmm21, %zmm17, %zmm17
	vmulpd	%zmm22, %zmm18, %zmm18
	vmulpd	%zmm23, %zmm19, %zmm19
	vfmadd231pd	%zmm16, %zmm1, %zmm5
	vfmadd231pd	%zmm17, %zmm1, %zmm13
	vfmadd231pd	%zmm18, %zmm1, %zmm14
	vfmadd231pd	%zmm19, %zmm1, %zmm15
	jne	.LBB0_7
	vaddpd	%zmm5, %zmm13, %zmm1
	vaddpd	%zmm14, %zmm15, %zmm4
	vaddpd	%zmm1, %zmm4, %zmm1
	vextractf64x4	$1, %zmm1, %ymm4
	vaddpd	%zmm4, %zmm1, %zmm1
	vextractf128	$1, %ymm1, %xmm4
	vaddpd	%xmm4, %xmm1, %xmm1
	vshufpd	$1, %xmm1, %xmm1, %xmm4
	vaddsd	%xmm4, %xmm1, %xmm1
	cmpq	%rax, %rdi
	je	.LBB0_15
	testb	$28, %dil
	je	.LBB0_13
.LBB0_10:
	vbroadcastsd	.LCPI0_4(%rip), %ymm8
	movq	%rax, %rdx
	vpbroadcastq	%rdx, %ymm7
	vpor	.LCPI0_6(%rip), %ymm7, %ymm7
	vpbroadcastq	.LCPI0_7(%rip), %ymm9
	addq	$28, %rcx
	vbroadcastsd	%xmm3, %ymm4
	vbroadcastsd	%xmm0, %ymm5
	vbroadcastsd	%xmm2, %ymm6
	vmovq	%xmm1, %xmm1
	movq	%rcx, %rax
	andq	%rdi, %rax
	subq	%rax, %rdx
	.p2align	4
.LBB0_11:
	vcvtqq2pd	%ymm7, %ymm10
	vpaddq	%ymm7, %ymm9, %ymm7
	addq	$4, %rdx
	vaddpd	%ymm8, %ymm10, %ymm10
	vfmadd213pd	%ymm5, %ymm4, %ymm10
	vmulpd	%ymm6, %ymm10, %ymm11
	vmulpd	%ymm11, %ymm10, %ymm10
	vfmadd231pd	%ymm10, %ymm4, %ymm1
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
	incq	%rax
	vaddsd	%xmm4, %xmm5, %xmm5
	vfmadd213sd	%xmm0, %xmm3, %xmm5
	vmulsd	%xmm5, %xmm2, %xmm6
	vmulsd	%xmm6, %xmm5, %xmm5
	vfmadd231sd	%xmm5, %xmm3, %xmm1
	cmpq	%rax, %rdi
	jne	.LBB0_14
.LBB0_15:
	vmovapd	%xmm1, %xmm0
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_integrate, .Lfunc_end0-k_integrate

	.section	".note.GNU-stack","",@progbits
