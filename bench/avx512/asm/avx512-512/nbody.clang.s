	.att_syntax
	.file	"expert.cpp"
	.section	.rodata.cst8,"aM",@progbits,8
	.p2align	3, 0x0                          # -- Begin function k_nbody
.LCPI0_0:
	.quad	0x8000000000000000              # double -0
.LCPI0_2:
	.quad	0x3eb0c6f7a0b5ed8d              # double 9.9999999999999995E-7
	.section	.rodata,"a",@progbits
	.p2align	6, 0x0
.LCPI0_1:
	.quad	0x0000000000000000              # double 0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.text
	.globl	k_nbody
	.p2align	4
	.type	k_nbody,@function
k_nbody:                                # @k_nbody
# %bb.0:
	testq	%rdi, %rdi
	jle	.LBB0_16
# %bb.1:
	pushq	%r15
	pushq	%r14
	pushq	%r12
	pushq	%rbx
	vbroadcastsd	.LCPI0_0(%rip), %ymm0   # ymm0 = [-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	vbroadcastsd	.LCPI0_2(%rip), %ymm1   # ymm1 = [9.9999999999999995E-7,9.9999999999999995E-7,9.9999999999999995E-7,9.9999999999999995E-7]
	vbroadcastsd	.LCPI0_0(%rip), %zmm2   # zmm2 = [-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	vbroadcastsd	.LCPI0_2(%rip), %zmm6   # zmm6 = [9.9999999999999995E-7,9.9999999999999995E-7,9.9999999999999995E-7,9.9999999999999995E-7,9.9999999999999995E-7,9.9999999999999995E-7,9.9999999999999995E-7,9.9999999999999995E-7]
	vmovsd	.LCPI0_2(%rip), %xmm3           # xmm3 = [9.9999999999999995E-7,0.0E+0]
	vmovapd	.LCPI0_1(%rip), %zmm5           # zmm5 = [0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	movq	48(%rsp), %rax
	movq	40(%rsp), %r10
	movabsq	$9223372036854775792, %r11      # imm = 0x7FFFFFFFFFFFFFF0
	movq	%rdi, %rbx
	xorl	%r14d, %r14d
	vxorpd	%xmm4, %xmm4, %xmm4
	andq	%r11, %rbx
	orq	$12, %r11
	andq	%rdi, %r11
	jmp	.LBB0_2
	.p2align	4
.LBB0_14:                               #   in Loop: Header=BB0_2 Depth=1
	vaddsd	%xmm4, %xmm12, %xmm7
	vaddsd	%xmm4, %xmm11, %xmm8
	vaddsd	%xmm4, %xmm10, %xmm9
	vmovsd	%xmm7, (%r9,%r14,8)
	vmovsd	%xmm8, (%r10,%r14,8)
	vmovsd	%xmm9, (%rax,%r14,8)
	incq	%r14
	cmpq	%rdi, %r14
	je	.LBB0_15
.LBB0_2:                                # =>This Loop Header: Depth=1
                                        #     Child Loop BB0_8 Depth 2
                                        #     Child Loop BB0_12 Depth 2
                                        #     Child Loop BB0_4 Depth 2
	vmovsd	(%rsi,%r14,8), %xmm7            # xmm7 = mem[0],zero
	vmovsd	(%rdx,%r14,8), %xmm8            # xmm8 = mem[0],zero
	vmovsd	(%rcx,%r14,8), %xmm9            # xmm9 = mem[0],zero
	cmpq	$4, %rdi
	jae	.LBB0_5
# %bb.3:                                #   in Loop: Header=BB0_2 Depth=1
	xorl	%r12d, %r12d
	vxorpd	%xmm10, %xmm10, %xmm10
	vxorpd	%xmm11, %xmm11, %xmm11
	vxorpd	%xmm12, %xmm12, %xmm12
	jmp	.LBB0_4
	.p2align	4
.LBB0_5:                                #   in Loop: Header=BB0_2 Depth=1
	cmpq	$16, %rdi
	jae	.LBB0_7
# %bb.6:                                #   in Loop: Header=BB0_2 Depth=1
	vxorpd	%xmm10, %xmm10, %xmm10
	xorl	%r15d, %r15d
	vxorpd	%xmm11, %xmm11, %xmm11
	vxorpd	%xmm12, %xmm12, %xmm12
	jmp	.LBB0_11
	.p2align	4
.LBB0_7:                                #   in Loop: Header=BB0_2 Depth=1
	vbroadcastsd	%xmm7, %zmm10
	vbroadcastsd	%xmm8, %zmm15
	vbroadcastsd	%xmm9, %zmm16
	xorl	%r15d, %r15d
	vmovapd	%zmm5, %zmm17
	vmovapd	%zmm2, %zmm18
	vmovapd	%zmm5, %zmm11
	vmovapd	%zmm2, %zmm14
	vmovapd	%zmm5, %zmm12
	vmovapd	%zmm2, %zmm13
	.p2align	4
.LBB0_8:                                #   Parent Loop BB0_2 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	vmovupd	(%rdx,%r15,8), %zmm21
	vmovupd	64(%rdx,%r15,8), %zmm22
	vmovupd	(%rsi,%r15,8), %zmm19
	vmovupd	64(%rsi,%r15,8), %zmm20
	vmovupd	(%rcx,%r15,8), %zmm23
	vmovupd	64(%rcx,%r15,8), %zmm24
	vmovupd	(%r8,%r15,8), %zmm27
	vmovupd	64(%r8,%r15,8), %zmm30
	addq	$16, %r15
	vsubpd	%zmm15, %zmm21, %zmm21
	vsubpd	%zmm15, %zmm22, %zmm22
	vsubpd	%zmm10, %zmm19, %zmm19
	vsubpd	%zmm10, %zmm20, %zmm20
	vsubpd	%zmm16, %zmm23, %zmm23
	vsubpd	%zmm16, %zmm24, %zmm24
	vmulpd	%zmm21, %zmm21, %zmm25
	vmulpd	%zmm22, %zmm22, %zmm26
	vfmadd231pd	%zmm19, %zmm19, %zmm25  # zmm25 = (zmm19 * zmm19) + zmm25
	vfmadd231pd	%zmm20, %zmm20, %zmm26  # zmm26 = (zmm20 * zmm20) + zmm26
	vfmadd231pd	%zmm23, %zmm23, %zmm25  # zmm25 = (zmm23 * zmm23) + zmm25
	vfmadd231pd	%zmm24, %zmm24, %zmm26  # zmm26 = (zmm24 * zmm24) + zmm26
	vaddpd	%zmm6, %zmm25, %zmm25
	vaddpd	%zmm6, %zmm26, %zmm26
	vsqrtpd	%zmm25, %zmm28
	vsqrtpd	%zmm26, %zmm29
	vmulpd	%zmm28, %zmm25, %zmm25
	vmulpd	%zmm29, %zmm26, %zmm26
	vdivpd	%zmm25, %zmm27, %zmm25
	vdivpd	%zmm26, %zmm30, %zmm26
	vfmadd231pd	%zmm19, %zmm25, %zmm12  # zmm12 = (zmm25 * zmm19) + zmm12
	vfmadd231pd	%zmm20, %zmm26, %zmm13  # zmm13 = (zmm26 * zmm20) + zmm13
	vfmadd231pd	%zmm21, %zmm25, %zmm11  # zmm11 = (zmm25 * zmm21) + zmm11
	vfmadd231pd	%zmm22, %zmm26, %zmm14  # zmm14 = (zmm26 * zmm22) + zmm14
	vfmadd231pd	%zmm23, %zmm25, %zmm17  # zmm17 = (zmm25 * zmm23) + zmm17
	vfmadd231pd	%zmm24, %zmm26, %zmm18  # zmm18 = (zmm26 * zmm24) + zmm18
	cmpq	%r15, %rbx
	jne	.LBB0_8
# %bb.9:                                #   in Loop: Header=BB0_2 Depth=1
	vaddpd	%zmm17, %zmm18, %zmm10
	vaddpd	%zmm11, %zmm14, %zmm11
	vaddpd	%zmm12, %zmm13, %zmm12
	vshufpd	$1, %xmm10, %xmm10, %xmm15      # xmm15 = xmm10[1,0]
	vextractf32x4	$1, %ymm10, %xmm16
	vshufpd	$1, %xmm11, %xmm11, %xmm14      # xmm14 = xmm11[1,0]
	vshufpd	$1, %xmm12, %xmm12, %xmm13      # xmm13 = xmm12[1,0]
	vaddsd	%xmm15, %xmm10, %xmm15
	vaddsd	%xmm14, %xmm11, %xmm14
	vaddsd	%xmm13, %xmm12, %xmm13
	vaddsd	%xmm16, %xmm15, %xmm15
	vshufpd	$1, %xmm16, %xmm16, %xmm16      # xmm16 = xmm16[1,0]
	vaddsd	%xmm16, %xmm15, %xmm15
	vextractf32x4	$2, %zmm10, %xmm16
	vextractf32x4	$3, %zmm10, %xmm10
	vaddsd	%xmm16, %xmm15, %xmm15
	vshufpd	$1, %xmm16, %xmm16, %xmm16      # xmm16 = xmm16[1,0]
	vaddsd	%xmm16, %xmm15, %xmm15
	vaddsd	%xmm10, %xmm15, %xmm15
	vshufpd	$1, %xmm10, %xmm10, %xmm10      # xmm10 = xmm10[1,0]
	vaddsd	%xmm10, %xmm15, %xmm10
	vextractf128	$1, %ymm11, %xmm15
	vaddsd	%xmm15, %xmm14, %xmm14
	vshufpd	$1, %xmm15, %xmm15, %xmm15      # xmm15 = xmm15[1,0]
	vaddsd	%xmm15, %xmm14, %xmm14
	vextractf32x4	$2, %zmm11, %xmm15
	vextractf32x4	$3, %zmm11, %xmm11
	vaddsd	%xmm15, %xmm14, %xmm14
	vshufpd	$1, %xmm15, %xmm15, %xmm15      # xmm15 = xmm15[1,0]
	vaddsd	%xmm15, %xmm14, %xmm14
	vaddsd	%xmm11, %xmm14, %xmm14
	vshufpd	$1, %xmm11, %xmm11, %xmm11      # xmm11 = xmm11[1,0]
	vaddsd	%xmm11, %xmm14, %xmm11
	vextractf128	$1, %ymm12, %xmm14
	vaddsd	%xmm14, %xmm13, %xmm13
	vshufpd	$1, %xmm14, %xmm14, %xmm14      # xmm14 = xmm14[1,0]
	vaddsd	%xmm14, %xmm13, %xmm13
	vextractf32x4	$2, %zmm12, %xmm14
	vextractf32x4	$3, %zmm12, %xmm12
	vaddsd	%xmm14, %xmm13, %xmm13
	vshufpd	$1, %xmm14, %xmm14, %xmm14      # xmm14 = xmm14[1,0]
	vaddsd	%xmm14, %xmm13, %xmm13
	vaddsd	%xmm12, %xmm13, %xmm13
	vshufpd	$1, %xmm12, %xmm12, %xmm12      # xmm12 = xmm12[1,0]
	vaddsd	%xmm12, %xmm13, %xmm12
	cmpq	%rbx, %rdi
	je	.LBB0_14
# %bb.10:                               #   in Loop: Header=BB0_2 Depth=1
	movq	%rbx, %r15
	movq	%rbx, %r12
	testb	$12, %dil
	je	.LBB0_4
.LBB0_11:                               #   in Loop: Header=BB0_2 Depth=1
	vbroadcastsd	%xmm7, %ymm13
	vbroadcastsd	%xmm8, %ymm14
	vbroadcastsd	%xmm9, %ymm15
	vblendpd	$1, %ymm10, %ymm0, %ymm10       # ymm10 = ymm10[0],ymm0[1,2,3]
	vblendpd	$1, %ymm11, %ymm0, %ymm11       # ymm11 = ymm11[0],ymm0[1,2,3]
	vblendpd	$1, %ymm12, %ymm0, %ymm12       # ymm12 = ymm12[0],ymm0[1,2,3]
	.p2align	4
.LBB0_12:                               #   Parent Loop BB0_2 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	vmovupd	(%rdx,%r15,8), %ymm17
	vmovupd	(%rsi,%r15,8), %ymm16
	vmovupd	(%rcx,%r15,8), %ymm18
	vmovupd	(%r8,%r15,8), %ymm20
	addq	$4, %r15
	vsubpd	%ymm14, %ymm17, %ymm17
	vsubpd	%ymm13, %ymm16, %ymm16
	vsubpd	%ymm15, %ymm18, %ymm18
	vmulpd	%ymm17, %ymm17, %ymm19
	vfmadd231pd	%ymm16, %ymm16, %ymm19  # ymm19 = (ymm16 * ymm16) + ymm19
	vfmadd231pd	%ymm18, %ymm18, %ymm19  # ymm19 = (ymm18 * ymm18) + ymm19
	vaddpd	%ymm1, %ymm19, %ymm19
	vsqrtpd	%ymm19, %ymm21
	vmulpd	%ymm21, %ymm19, %ymm19
	vdivpd	%ymm19, %ymm20, %ymm19
	vfmadd231pd	%ymm16, %ymm19, %ymm12  # ymm12 = (ymm19 * ymm16) + ymm12
	vfmadd231pd	%ymm17, %ymm19, %ymm11  # ymm11 = (ymm19 * ymm17) + ymm11
	vfmadd231pd	%ymm18, %ymm19, %ymm10  # ymm10 = (ymm19 * ymm18) + ymm10
	cmpq	%r15, %r11
	jne	.LBB0_12
# %bb.13:                               #   in Loop: Header=BB0_2 Depth=1
	vshufpd	$1, %xmm10, %xmm10, %xmm13      # xmm13 = xmm10[1,0]
	movq	%r11, %r12
	vaddsd	%xmm13, %xmm10, %xmm13
	vextractf128	$1, %ymm10, %xmm10
	vaddsd	%xmm10, %xmm13, %xmm13
	vshufpd	$1, %xmm10, %xmm10, %xmm10      # xmm10 = xmm10[1,0]
	vaddsd	%xmm10, %xmm13, %xmm10
	vshufpd	$1, %xmm11, %xmm11, %xmm13      # xmm13 = xmm11[1,0]
	vaddsd	%xmm13, %xmm11, %xmm13
	vextractf128	$1, %ymm11, %xmm11
	vaddsd	%xmm11, %xmm13, %xmm13
	vshufpd	$1, %xmm11, %xmm11, %xmm11      # xmm11 = xmm11[1,0]
	vaddsd	%xmm11, %xmm13, %xmm11
	vshufpd	$1, %xmm12, %xmm12, %xmm13      # xmm13 = xmm12[1,0]
	vaddsd	%xmm13, %xmm12, %xmm13
	vextractf128	$1, %ymm12, %xmm12
	vaddsd	%xmm12, %xmm13, %xmm13
	vshufpd	$1, %xmm12, %xmm12, %xmm12      # xmm12 = xmm12[1,0]
	vaddsd	%xmm12, %xmm13, %xmm12
	cmpq	%r11, %rdi
	je	.LBB0_14
	.p2align	4
.LBB0_4:                                #   Parent Loop BB0_2 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	vmovsd	(%rdx,%r12,8), %xmm14           # xmm14 = mem[0],zero
	vmovsd	(%rsi,%r12,8), %xmm13           # xmm13 = mem[0],zero
	vmovsd	(%rcx,%r12,8), %xmm15           # xmm15 = mem[0],zero
	vmovsd	(%r8,%r12,8), %xmm17            # xmm17 = mem[0],zero
	incq	%r12
	vsubsd	%xmm8, %xmm14, %xmm14
	vsubsd	%xmm7, %xmm13, %xmm13
	vsubsd	%xmm9, %xmm15, %xmm15
	vmulsd	%xmm14, %xmm14, %xmm16
	vfmadd231sd	%xmm13, %xmm13, %xmm16  # xmm16 = (xmm13 * xmm13) + xmm16
	vfmadd231sd	%xmm15, %xmm15, %xmm16  # xmm16 = (xmm15 * xmm15) + xmm16
	vaddsd	%xmm3, %xmm16, %xmm16
	vsqrtsd	%xmm16, %xmm16, %xmm18
	vmulsd	%xmm18, %xmm16, %xmm16
	vdivsd	%xmm16, %xmm17, %xmm16
	vfmadd231sd	%xmm13, %xmm16, %xmm12  # xmm12 = (xmm16 * xmm13) + xmm12
	vfmadd231sd	%xmm14, %xmm16, %xmm11  # xmm11 = (xmm16 * xmm14) + xmm11
	vfmadd231sd	%xmm15, %xmm16, %xmm10  # xmm10 = (xmm16 * xmm15) + xmm10
	cmpq	%r12, %rdi
	jne	.LBB0_4
	jmp	.LBB0_14
.LBB0_15:
	popq	%rbx
	popq	%r12
	popq	%r14
	popq	%r15
.LBB0_16:
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_nbody, .Lfunc_end0-k_nbody
                                        # -- End function
	.section	".note.GNU-stack","",@progbits
