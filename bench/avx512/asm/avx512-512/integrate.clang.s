	.att_syntax
	.file	"expert.cpp"
	.section	.rodata,"a",@progbits
	.p2align	6, 0x0                          # -- Begin function k_integrate
.LCPI0_0:
	.quad	0                               # 0x0
	.quad	1                               # 0x1
	.quad	2                               # 0x2
	.quad	3                               # 0x3
	.quad	4                               # 0x4
	.quad	5                               # 0x5
	.quad	6                               # 0x6
	.quad	7                               # 0x7
.LCPI0_2:
	.quad	0x0000000000000000              # double 0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.section	.rodata.cst8,"aM",@progbits,8
	.p2align	3, 0x0
.LCPI0_1:
	.quad	0x8000000000000000              # double -0
.LCPI0_3:
	.quad	8                               # 0x8
.LCPI0_4:
	.quad	16                              # 0x10
.LCPI0_5:
	.quad	24                              # 0x18
.LCPI0_6:
	.quad	0x3fe0000000000000              # double 0.5
.LCPI0_7:
	.quad	32                              # 0x20
.LCPI0_10:
	.quad	4                               # 0x4
	.section	.rodata.cst32,"aM",@progbits,32
	.p2align	5, 0x0
.LCPI0_8:
	.zero	8
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
.LCPI0_9:
	.quad	0                               # 0x0
	.quad	1                               # 0x1
	.quad	2                               # 0x2
	.quad	3                               # 0x3
	.text
	.globl	k_integrate
	.p2align	4
	.type	k_integrate,@function
k_integrate:                            # @k_integrate
# %bb.0:
	testq	%rdi, %rdi
	jle	.LBB0_1
# %bb.2:
	vcvtsi2sd	%rdi, %xmm15, %xmm3
	vsubsd	%xmm0, %xmm1, %xmm1
	vdivsd	%xmm3, %xmm1, %xmm1
	cmpq	$4, %rdi
	jae	.LBB0_4
# %bb.3:
	vxorpd	%xmm3, %xmm3, %xmm3
	xorl	%eax, %eax
	jmp	.LBB0_13
.LBB0_1:
	vxorps	%xmm0, %xmm0, %xmm0
	retq
.LBB0_4:
	movabsq	$9223372036854775776, %rcx      # imm = 0x7FFFFFFFFFFFFFE0
	cmpq	$32, %rdi
	jae	.LBB0_6
# %bb.5:
	vxorpd	%xmm3, %xmm3, %xmm3
	xorl	%eax, %eax
	jmp	.LBB0_10
.LBB0_6:
	vbroadcastsd	.LCPI0_1(%rip), %zmm6   # zmm6 = [-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	vbroadcastsd	.LCPI0_6(%rip), %zmm10  # zmm10 = [5.0E-1,5.0E-1,5.0E-1,5.0E-1,5.0E-1,5.0E-1,5.0E-1,5.0E-1]
	vmovdqa64	.LCPI0_0(%rip), %zmm8   # zmm8 = [0,1,2,3,4,5,6,7]
	vmovapd	.LCPI0_2(%rip), %zmm7           # zmm7 = [0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	vpbroadcastq	.LCPI0_3(%rip), %zmm9   # zmm9 = [8,8,8,8,8,8,8,8]
	vpbroadcastq	.LCPI0_4(%rip), %zmm11  # zmm11 = [16,16,16,16,16,16,16,16]
	vpbroadcastq	.LCPI0_5(%rip), %zmm12  # zmm12 = [24,24,24,24,24,24,24,24]
	vpbroadcastq	.LCPI0_7(%rip), %zmm13  # zmm13 = [32,32,32,32,32,32,32,32]
	vbroadcastsd	%xmm1, %zmm3
	vbroadcastsd	%xmm0, %zmm4
	vbroadcastsd	%xmm2, %zmm5
	movq	%rdi, %rax
	andq	%rcx, %rax
	movq	%rax, %rdx
	vmovapd	%zmm6, %zmm14
	vmovapd	%zmm6, %zmm15
	.p2align	4
.LBB0_7:                                # =>This Inner Loop Header: Depth=1
	vpaddq	%zmm9, %zmm8, %zmm17
	vpaddq	%zmm11, %zmm8, %zmm18
	vpaddq	%zmm12, %zmm8, %zmm19
	vcvtqq2pd	%zmm8, %zmm16
	vpaddq	%zmm13, %zmm8, %zmm8
	addq	$-32, %rdx
	vcvtqq2pd	%zmm17, %zmm17
	vcvtqq2pd	%zmm18, %zmm18
	vcvtqq2pd	%zmm19, %zmm19
	vaddpd	%zmm10, %zmm16, %zmm16
	vaddpd	%zmm10, %zmm17, %zmm17
	vaddpd	%zmm10, %zmm18, %zmm18
	vaddpd	%zmm10, %zmm19, %zmm19
	vfmadd213pd	%zmm4, %zmm3, %zmm16    # zmm16 = (zmm3 * zmm16) + zmm4
	vfmadd213pd	%zmm4, %zmm3, %zmm17    # zmm17 = (zmm3 * zmm17) + zmm4
	vfmadd213pd	%zmm4, %zmm3, %zmm18    # zmm18 = (zmm3 * zmm18) + zmm4
	vfmadd213pd	%zmm4, %zmm3, %zmm19    # zmm19 = (zmm3 * zmm19) + zmm4
	vmulpd	%zmm16, %zmm5, %zmm20
	vmulpd	%zmm17, %zmm5, %zmm21
	vmulpd	%zmm18, %zmm5, %zmm22
	vmulpd	%zmm19, %zmm5, %zmm23
	vmulpd	%zmm20, %zmm16, %zmm16
	vmulpd	%zmm21, %zmm17, %zmm17
	vmulpd	%zmm22, %zmm18, %zmm18
	vmulpd	%zmm23, %zmm19, %zmm19
	vfmadd231pd	%zmm16, %zmm3, %zmm7    # zmm7 = (zmm3 * zmm16) + zmm7
	vfmadd231pd	%zmm17, %zmm3, %zmm6    # zmm6 = (zmm3 * zmm17) + zmm6
	vfmadd231pd	%zmm18, %zmm3, %zmm14   # zmm14 = (zmm3 * zmm18) + zmm14
	vfmadd231pd	%zmm19, %zmm3, %zmm15   # zmm15 = (zmm3 * zmm19) + zmm15
	jne	.LBB0_7
# %bb.8:
	vaddpd	%zmm7, %zmm6, %zmm3
	vaddpd	%zmm3, %zmm14, %zmm3
	vaddpd	%zmm3, %zmm15, %zmm3
	vshufpd	$1, %xmm3, %xmm3, %xmm4         # xmm4 = xmm3[1,0]
	vextractf128	$1, %ymm3, %xmm5
	vaddsd	%xmm4, %xmm3, %xmm4
	vaddsd	%xmm5, %xmm4, %xmm4
	vshufpd	$1, %xmm5, %xmm5, %xmm5         # xmm5 = xmm5[1,0]
	vaddsd	%xmm5, %xmm4, %xmm4
	vextractf32x4	$2, %zmm3, %xmm5
	vextractf32x4	$3, %zmm3, %xmm3
	vaddsd	%xmm5, %xmm4, %xmm4
	vshufpd	$1, %xmm5, %xmm5, %xmm5         # xmm5 = xmm5[1,0]
	vaddsd	%xmm5, %xmm4, %xmm4
	vaddsd	%xmm3, %xmm4, %xmm4
	vshufpd	$1, %xmm3, %xmm3, %xmm3         # xmm3 = xmm3[1,0]
	vaddsd	%xmm3, %xmm4, %xmm3
	cmpq	%rax, %rdi
	je	.LBB0_15
# %bb.9:
	testb	$28, %dil
	je	.LBB0_13
.LBB0_10:
	vbroadcastsd	.LCPI0_6(%rip), %ymm8   # ymm8 = [5.0E-1,5.0E-1,5.0E-1,5.0E-1]
	movq	%rax, %rdx
	vpbroadcastq	%rdx, %ymm7
	vblendpd	$14, .LCPI0_8(%rip), %ymm3, %ymm3 # ymm3 = ymm3[0],mem[1,2,3]
	vpor	.LCPI0_9(%rip), %ymm7, %ymm7
	vpbroadcastq	.LCPI0_10(%rip), %ymm9  # ymm9 = [4,4,4,4]
	addq	$28, %rcx
	vbroadcastsd	%xmm1, %ymm4
	vbroadcastsd	%xmm0, %ymm5
	vbroadcastsd	%xmm2, %ymm6
	movq	%rcx, %rax
	andq	%rdi, %rax
	subq	%rax, %rdx
	.p2align	4
.LBB0_11:                               # =>This Inner Loop Header: Depth=1
	vcvtqq2pd	%ymm7, %ymm10
	vpaddq	%ymm7, %ymm9, %ymm7
	addq	$4, %rdx
	vaddpd	%ymm8, %ymm10, %ymm10
	vfmadd213pd	%ymm5, %ymm4, %ymm10    # ymm10 = (ymm4 * ymm10) + ymm5
	vmulpd	%ymm6, %ymm10, %ymm11
	vmulpd	%ymm11, %ymm10, %ymm10
	vfmadd231pd	%ymm10, %ymm4, %ymm3    # ymm3 = (ymm4 * ymm10) + ymm3
	jne	.LBB0_11
# %bb.12:
	vshufpd	$1, %xmm3, %xmm3, %xmm4         # xmm4 = xmm3[1,0]
	vaddsd	%xmm4, %xmm3, %xmm4
	vextractf128	$1, %ymm3, %xmm3
	vaddsd	%xmm3, %xmm4, %xmm4
	vshufpd	$1, %xmm3, %xmm3, %xmm3         # xmm3 = xmm3[1,0]
	vaddsd	%xmm3, %xmm4, %xmm3
	cmpq	%rax, %rdi
	je	.LBB0_15
.LBB0_13:
	vmovsd	.LCPI0_6(%rip), %xmm4           # xmm4 = [5.0E-1,0.0E+0]
	.p2align	4
.LBB0_14:                               # =>This Inner Loop Header: Depth=1
	vcvtsi2sd	%rax, %xmm31, %xmm5
	incq	%rax
	vaddsd	%xmm4, %xmm5, %xmm5
	vfmadd213sd	%xmm0, %xmm1, %xmm5     # xmm5 = (xmm1 * xmm5) + xmm0
	vmulsd	%xmm5, %xmm2, %xmm6
	vmulsd	%xmm6, %xmm5, %xmm5
	vfmadd231sd	%xmm5, %xmm1, %xmm3     # xmm3 = (xmm1 * xmm5) + xmm3
	cmpq	%rax, %rdi
	jne	.LBB0_14
.LBB0_15:
	vxorpd	%xmm0, %xmm0, %xmm0
	vaddsd	%xmm0, %xmm3, %xmm0
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_integrate, .Lfunc_end0-k_integrate
                                        # -- End function
	.section	".note.GNU-stack","",@progbits
