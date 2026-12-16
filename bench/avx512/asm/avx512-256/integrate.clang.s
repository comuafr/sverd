	.att_syntax
	.file	"expert.cpp"
	.section	.rodata.cst32,"aM",@progbits,32
	.p2align	5, 0x0                          # -- Begin function k_integrate
.LCPI0_0:
	.quad	0                               # 0x0
	.quad	1                               # 0x1
	.quad	2                               # 0x2
	.quad	3                               # 0x3
.LCPI0_2:
	.quad	0x0000000000000000              # double 0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
.LCPI0_8:
	.zero	8
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.section	.rodata.cst8,"aM",@progbits,8
	.p2align	3, 0x0
.LCPI0_1:
	.quad	0x8000000000000000              # double -0
.LCPI0_3:
	.quad	4                               # 0x4
.LCPI0_4:
	.quad	8                               # 0x8
.LCPI0_5:
	.quad	12                              # 0xc
.LCPI0_6:
	.quad	0x3fe0000000000000              # double 0.5
.LCPI0_7:
	.quad	16                              # 0x10
	.text
	.globl	k_integrate
	.p2align	4
	.type	k_integrate,@function
k_integrate:                            # @k_integrate
# %bb.0:
	testq	%rdi, %rdi
	jle	.LBB0_1
# %bb.2:
	vsubsd	%xmm0, %xmm1, %xmm1
	vcvtsi2sd	%rdi, %xmm15, %xmm3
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
	movabsq	$9223372036854775792, %rcx      # imm = 0x7FFFFFFFFFFFFFF0
	cmpq	$16, %rdi
	jae	.LBB0_6
# %bb.5:
	vxorpd	%xmm3, %xmm3, %xmm3
	xorl	%eax, %eax
	jmp	.LBB0_10
.LBB0_6:
	movq	%rdi, %rax
	andq	%rcx, %rax
	vbroadcastsd	%xmm1, %ymm3
	vbroadcastsd	%xmm0, %ymm4
	vbroadcastsd	%xmm2, %ymm5
	vmovdqa	.LCPI0_0(%rip), %ymm7           # ymm7 = [0,1,2,3]
	vbroadcastsd	.LCPI0_1(%rip), %ymm6   # ymm6 = [-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	vmovapd	.LCPI0_2(%rip), %ymm8           # ymm8 = [0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	vpbroadcastq	.LCPI0_3(%rip), %ymm9   # ymm9 = [4,4,4,4]
	vpbroadcastq	.LCPI0_4(%rip), %ymm10  # ymm10 = [8,8,8,8]
	vpbroadcastq	.LCPI0_5(%rip), %ymm11  # ymm11 = [12,12,12,12]
	vbroadcastsd	.LCPI0_6(%rip), %ymm12  # ymm12 = [5.0E-1,5.0E-1,5.0E-1,5.0E-1]
	vpbroadcastq	.LCPI0_7(%rip), %ymm13  # ymm13 = [16,16,16,16]
	movq	%rax, %rdx
	vmovapd	%ymm6, %ymm14
	vmovapd	%ymm6, %ymm15
	.p2align	4
.LBB0_7:                                # =>This Inner Loop Header: Depth=1
	vpaddq	%ymm9, %ymm7, %ymm16
	vpaddq	%ymm10, %ymm7, %ymm17
	vpaddq	%ymm11, %ymm7, %ymm18
	vcvtqq2pd	%ymm7, %ymm19
	vcvtqq2pd	%ymm16, %ymm16
	vcvtqq2pd	%ymm17, %ymm17
	vcvtqq2pd	%ymm18, %ymm18
	vaddpd	%ymm12, %ymm19, %ymm19
	vaddpd	%ymm12, %ymm16, %ymm16
	vaddpd	%ymm12, %ymm17, %ymm17
	vaddpd	%ymm12, %ymm18, %ymm18
	vfmadd213pd	%ymm4, %ymm3, %ymm19    # ymm19 = (ymm3 * ymm19) + ymm4
	vfmadd213pd	%ymm4, %ymm3, %ymm16    # ymm16 = (ymm3 * ymm16) + ymm4
	vfmadd213pd	%ymm4, %ymm3, %ymm17    # ymm17 = (ymm3 * ymm17) + ymm4
	vfmadd213pd	%ymm4, %ymm3, %ymm18    # ymm18 = (ymm3 * ymm18) + ymm4
	vmulpd	%ymm19, %ymm5, %ymm20
	vmulpd	%ymm16, %ymm5, %ymm21
	vmulpd	%ymm17, %ymm5, %ymm22
	vmulpd	%ymm18, %ymm5, %ymm23
	vmulpd	%ymm20, %ymm19, %ymm19
	vmulpd	%ymm21, %ymm16, %ymm16
	vmulpd	%ymm22, %ymm17, %ymm17
	vmulpd	%ymm23, %ymm18, %ymm18
	vfmadd231pd	%ymm19, %ymm3, %ymm8    # ymm8 = (ymm3 * ymm19) + ymm8
	vfmadd231pd	%ymm16, %ymm3, %ymm6    # ymm6 = (ymm3 * ymm16) + ymm6
	vfmadd231pd	%ymm17, %ymm3, %ymm14   # ymm14 = (ymm3 * ymm17) + ymm14
	vfmadd231pd	%ymm18, %ymm3, %ymm15   # ymm15 = (ymm3 * ymm18) + ymm15
	vpaddq	%ymm7, %ymm13, %ymm7
	addq	$-16, %rdx
	jne	.LBB0_7
# %bb.8:
	vaddpd	%ymm6, %ymm8, %ymm3
	vaddpd	%ymm3, %ymm14, %ymm3
	vaddpd	%ymm3, %ymm15, %ymm3
	vshufpd	$1, %xmm3, %xmm3, %xmm4         # xmm4 = xmm3[1,0]
	vaddsd	%xmm4, %xmm3, %xmm4
	vextractf128	$1, %ymm3, %xmm3
	vaddsd	%xmm3, %xmm4, %xmm4
	vshufpd	$1, %xmm3, %xmm3, %xmm3         # xmm3 = xmm3[1,0]
	vaddsd	%xmm3, %xmm4, %xmm3
	cmpq	%rax, %rdi
	je	.LBB0_15
# %bb.9:
	testb	$12, %dil
	je	.LBB0_13
.LBB0_10:
	movq	%rax, %rdx
	addq	$12, %rcx
	movq	%rcx, %rax
	vblendpd	$14, .LCPI0_8(%rip), %ymm3, %ymm3 # ymm3 = ymm3[0],mem[1,2,3]
	andq	%rdi, %rax
	vbroadcastsd	%xmm1, %ymm4
	vbroadcastsd	%xmm0, %ymm5
	vpbroadcastq	%rdx, %ymm6
	vpor	.LCPI0_0(%rip), %ymm6, %ymm6
	vbroadcastsd	%xmm2, %ymm7
	subq	%rax, %rdx
	vbroadcastsd	.LCPI0_6(%rip), %ymm8   # ymm8 = [5.0E-1,5.0E-1,5.0E-1,5.0E-1]
	vpbroadcastq	.LCPI0_3(%rip), %ymm9   # ymm9 = [4,4,4,4]
	.p2align	4
.LBB0_11:                               # =>This Inner Loop Header: Depth=1
	vcvtqq2pd	%ymm6, %ymm10
	vaddpd	%ymm8, %ymm10, %ymm10
	vfmadd213pd	%ymm5, %ymm4, %ymm10    # ymm10 = (ymm4 * ymm10) + ymm5
	vmulpd	%ymm7, %ymm10, %ymm11
	vmulpd	%ymm11, %ymm10, %ymm10
	vfmadd231pd	%ymm10, %ymm4, %ymm3    # ymm3 = (ymm4 * ymm10) + ymm3
	vpaddq	%ymm6, %ymm9, %ymm6
	addq	$4, %rdx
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
	vaddsd	%xmm4, %xmm5, %xmm5
	vfmadd213sd	%xmm0, %xmm1, %xmm5     # xmm5 = (xmm1 * xmm5) + xmm0
	vmulsd	%xmm5, %xmm2, %xmm6
	vmulsd	%xmm6, %xmm5, %xmm5
	vfmadd231sd	%xmm5, %xmm1, %xmm3     # xmm3 = (xmm1 * xmm5) + xmm3
	incq	%rax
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
