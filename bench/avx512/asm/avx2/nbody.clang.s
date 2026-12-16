	.att_syntax
	.file	"expert.cpp"
	.section	.rodata.cst32,"aM",@progbits,32
	.p2align	5, 0x0                          # -- Begin function k_nbody
.LCPI0_0:
	.quad	0x0000000000000000              # double 0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.section	.rodata.cst8,"aM",@progbits,8
	.p2align	3, 0x0
.LCPI0_1:
	.quad	0x3eb0c6f7a0b5ed8d              # double 9.9999999999999995E-7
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
	movabsq	$9223372036854775804, %r11      # imm = 0x7FFFFFFFFFFFFFFC
	andq	%rdi, %r11
	xorl	%ebx, %ebx
	vmovsd	.LCPI0_1(%rip), %xmm0           # xmm0 = [9.9999999999999995E-7,0.0E+0]
	vxorpd	%xmm13, %xmm13, %xmm13
	vbroadcastsd	.LCPI0_1(%rip), %ymm14  # ymm14 = [9.9999999999999995E-7,9.9999999999999995E-7,9.9999999999999995E-7,9.9999999999999995E-7]
	jmp	.LBB0_2
	.p2align	4
.LBB0_8:                                #   in Loop: Header=BB0_2 Depth=1
	vaddsd	%xmm13, %xmm9, %xmm1
	vaddsd	%xmm13, %xmm8, %xmm2
	vaddsd	%xmm7, %xmm13, %xmm3
	vmovsd	%xmm1, (%r9,%rbx,8)
	vmovsd	%xmm2, (%r10,%rbx,8)
	vmovsd	%xmm3, (%rax,%rbx,8)
	incq	%rbx
	cmpq	%rdi, %rbx
	je	.LBB0_9
.LBB0_2:                                # =>This Loop Header: Depth=1
                                        #     Child Loop BB0_6 Depth 2
                                        #     Child Loop BB0_4 Depth 2
	vmovsd	(%rsi,%rbx,8), %xmm4            # xmm4 = mem[0],zero
	vmovsd	(%rdx,%rbx,8), %xmm5            # xmm5 = mem[0],zero
	vmovsd	(%rcx,%rbx,8), %xmm6            # xmm6 = mem[0],zero
	cmpq	$4, %rdi
	jae	.LBB0_5
# %bb.3:                                #   in Loop: Header=BB0_2 Depth=1
	xorl	%r14d, %r14d
	vxorpd	%xmm7, %xmm7, %xmm7
	vxorpd	%xmm8, %xmm8, %xmm8
	vxorpd	%xmm9, %xmm9, %xmm9
	jmp	.LBB0_4
	.p2align	4
.LBB0_5:                                #   in Loop: Header=BB0_2 Depth=1
	vbroadcastsd	%xmm4, %ymm10
	vbroadcastsd	%xmm5, %ymm11
	vbroadcastsd	%xmm6, %ymm12
	xorl	%r14d, %r14d
	vmovapd	.LCPI0_0(%rip), %ymm9           # ymm9 = [0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	vmovapd	%ymm9, %ymm7
	vmovapd	%ymm9, %ymm8
	vmovapd	%ymm14, %ymm0
	.p2align	4
.LBB0_6:                                #   Parent Loop BB0_2 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	vmovupd	(%rsi,%r14,8), %ymm13
	vmovupd	(%rdx,%r14,8), %ymm14
	vsubpd	%ymm10, %ymm13, %ymm13
	vsubpd	%ymm11, %ymm14, %ymm14
	vmovupd	(%rcx,%r14,8), %ymm15
	vmulpd	%ymm14, %ymm14, %ymm2
	vsubpd	%ymm12, %ymm15, %ymm15
	vfmadd231pd	%ymm13, %ymm13, %ymm2   # ymm2 = (ymm13 * ymm13) + ymm2
	vfmadd231pd	%ymm15, %ymm15, %ymm2   # ymm2 = (ymm15 * ymm15) + ymm2
	vaddpd	%ymm0, %ymm2, %ymm2
	vmovupd	(%r8,%r14,8), %ymm1
	vsqrtpd	%ymm2, %ymm3
	vmulpd	%ymm3, %ymm2, %ymm2
	vdivpd	%ymm2, %ymm1, %ymm1
	vfmadd231pd	%ymm13, %ymm1, %ymm9    # ymm9 = (ymm1 * ymm13) + ymm9
	vfmadd231pd	%ymm14, %ymm1, %ymm8    # ymm8 = (ymm1 * ymm14) + ymm8
	vfmadd231pd	%ymm15, %ymm1, %ymm7    # ymm7 = (ymm1 * ymm15) + ymm7
	addq	$4, %r14
	cmpq	%r14, %r11
	jne	.LBB0_6
# %bb.7:                                #   in Loop: Header=BB0_2 Depth=1
	vshufpd	$1, %xmm7, %xmm7, %xmm1         # xmm1 = xmm7[1,0]
	vaddsd	%xmm1, %xmm7, %xmm1
	vextractf128	$1, %ymm7, %xmm2
	vaddsd	%xmm2, %xmm1, %xmm1
	vshufpd	$1, %xmm2, %xmm2, %xmm2         # xmm2 = xmm2[1,0]
	vaddsd	%xmm2, %xmm1, %xmm7
	vshufpd	$1, %xmm8, %xmm8, %xmm1         # xmm1 = xmm8[1,0]
	vaddsd	%xmm1, %xmm8, %xmm1
	vextractf128	$1, %ymm8, %xmm2
	vaddsd	%xmm2, %xmm1, %xmm1
	vshufpd	$1, %xmm2, %xmm2, %xmm2         # xmm2 = xmm2[1,0]
	vaddsd	%xmm2, %xmm1, %xmm8
	vshufpd	$1, %xmm9, %xmm9, %xmm1         # xmm1 = xmm9[1,0]
	vaddsd	%xmm1, %xmm9, %xmm1
	vextractf128	$1, %ymm9, %xmm2
	vaddsd	%xmm2, %xmm1, %xmm1
	vshufpd	$1, %xmm2, %xmm2, %xmm2         # xmm2 = xmm2[1,0]
	vaddsd	%xmm2, %xmm1, %xmm9
	movq	%r11, %r14
	cmpq	%r11, %rdi
	vxorpd	%xmm13, %xmm13, %xmm13
	vmovapd	%ymm0, %ymm14
	vmovsd	.LCPI0_1(%rip), %xmm0           # xmm0 = [9.9999999999999995E-7,0.0E+0]
	je	.LBB0_8
	.p2align	4
.LBB0_4:                                #   Parent Loop BB0_2 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	vmovsd	(%rsi,%r14,8), %xmm1            # xmm1 = mem[0],zero
	vmovsd	(%rdx,%r14,8), %xmm2            # xmm2 = mem[0],zero
	vsubsd	%xmm4, %xmm1, %xmm1
	vsubsd	%xmm5, %xmm2, %xmm2
	vmovsd	(%rcx,%r14,8), %xmm3            # xmm3 = mem[0],zero
	vmulsd	%xmm2, %xmm2, %xmm10
	vsubsd	%xmm6, %xmm3, %xmm3
	vfmadd231sd	%xmm1, %xmm1, %xmm10    # xmm10 = (xmm1 * xmm1) + xmm10
	vfmadd231sd	%xmm3, %xmm3, %xmm10    # xmm10 = (xmm3 * xmm3) + xmm10
	vaddsd	%xmm0, %xmm10, %xmm10
	vmovsd	(%r8,%r14,8), %xmm11            # xmm11 = mem[0],zero
	vsqrtsd	%xmm10, %xmm10, %xmm12
	vmulsd	%xmm12, %xmm10, %xmm10
	vdivsd	%xmm10, %xmm11, %xmm10
	vfmadd231sd	%xmm1, %xmm10, %xmm9    # xmm9 = (xmm10 * xmm1) + xmm9
	vfmadd231sd	%xmm2, %xmm10, %xmm8    # xmm8 = (xmm10 * xmm2) + xmm8
	vfmadd231sd	%xmm3, %xmm10, %xmm7    # xmm7 = (xmm10 * xmm3) + xmm7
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
