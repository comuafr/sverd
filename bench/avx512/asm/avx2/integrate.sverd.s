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
	subq	$40, %rsp
	vmovapd	%xmm0, %xmm12
	vsubsd	%xmm0, %xmm1, %xmm1
	vcvtsi2sd	%rdi, %xmm15, %xmm3
	vdivsd	%xmm3, %xmm1, %xmm3
	cmpq	$4, %rdi
	jae	.LBB0_5
	vxorpd	%xmm1, %xmm1, %xmm1
	xorl	%eax, %eax
	jmp	.LBB0_14
.LBB0_1:
	vxorps	%xmm0, %xmm0, %xmm0
	retq
.LBB0_5:
	movabsq	$9223372036854775792, %rcx
	cmpq	$16, %rdi
	jae	.LBB0_7
	vxorpd	%xmm1, %xmm1, %xmm1
	xorl	%eax, %eax
	jmp	.LBB0_11
.LBB0_7:
	movq	%rdi, %rax
	andq	%rcx, %rax
	vbroadcastsd	%xmm3, %ymm1
	vmovapd	%xmm12, -128(%rsp)
	vbroadcastsd	%xmm12, %ymm4
	vmovapd	%xmm2, -112(%rsp)
	vbroadcastsd	%xmm2, %ymm6
	vxorpd	%xmm5, %xmm5, %xmm5
	vmovdqa	.LCPI0_0(%rip), %ymm7
	vbroadcastsd	.LCPI0_1(%rip), %ymm0
	vmovups	%ymm0, (%rsp)
	vbroadcastsd	.LCPI0_2(%rip), %ymm0
	vmovups	%ymm0, -32(%rsp)
	vbroadcastsd	.LCPI0_3(%rip), %ymm0
	vmovups	%ymm0, -64(%rsp)
	vbroadcastsd	.LCPI0_5(%rip), %ymm0
	vmovupd	%ymm0, -96(%rsp)
	movq	%rax, %rdx
	vxorpd	%xmm13, %xmm13, %xmm13
	vxorpd	%xmm14, %xmm14, %xmm14
	vxorpd	%xmm15, %xmm15, %xmm15
	.p2align	4
.LBB0_8:
	vpaddq	(%rsp), %ymm7, %ymm12
	vpaddq	-32(%rsp), %ymm7, %ymm9
	vextracti128	$1, %ymm7, %xmm10
	vpextrq	$1, %xmm10, %rsi
	vpaddq	-64(%rsp), %ymm7, %ymm8
	vcvtsi2sd	%rsi, %xmm3, %xmm11
	vmovq	%xmm10, %rsi
	vcvtsi2sd	%rsi, %xmm3, %xmm10
	vpextrq	$1, %xmm7, %rsi
	vunpcklpd	%xmm11, %xmm10, %xmm10
	vcvtsi2sd	%rsi, %xmm3, %xmm11
	vmovq	%xmm7, %rsi
	vcvtsi2sd	%rsi, %xmm3, %xmm2
	vunpcklpd	%xmm11, %xmm2, %xmm2
	vextracti128	$1, %ymm12, %xmm11
	vpextrq	$1, %xmm11, %rsi
	vcvtsi2sd	%rsi, %xmm3, %xmm0
	vinsertf128	$1, %xmm10, %ymm2, %ymm10
	vmovq	%xmm11, %rsi
	vcvtsi2sd	%rsi, %xmm3, %xmm2
	vpextrq	$1, %xmm12, %rsi
	vcvtsi2sd	%rsi, %xmm3, %xmm11
	vunpcklpd	%xmm0, %xmm2, %xmm0
	vmovq	%xmm12, %rsi
	vcvtsi2sd	%rsi, %xmm3, %xmm2
	vunpcklpd	%xmm11, %xmm2, %xmm2
	vextracti128	$1, %ymm9, %xmm11
	vpextrq	$1, %xmm11, %rsi
	vinsertf128	$1, %xmm0, %ymm2, %ymm0
	vcvtsi2sd	%rsi, %xmm3, %xmm2
	vmovq	%xmm11, %rsi
	vcvtsi2sd	%rsi, %xmm3, %xmm11
	vpextrq	$1, %xmm9, %rsi
	vunpcklpd	%xmm2, %xmm11, %xmm2
	vcvtsi2sd	%rsi, %xmm3, %xmm11
	vmovq	%xmm9, %rsi
	vcvtsi2sd	%rsi, %xmm3, %xmm9
	vunpcklpd	%xmm11, %xmm9, %xmm9
	vextracti128	$1, %ymm8, %xmm11
	vpextrq	$1, %xmm11, %rsi
	vcvtsi2sd	%rsi, %xmm3, %xmm12
	vinsertf128	$1, %xmm2, %ymm9, %ymm2
	vmovq	%xmm11, %rsi
	vcvtsi2sd	%rsi, %xmm3, %xmm9
	vpextrq	$1, %xmm8, %rsi
	vcvtsi2sd	%rsi, %xmm3, %xmm11
	vunpcklpd	%xmm12, %xmm9, %xmm9
	vmovq	%xmm8, %rsi
	vcvtsi2sd	%rsi, %xmm3, %xmm8
	vunpcklpd	%xmm11, %xmm8, %xmm8
	vinsertf128	$1, %xmm9, %ymm8, %ymm8
	vbroadcastsd	.LCPI0_4(%rip), %ymm11
	vaddpd	%ymm11, %ymm10, %ymm9
	vaddpd	%ymm0, %ymm11, %ymm0
	vaddpd	%ymm2, %ymm11, %ymm2
	vaddpd	%ymm11, %ymm8, %ymm8
	vfmadd213pd	%ymm4, %ymm1, %ymm9
	vfmadd213pd	%ymm4, %ymm1, %ymm0
	vfmadd213pd	%ymm4, %ymm1, %ymm2
	vfmadd213pd	%ymm4, %ymm1, %ymm8
	vmulpd	%ymm6, %ymm9, %ymm10
	vmulpd	%ymm10, %ymm9, %ymm9
	vmulpd	%ymm0, %ymm6, %ymm10
	vmulpd	%ymm0, %ymm10, %ymm0
	vmulpd	%ymm2, %ymm6, %ymm10
	vmulpd	%ymm2, %ymm10, %ymm2
	vmulpd	%ymm6, %ymm8, %ymm10
	vmulpd	%ymm10, %ymm8, %ymm8
	vfmadd231pd	%ymm9, %ymm1, %ymm5
	vfmadd231pd	%ymm0, %ymm1, %ymm13
	vfmadd231pd	%ymm2, %ymm1, %ymm14
	vfmadd231pd	%ymm8, %ymm1, %ymm15
	vpaddq	-96(%rsp), %ymm7, %ymm7
	addq	$-16, %rdx
	jne	.LBB0_8
	vaddpd	%ymm5, %ymm13, %ymm0
	vaddpd	%ymm14, %ymm15, %ymm1
	vaddpd	%ymm0, %ymm1, %ymm0
	vextractf128	$1, %ymm0, %xmm1
	vaddpd	%xmm1, %xmm0, %xmm0
	vshufpd	$1, %xmm0, %xmm0, %xmm1
	vaddsd	%xmm1, %xmm0, %xmm1
	cmpq	%rax, %rdi
	je	.LBB0_16
	testb	$12, %dil
	vmovapd	-112(%rsp), %xmm2
	vmovapd	-128(%rsp), %xmm12
	je	.LBB0_14
.LBB0_11:
	movq	%rax, %rdx
	addq	$12, %rcx
	movq	%rcx, %rax
	andq	%rdi, %rax
	vmovq	%xmm1, %xmm1
	vbroadcastsd	%xmm3, %ymm4
	vbroadcastsd	%xmm12, %ymm5
	vmovq	%rdx, %xmm0
	vpbroadcastq	%xmm0, %ymm0
	vpor	.LCPI0_0(%rip), %ymm0, %ymm6
	vbroadcastsd	%xmm2, %ymm7
	subq	%rax, %rdx
	vbroadcastsd	.LCPI0_4(%rip), %ymm8
	vpbroadcastq	.LCPI0_1(%rip), %ymm9
	.p2align	4
.LBB0_12:
	vextracti128	$1, %ymm6, %xmm0
	vpextrq	$1, %xmm0, %rcx
	vxorps	%xmm13, %xmm13, %xmm13
	vcvtsi2sd	%rcx, %xmm13, %xmm10
	vmovq	%xmm0, %rcx
	vxorps	%xmm13, %xmm13, %xmm13
	vcvtsi2sd	%rcx, %xmm13, %xmm0
	vunpcklpd	%xmm10, %xmm0, %xmm0
	vpextrq	$1, %xmm6, %rcx
	vxorps	%xmm13, %xmm13, %xmm13
	vcvtsi2sd	%rcx, %xmm13, %xmm11
	vmovq	%xmm6, %rcx
	vxorps	%xmm13, %xmm13, %xmm13
	vcvtsi2sd	%rcx, %xmm13, %xmm10
	vunpcklpd	%xmm11, %xmm10, %xmm10
	vinsertf128	$1, %xmm0, %ymm10, %ymm0
	vaddpd	%ymm0, %ymm8, %ymm0
	vfmadd213pd	%ymm5, %ymm4, %ymm0
	vmulpd	%ymm0, %ymm7, %ymm10
	vmulpd	%ymm0, %ymm10, %ymm0
	vfmadd231pd	%ymm0, %ymm4, %ymm1
	vpaddq	%ymm6, %ymm9, %ymm6
	addq	$4, %rdx
	jne	.LBB0_12
	vextractf128	$1, %ymm1, %xmm0
	vaddpd	%xmm0, %xmm1, %xmm0
	vshufpd	$1, %xmm0, %xmm0, %xmm1
	vaddsd	%xmm1, %xmm0, %xmm1
	cmpq	%rax, %rdi
	je	.LBB0_16
.LBB0_14:
	vmovsd	.LCPI0_4(%rip), %xmm4
	.p2align	4
.LBB0_15:
	vxorps	%xmm9, %xmm9, %xmm9
	vcvtsi2sd	%rax, %xmm9, %xmm0
	vaddsd	%xmm4, %xmm0, %xmm0
	vfmadd213sd	%xmm12, %xmm3, %xmm0
	vmulsd	%xmm0, %xmm2, %xmm5
	vmulsd	%xmm5, %xmm0, %xmm0
	vfmadd231sd	%xmm0, %xmm3, %xmm1
	incq	%rax
	cmpq	%rax, %rdi
	jne	.LBB0_15
.LBB0_16:
	addq	$40, %rsp
	vmovapd	%xmm1, %xmm0
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_integrate, .Lfunc_end0-k_integrate

	.section	".note.GNU-stack","",@progbits
