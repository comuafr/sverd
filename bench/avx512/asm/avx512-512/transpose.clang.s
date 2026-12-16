	.att_syntax
	.file	"expert.cpp"
	.section	.rodata,"a",@progbits
	.p2align	6, 0x0                          # -- Begin function k_transpose
.LCPI0_0:
	.quad	0                               # 0x0
	.quad	1                               # 0x1
	.quad	2                               # 0x2
	.quad	3                               # 0x3
	.quad	4                               # 0x4
	.quad	5                               # 0x5
	.quad	6                               # 0x6
	.quad	7                               # 0x7
	.section	.rodata.cst8,"aM",@progbits,8
	.p2align	3, 0x0
.LCPI0_1:
	.quad	8                               # 0x8
.LCPI0_2:
	.quad	16                              # 0x10
.LCPI0_3:
	.quad	24                              # 0x18
.LCPI0_4:
	.quad	32                              # 0x20
	.text
	.globl	k_transpose
	.p2align	4
	.type	k_transpose,@function
k_transpose:                            # @k_transpose
# %bb.0:
	testq	%rdi, %rdi
	jle	.LBB0_17
# %bb.1:
	pushq	%r15
	pushq	%r14
	pushq	%rbx
	vmovdqa64	.LCPI0_0(%rip), %zmm1   # zmm1 = [0,1,2,3,4,5,6,7]
	vpbroadcastq	.LCPI0_1(%rip), %zmm2   # zmm2 = [8,8,8,8,8,8,8,8]
	vmovdqa64	.LCPI0_0(%rip), %zmm3   # zmm3 = [0,1,2,3,4,5,6,7]
	vpbroadcastq	.LCPI0_2(%rip), %zmm4   # zmm4 = [16,16,16,16,16,16,16,16]
	vpbroadcastq	.LCPI0_3(%rip), %zmm5   # zmm5 = [24,24,24,24,24,24,24,24]
	vpbroadcastq	.LCPI0_4(%rip), %zmm6   # zmm6 = [32,32,32,32,32,32,32,32]
	movabsq	$9223372036854775776, %rax      # imm = 0x7FFFFFFFFFFFFFE0
	movq	%rdi, %rcx
	leaq	(,%rdi,8), %r9
	vpbroadcastq	%rdi, %zmm0
	leaq	192(%rdx), %r8
	xorl	%r10d, %r10d
	movq	%rsi, %r11
	andq	%rax, %rcx
	orq	$24, %rax
	andq	%rdi, %rax
	jmp	.LBB0_2
	.p2align	4
.LBB0_15:                               #   in Loop: Header=BB0_2 Depth=1
	incq	%r10
	addq	%r9, %r8
	addq	%r9, %rdx
	addq	$8, %r11
	cmpq	%rdi, %r10
	je	.LBB0_16
.LBB0_2:                                # =>This Loop Header: Depth=1
                                        #     Child Loop BB0_7 Depth 2
                                        #     Child Loop BB0_11 Depth 2
                                        #     Child Loop BB0_14 Depth 2
	cmpq	$8, %rdi
	jae	.LBB0_4
# %bb.3:                                #   in Loop: Header=BB0_2 Depth=1
	xorl	%r14d, %r14d
	jmp	.LBB0_13
	.p2align	4
.LBB0_4:                                #   in Loop: Header=BB0_2 Depth=1
	leaq	(%rsi,%r10,8), %rbx
	cmpq	$32, %rdi
	jae	.LBB0_6
# %bb.5:                                #   in Loop: Header=BB0_2 Depth=1
	xorl	%r15d, %r15d
	jmp	.LBB0_10
	.p2align	4
.LBB0_6:                                #   in Loop: Header=BB0_2 Depth=1
	xorl	%r14d, %r14d
	vmovdqa64	%zmm3, %zmm7
	.p2align	4
.LBB0_7:                                #   Parent Loop BB0_2 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	vpaddq	%zmm2, %zmm7, %zmm8
	vpmullq	%zmm0, %zmm7, %zmm11
	vpaddq	%zmm4, %zmm7, %zmm9
	vpaddq	%zmm5, %zmm7, %zmm10
	kxnorb	%k0, %k0, %k1
	vxorpd	%xmm12, %xmm12, %xmm12
	vpaddq	%zmm6, %zmm7, %zmm7
	vpmullq	%zmm0, %zmm8, %zmm8
	vpmullq	%zmm0, %zmm9, %zmm9
	vpmullq	%zmm0, %zmm10, %zmm10
	vgatherqpd	(%rbx,%zmm11,8), %zmm12 {%k1}
	kxnorb	%k0, %k0, %k1
	vxorpd	%xmm11, %xmm11, %xmm11
	vgatherqpd	(%rbx,%zmm8,8), %zmm11 {%k1}
	kxnorb	%k0, %k0, %k1
	vxorpd	%xmm8, %xmm8, %xmm8
	vgatherqpd	(%rbx,%zmm9,8), %zmm8 {%k1}
	kxnorb	%k0, %k0, %k1
	vxorpd	%xmm9, %xmm9, %xmm9
	vgatherqpd	(%rbx,%zmm10,8), %zmm9 {%k1}
	vmovupd	%zmm12, -192(%r8,%r14,8)
	vmovupd	%zmm11, -128(%r8,%r14,8)
	vmovupd	%zmm8, -64(%r8,%r14,8)
	vmovupd	%zmm9, (%r8,%r14,8)
	addq	$32, %r14
	cmpq	%r14, %rcx
	jne	.LBB0_7
# %bb.8:                                #   in Loop: Header=BB0_2 Depth=1
	cmpq	%rcx, %rdi
	je	.LBB0_15
# %bb.9:                                #   in Loop: Header=BB0_2 Depth=1
	movq	%rcx, %r15
	movq	%rcx, %r14
	testb	$24, %dil
	je	.LBB0_13
.LBB0_10:                               #   in Loop: Header=BB0_2 Depth=1
	vpbroadcastq	%r15, %zmm7
	vporq	%zmm1, %zmm7, %zmm7
	.p2align	4
.LBB0_11:                               #   Parent Loop BB0_2 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	vpmullq	%zmm0, %zmm7, %zmm8
	kxnorb	%k0, %k0, %k1
	vxorpd	%xmm9, %xmm9, %xmm9
	vpaddq	%zmm2, %zmm7, %zmm7
	vgatherqpd	(%rbx,%zmm8,8), %zmm9 {%k1}
	vmovupd	%zmm9, (%rdx,%r15,8)
	addq	$8, %r15
	cmpq	%r15, %rax
	jne	.LBB0_11
# %bb.12:                               #   in Loop: Header=BB0_2 Depth=1
	movq	%rax, %r14
	cmpq	%rax, %rdi
	je	.LBB0_15
.LBB0_13:                               #   in Loop: Header=BB0_2 Depth=1
	movq	%r9, %rbx
	imulq	%r14, %rbx
	addq	%r11, %rbx
	.p2align	4
.LBB0_14:                               #   Parent Loop BB0_2 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	vmovq	(%rbx), %xmm7                   # xmm7 = mem[0],zero
	addq	%r9, %rbx
	vmovq	%xmm7, (%rdx,%r14,8)
	incq	%r14
	cmpq	%r14, %rdi
	jne	.LBB0_14
	jmp	.LBB0_15
.LBB0_16:
	popq	%rbx
	popq	%r14
	popq	%r15
.LBB0_17:
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_transpose, .Lfunc_end0-k_transpose
                                        # -- End function
	.section	".note.GNU-stack","",@progbits
