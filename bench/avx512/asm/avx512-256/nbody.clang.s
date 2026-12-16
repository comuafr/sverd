	.att_syntax
	.file	"expert.cpp"
	.section	.rodata.cst8,"aM",@progbits,8
	.p2align	3, 0x0                          # -- Begin function k_nbody
.LCPI0_0:
	.quad	0x8000000000000000              # double -0
.LCPI0_2:
	.quad	0x3eb0c6f7a0b5ed8d              # double 9.9999999999999995E-7
	.section	.rodata.cst32,"aM",@progbits,32
	.p2align	5, 0x0
.LCPI0_1:
	.quad	0x0000000000000000              # double 0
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
	jle	.LBB0_10
# %bb.1:
	pushq	%r14
	pushq	%rbx
	movq	32(%rsp), %rax
	movq	24(%rsp), %r10
	movabsq	$9223372036854775800, %r11      # imm = 0x7FFFFFFFFFFFFFF8
	andq	%rdi, %r11
	xorl	%ebx, %ebx
	vmovsd	.LCPI0_2(%rip), %xmm0           # xmm0 = [9.9999999999999995E-7,0.0E+0]
	vxorpd	%xmm1, %xmm1, %xmm1
	vbroadcastsd	.LCPI0_0(%rip), %ymm2   # ymm2 = [-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	vmovapd	.LCPI0_1(%rip), %ymm3           # ymm3 = [0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	vbroadcastsd	.LCPI0_2(%rip), %ymm4   # ymm4 = [9.9999999999999995E-7,9.9999999999999995E-7,9.9999999999999995E-7,9.9999999999999995E-7]
	jmp	.LBB0_2
	.p2align	4
.LBB0_8:                                #   in Loop: Header=BB0_2 Depth=1
	vaddsd	%xmm1, %xmm8, %xmm5
	vaddsd	%xmm1, %xmm11, %xmm6
	vaddsd	%xmm1, %xmm10, %xmm7
	vmovsd	%xmm5, (%r9,%rbx,8)
	vmovsd	%xmm6, (%r10,%rbx,8)
	vmovsd	%xmm7, (%rax,%rbx,8)
	incq	%rbx
	cmpq	%rdi, %rbx
	je	.LBB0_9
.LBB0_2:                                # =>This Loop Header: Depth=1
                                        #     Child Loop BB0_6 Depth 2
                                        #     Child Loop BB0_4 Depth 2
	vmovsd	(%rsi,%rbx,8), %xmm5            # xmm5 = mem[0],zero
	vmovsd	(%rdx,%rbx,8), %xmm6            # xmm6 = mem[0],zero
	vmovsd	(%rcx,%rbx,8), %xmm7            # xmm7 = mem[0],zero
	cmpq	$8, %rdi
	jae	.LBB0_5
# %bb.3:                                #   in Loop: Header=BB0_2 Depth=1
	xorl	%r14d, %r14d
	vxorpd	%xmm10, %xmm10, %xmm10
	vxorpd	%xmm11, %xmm11, %xmm11
	vxorpd	%xmm8, %xmm8, %xmm8
	jmp	.LBB0_4
	.p2align	4
.LBB0_5:                                #   in Loop: Header=BB0_2 Depth=1
	vbroadcastsd	%xmm5, %ymm10
	vbroadcastsd	%xmm6, %ymm13
	vbroadcastsd	%xmm7, %ymm14
	xorl	%r14d, %r14d
	vmovapd	%ymm3, %ymm15
	vmovapd	%ymm2, %ymm16
	vmovapd	%ymm3, %ymm11
	vmovapd	%ymm2, %ymm12
	vmovapd	%ymm3, %ymm8
	vmovapd	%ymm2, %ymm9
	.p2align	4
.LBB0_6:                                #   Parent Loop BB0_2 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	vmovupd	(%rsi,%r14,8), %ymm17
	vmovupd	32(%rsi,%r14,8), %ymm18
	vsubpd	%ymm10, %ymm17, %ymm17
	vmovupd	(%rdx,%r14,8), %ymm19
	vsubpd	%ymm10, %ymm18, %ymm18
	vmovupd	32(%rdx,%r14,8), %ymm20
	vsubpd	%ymm13, %ymm19, %ymm19
	vmovupd	(%rcx,%r14,8), %ymm21
	vsubpd	%ymm13, %ymm20, %ymm20
	vmovupd	32(%rcx,%r14,8), %ymm22
	vsubpd	%ymm14, %ymm21, %ymm21
	vmulpd	%ymm19, %ymm19, %ymm23
	vmulpd	%ymm20, %ymm20, %ymm24
	vsubpd	%ymm14, %ymm22, %ymm22
	vfmadd231pd	%ymm17, %ymm17, %ymm23  # ymm23 = (ymm17 * ymm17) + ymm23
	vfmadd231pd	%ymm18, %ymm18, %ymm24  # ymm24 = (ymm18 * ymm18) + ymm24
	vfmadd231pd	%ymm21, %ymm21, %ymm23  # ymm23 = (ymm21 * ymm21) + ymm23
	vfmadd231pd	%ymm22, %ymm22, %ymm24  # ymm24 = (ymm22 * ymm22) + ymm24
	vaddpd	%ymm4, %ymm23, %ymm23
	vaddpd	%ymm4, %ymm24, %ymm24
	vmovupd	(%r8,%r14,8), %ymm25
	vsqrtpd	%ymm23, %ymm26
	vsqrtpd	%ymm24, %ymm27
	vmovupd	32(%r8,%r14,8), %ymm28
	vmulpd	%ymm26, %ymm23, %ymm23
	vdivpd	%ymm23, %ymm25, %ymm23
	vmulpd	%ymm27, %ymm24, %ymm24
	vdivpd	%ymm24, %ymm28, %ymm24
	vfmadd231pd	%ymm17, %ymm23, %ymm8   # ymm8 = (ymm23 * ymm17) + ymm8
	vfmadd231pd	%ymm18, %ymm24, %ymm9   # ymm9 = (ymm24 * ymm18) + ymm9
	vfmadd231pd	%ymm19, %ymm23, %ymm11  # ymm11 = (ymm23 * ymm19) + ymm11
	vfmadd231pd	%ymm20, %ymm24, %ymm12  # ymm12 = (ymm24 * ymm20) + ymm12
	vfmadd231pd	%ymm21, %ymm23, %ymm15  # ymm15 = (ymm23 * ymm21) + ymm15
	vfmadd231pd	%ymm22, %ymm24, %ymm16  # ymm16 = (ymm24 * ymm22) + ymm16
	addq	$8, %r14
	cmpq	%r14, %r11
	jne	.LBB0_6
# %bb.7:                                #   in Loop: Header=BB0_2 Depth=1
	vaddpd	%ymm15, %ymm16, %ymm10
	vshufpd	$1, %xmm10, %xmm10, %xmm13      # xmm13 = xmm10[1,0]
	vaddsd	%xmm13, %xmm10, %xmm13
	vextractf128	$1, %ymm10, %xmm10
	vaddsd	%xmm10, %xmm13, %xmm13
	vshufpd	$1, %xmm10, %xmm10, %xmm10      # xmm10 = xmm10[1,0]
	vaddsd	%xmm10, %xmm13, %xmm10
	vaddpd	%ymm11, %ymm12, %ymm11
	vshufpd	$1, %xmm11, %xmm11, %xmm12      # xmm12 = xmm11[1,0]
	vaddsd	%xmm12, %xmm11, %xmm12
	vextractf128	$1, %ymm11, %xmm11
	vaddsd	%xmm11, %xmm12, %xmm12
	vshufpd	$1, %xmm11, %xmm11, %xmm11      # xmm11 = xmm11[1,0]
	vaddsd	%xmm11, %xmm12, %xmm11
	vaddpd	%ymm8, %ymm9, %ymm8
	vshufpd	$1, %xmm8, %xmm8, %xmm9         # xmm9 = xmm8[1,0]
	vaddsd	%xmm9, %xmm8, %xmm9
	vextractf128	$1, %ymm8, %xmm8
	vaddsd	%xmm8, %xmm9, %xmm9
	vshufpd	$1, %xmm8, %xmm8, %xmm8         # xmm8 = xmm8[1,0]
	vaddsd	%xmm8, %xmm9, %xmm8
	movq	%r11, %r14
	cmpq	%r11, %rdi
	je	.LBB0_8
	.p2align	4
.LBB0_4:                                #   Parent Loop BB0_2 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	vmovsd	(%rsi,%r14,8), %xmm9            # xmm9 = mem[0],zero
	vmovsd	(%rdx,%r14,8), %xmm12           # xmm12 = mem[0],zero
	vsubsd	%xmm5, %xmm9, %xmm9
	vsubsd	%xmm6, %xmm12, %xmm12
	vmovsd	(%rcx,%r14,8), %xmm13           # xmm13 = mem[0],zero
	vsubsd	%xmm7, %xmm13, %xmm13
	vmulsd	%xmm12, %xmm12, %xmm14
	vfmadd231sd	%xmm9, %xmm9, %xmm14    # xmm14 = (xmm9 * xmm9) + xmm14
	vfmadd231sd	%xmm13, %xmm13, %xmm14  # xmm14 = (xmm13 * xmm13) + xmm14
	vaddsd	%xmm0, %xmm14, %xmm14
	vmovsd	(%r8,%r14,8), %xmm15            # xmm15 = mem[0],zero
	vsqrtsd	%xmm14, %xmm14, %xmm16
	vmulsd	%xmm16, %xmm14, %xmm14
	vdivsd	%xmm14, %xmm15, %xmm14
	vfmadd231sd	%xmm9, %xmm14, %xmm8    # xmm8 = (xmm14 * xmm9) + xmm8
	vfmadd231sd	%xmm12, %xmm14, %xmm11  # xmm11 = (xmm14 * xmm12) + xmm11
	vfmadd231sd	%xmm13, %xmm14, %xmm10  # xmm10 = (xmm14 * xmm13) + xmm10
	incq	%r14
	cmpq	%r14, %rdi
	jne	.LBB0_4
	jmp	.LBB0_8
.LBB0_9:
	popq	%rbx
	popq	%r14
.LBB0_10:
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_nbody, .Lfunc_end0-k_nbody
                                        # -- End function
	.section	".note.GNU-stack","",@progbits
