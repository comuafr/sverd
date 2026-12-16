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
	subq	$40, %rsp
	vmovapd	%xmm0, %xmm12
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
	vmovapd	%xmm12, -128(%rsp)              # 16-byte Spill
	vbroadcastsd	%xmm12, %ymm4
	vmovapd	%xmm2, -112(%rsp)               # 16-byte Spill
	vbroadcastsd	%xmm2, %ymm5
	vmovdqa	.LCPI0_0(%rip), %ymm7           # ymm7 = [0,1,2,3]
	vbroadcastsd	.LCPI0_1(%rip), %ymm6   # ymm6 = [-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	vmovapd	.LCPI0_2(%rip), %ymm8           # ymm8 = [0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	vbroadcastsd	.LCPI0_3(%rip), %ymm0   # ymm0 = [4,4,4,4]
	vmovups	%ymm0, (%rsp)                   # 32-byte Spill
	vbroadcastsd	.LCPI0_4(%rip), %ymm0   # ymm0 = [8,8,8,8]
	vmovups	%ymm0, -32(%rsp)                # 32-byte Spill
	vbroadcastsd	.LCPI0_5(%rip), %ymm0   # ymm0 = [12,12,12,12]
	vmovups	%ymm0, -64(%rsp)                # 32-byte Spill
	vbroadcastsd	.LCPI0_7(%rip), %ymm0   # ymm0 = [16,16,16,16]
	vmovupd	%ymm0, -96(%rsp)                # 32-byte Spill
	movq	%rax, %rdx
	vmovapd	%ymm6, %ymm14
	vmovapd	%ymm6, %ymm15
	.p2align	4
.LBB0_7:                                # =>This Inner Loop Header: Depth=1
	vpaddq	(%rsp), %ymm7, %ymm13           # 32-byte Folded Reload
	vpaddq	-32(%rsp), %ymm7, %ymm10        # 32-byte Folded Reload
	vextracti128	$1, %ymm7, %xmm11
	vpextrq	$1, %xmm11, %rsi
	vpaddq	-64(%rsp), %ymm7, %ymm9         # 32-byte Folded Reload
	vcvtsi2sd	%rsi, %xmm1, %xmm12
	vmovq	%xmm11, %rsi
	vcvtsi2sd	%rsi, %xmm1, %xmm11
	vpextrq	$1, %xmm7, %rsi
	vunpcklpd	%xmm12, %xmm11, %xmm11  # xmm11 = xmm11[0],xmm12[0]
	vcvtsi2sd	%rsi, %xmm1, %xmm12
	vmovq	%xmm7, %rsi
	vcvtsi2sd	%rsi, %xmm1, %xmm2
	vunpcklpd	%xmm12, %xmm2, %xmm2    # xmm2 = xmm2[0],xmm12[0]
	vextracti128	$1, %ymm13, %xmm12
	vpextrq	$1, %xmm12, %rsi
	vcvtsi2sd	%rsi, %xmm1, %xmm0
	vinsertf128	$1, %xmm11, %ymm2, %ymm11
	vmovq	%xmm12, %rsi
	vcvtsi2sd	%rsi, %xmm1, %xmm2
	vpextrq	$1, %xmm13, %rsi
	vcvtsi2sd	%rsi, %xmm1, %xmm12
	vunpcklpd	%xmm0, %xmm2, %xmm0     # xmm0 = xmm2[0],xmm0[0]
	vmovq	%xmm13, %rsi
	vcvtsi2sd	%rsi, %xmm1, %xmm2
	vunpcklpd	%xmm12, %xmm2, %xmm2    # xmm2 = xmm2[0],xmm12[0]
	vextracti128	$1, %ymm10, %xmm12
	vpextrq	$1, %xmm12, %rsi
	vinsertf128	$1, %xmm0, %ymm2, %ymm0
	vcvtsi2sd	%rsi, %xmm1, %xmm2
	vmovq	%xmm12, %rsi
	vcvtsi2sd	%rsi, %xmm1, %xmm12
	vpextrq	$1, %xmm10, %rsi
	vunpcklpd	%xmm2, %xmm12, %xmm2    # xmm2 = xmm12[0],xmm2[0]
	vcvtsi2sd	%rsi, %xmm1, %xmm12
	vmovq	%xmm10, %rsi
	vcvtsi2sd	%rsi, %xmm1, %xmm10
	vunpcklpd	%xmm12, %xmm10, %xmm10  # xmm10 = xmm10[0],xmm12[0]
	vextracti128	$1, %ymm9, %xmm12
	vpextrq	$1, %xmm12, %rsi
	vcvtsi2sd	%rsi, %xmm1, %xmm13
	vinsertf128	$1, %xmm2, %ymm10, %ymm2
	vmovq	%xmm12, %rsi
	vcvtsi2sd	%rsi, %xmm1, %xmm10
	vpextrq	$1, %xmm9, %rsi
	vcvtsi2sd	%rsi, %xmm1, %xmm12
	vunpcklpd	%xmm13, %xmm10, %xmm10  # xmm10 = xmm10[0],xmm13[0]
	vmovq	%xmm9, %rsi
	vcvtsi2sd	%rsi, %xmm1, %xmm9
	vunpcklpd	%xmm12, %xmm9, %xmm9    # xmm9 = xmm9[0],xmm12[0]
	vinsertf128	$1, %xmm10, %ymm9, %ymm9
	vbroadcastsd	.LCPI0_6(%rip), %ymm12  # ymm12 = [5.0E-1,5.0E-1,5.0E-1,5.0E-1]
	vaddpd	%ymm12, %ymm11, %ymm10
	vaddpd	%ymm0, %ymm12, %ymm0
	vaddpd	%ymm2, %ymm12, %ymm2
	vaddpd	%ymm12, %ymm9, %ymm9
	vfmadd213pd	%ymm4, %ymm3, %ymm10    # ymm10 = (ymm3 * ymm10) + ymm4
	vfmadd213pd	%ymm4, %ymm3, %ymm0     # ymm0 = (ymm3 * ymm0) + ymm4
	vfmadd213pd	%ymm4, %ymm3, %ymm2     # ymm2 = (ymm3 * ymm2) + ymm4
	vfmadd213pd	%ymm4, %ymm3, %ymm9     # ymm9 = (ymm3 * ymm9) + ymm4
	vmulpd	%ymm5, %ymm10, %ymm11
	vmulpd	%ymm11, %ymm10, %ymm10
	vmulpd	%ymm0, %ymm5, %ymm11
	vmulpd	%ymm0, %ymm11, %ymm0
	vmulpd	%ymm2, %ymm5, %ymm11
	vmulpd	%ymm2, %ymm11, %ymm2
	vmulpd	%ymm5, %ymm9, %ymm11
	vmulpd	%ymm11, %ymm9, %ymm9
	vfmadd231pd	%ymm10, %ymm3, %ymm8    # ymm8 = (ymm3 * ymm10) + ymm8
	vfmadd231pd	%ymm0, %ymm3, %ymm6     # ymm6 = (ymm3 * ymm0) + ymm6
	vfmadd231pd	%ymm2, %ymm3, %ymm14    # ymm14 = (ymm3 * ymm2) + ymm14
	vfmadd231pd	%ymm9, %ymm3, %ymm15    # ymm15 = (ymm3 * ymm9) + ymm15
	vpaddq	-96(%rsp), %ymm7, %ymm7         # 32-byte Folded Reload
	addq	$-16, %rdx
	jne	.LBB0_7
# %bb.8:
	vaddpd	%ymm6, %ymm8, %ymm0
	vaddpd	%ymm0, %ymm14, %ymm0
	vaddpd	%ymm0, %ymm15, %ymm0
	vshufpd	$1, %xmm0, %xmm0, %xmm2         # xmm2 = xmm0[1,0]
	vaddsd	%xmm2, %xmm0, %xmm2
	vextractf128	$1, %ymm0, %xmm0
	vaddsd	%xmm0, %xmm2, %xmm2
	vshufpd	$1, %xmm0, %xmm0, %xmm0         # xmm0 = xmm0[1,0]
	vaddsd	%xmm0, %xmm2, %xmm3
	cmpq	%rax, %rdi
	je	.LBB0_15
# %bb.9:
	testb	$12, %dil
	vmovapd	-112(%rsp), %xmm2               # 16-byte Reload
	vmovapd	-128(%rsp), %xmm12              # 16-byte Reload
	je	.LBB0_13
.LBB0_10:
	movq	%rax, %rdx
	addq	$12, %rcx
	movq	%rcx, %rax
	andq	%rdi, %rax
	vblendpd	$14, .LCPI0_8(%rip), %ymm3, %ymm3 # ymm3 = ymm3[0],mem[1,2,3]
	vbroadcastsd	%xmm1, %ymm4
	vbroadcastsd	%xmm12, %ymm5
	vmovq	%rdx, %xmm0
	vpbroadcastq	%xmm0, %ymm0
	vpor	.LCPI0_0(%rip), %ymm0, %ymm6
	vbroadcastsd	%xmm2, %ymm7
	subq	%rax, %rdx
	vbroadcastsd	.LCPI0_6(%rip), %ymm8   # ymm8 = [5.0E-1,5.0E-1,5.0E-1,5.0E-1]
	vpbroadcastq	.LCPI0_3(%rip), %ymm9   # ymm9 = [4,4,4,4]
	.p2align	4
.LBB0_11:                               # =>This Inner Loop Header: Depth=1
	vextracti128	$1, %ymm6, %xmm0
	vpextrq	$1, %xmm0, %rcx
	vxorps	%xmm13, %xmm13, %xmm13
	vcvtsi2sd	%rcx, %xmm13, %xmm10
	vmovq	%xmm0, %rcx
	vxorps	%xmm13, %xmm13, %xmm13
	vcvtsi2sd	%rcx, %xmm13, %xmm0
	vunpcklpd	%xmm10, %xmm0, %xmm0    # xmm0 = xmm0[0],xmm10[0]
	vpextrq	$1, %xmm6, %rcx
	vxorps	%xmm13, %xmm13, %xmm13
	vcvtsi2sd	%rcx, %xmm13, %xmm11
	vmovq	%xmm6, %rcx
	vxorps	%xmm13, %xmm13, %xmm13
	vcvtsi2sd	%rcx, %xmm13, %xmm10
	vunpcklpd	%xmm11, %xmm10, %xmm10  # xmm10 = xmm10[0],xmm11[0]
	vinsertf128	$1, %xmm0, %ymm10, %ymm0
	vaddpd	%ymm0, %ymm8, %ymm0
	vfmadd213pd	%ymm5, %ymm4, %ymm0     # ymm0 = (ymm4 * ymm0) + ymm5
	vmulpd	%ymm0, %ymm7, %ymm10
	vmulpd	%ymm0, %ymm10, %ymm0
	vfmadd231pd	%ymm0, %ymm4, %ymm3     # ymm3 = (ymm4 * ymm0) + ymm3
	vpaddq	%ymm6, %ymm9, %ymm6
	addq	$4, %rdx
	jne	.LBB0_11
# %bb.12:
	vshufpd	$1, %xmm3, %xmm3, %xmm0         # xmm0 = xmm3[1,0]
	vaddsd	%xmm0, %xmm3, %xmm0
	vextractf128	$1, %ymm3, %xmm3
	vaddsd	%xmm3, %xmm0, %xmm0
	vshufpd	$1, %xmm3, %xmm3, %xmm3         # xmm3 = xmm3[1,0]
	vaddsd	%xmm3, %xmm0, %xmm3
	cmpq	%rax, %rdi
	je	.LBB0_15
.LBB0_13:
	vmovsd	.LCPI0_6(%rip), %xmm4           # xmm4 = [5.0E-1,0.0E+0]
	.p2align	4
.LBB0_14:                               # =>This Inner Loop Header: Depth=1
	vxorps	%xmm13, %xmm13, %xmm13
	vcvtsi2sd	%rax, %xmm13, %xmm0
	vaddsd	%xmm4, %xmm0, %xmm0
	vfmadd213sd	%xmm12, %xmm1, %xmm0    # xmm0 = (xmm1 * xmm0) + xmm12
	vmulsd	%xmm0, %xmm2, %xmm5
	vmulsd	%xmm5, %xmm0, %xmm0
	vfmadd231sd	%xmm0, %xmm1, %xmm3     # xmm3 = (xmm1 * xmm0) + xmm3
	incq	%rax
	cmpq	%rax, %rdi
	jne	.LBB0_14
.LBB0_15:
	vxorpd	%xmm0, %xmm0, %xmm0
	vaddsd	%xmm0, %xmm3, %xmm0
	addq	$40, %rsp
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_integrate, .Lfunc_end0-k_integrate
                                        # -- End function
	.section	".note.GNU-stack","",@progbits
