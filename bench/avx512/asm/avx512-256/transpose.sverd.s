	.att_syntax
	.file	"transpose.sverd"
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
	.quad	16
	.text
	.globl	k_transpose
	.p2align	4
	.type	k_transpose,@function
k_transpose:
	testq	%rdi, %rdi
	jle	.LBB0_17
	pushq	%r15
	pushq	%r14
	pushq	%rbx
	movabsq	$9223372036854775792, %rax
	movq	%rdi, %rcx
	andq	%rax, %rcx
	vpbroadcastq	%rdi, %ymm0
	orq	$12, %rax
	andq	%rdi, %rax
	leaq	96(%rdx), %r8
	leaq	(,%rdi,8), %r9
	xorl	%r10d, %r10d
	vmovdqa	.LCPI0_0(%rip), %ymm1
	vpbroadcastq	.LCPI0_1(%rip), %ymm2
	vmovdqa	.LCPI0_0(%rip), %ymm3
	vpbroadcastq	.LCPI0_2(%rip), %ymm4
	vpbroadcastq	.LCPI0_3(%rip), %ymm5
	vpbroadcastq	.LCPI0_4(%rip), %ymm6
	movq	%rsi, %r11
	jmp	.LBB0_2
	.p2align	4
.LBB0_15:
	incq	%r10
	addq	%r9, %r8
	addq	%r9, %rdx
	addq	$8, %r11
	cmpq	%rdi, %r10
	je	.LBB0_16
.LBB0_2:
	cmpq	$4, %rdi
	jae	.LBB0_4
	xorl	%r14d, %r14d
	jmp	.LBB0_13
	.p2align	4
.LBB0_4:
	leaq	(%rsi,%r10,8), %rbx
	cmpq	$16, %rdi
	jae	.LBB0_6
	xorl	%r15d, %r15d
	jmp	.LBB0_10
	.p2align	4
.LBB0_6:
	xorl	%r14d, %r14d
	vmovdqa	%ymm3, %ymm7
	.p2align	4
.LBB0_7:
	vpaddq	%ymm2, %ymm7, %ymm8
	vpmullq	%ymm0, %ymm7, %ymm9
	vpmullq	%ymm0, %ymm8, %ymm8
	vpaddq	%ymm4, %ymm7, %ymm10
	vpmullq	%ymm0, %ymm10, %ymm10
	kxnorw	%k0, %k0, %k1
	vxorpd	%xmm11, %xmm11, %xmm11
	vgatherqpd	(%rbx,%ymm9,8), %ymm11 {%k1}
	kxnorw	%k0, %k0, %k1
	vxorpd	%xmm9, %xmm9, %xmm9
	vgatherqpd	(%rbx,%ymm8,8), %ymm9 {%k1}
	vpaddq	%ymm5, %ymm7, %ymm8
	vpmullq	%ymm0, %ymm8, %ymm8
	kxnorw	%k0, %k0, %k1
	vxorpd	%xmm12, %xmm12, %xmm12
	vgatherqpd	(%rbx,%ymm10,8), %ymm12 {%k1}
	kxnorw	%k0, %k0, %k1
	vxorpd	%xmm10, %xmm10, %xmm10
	vgatherqpd	(%rbx,%ymm8,8), %ymm10 {%k1}
	vmovupd	%ymm11, -96(%r8,%r14,8)
	vmovupd	%ymm9, -64(%r8,%r14,8)
	vmovupd	%ymm12, -32(%r8,%r14,8)
	vmovupd	%ymm10, (%r8,%r14,8)
	addq	$16, %r14
	vpaddq	%ymm6, %ymm7, %ymm7
	cmpq	%r14, %rcx
	jne	.LBB0_7
	cmpq	%rcx, %rdi
	je	.LBB0_15
	movq	%rcx, %r15
	movq	%rcx, %r14
	testb	$12, %dil
	je	.LBB0_13
.LBB0_10:
	vpbroadcastq	%r15, %ymm7
	vpor	%ymm1, %ymm7, %ymm7
	.p2align	4
.LBB0_11:
	vpmullq	%ymm0, %ymm7, %ymm8
	kxnorw	%k0, %k0, %k1
	vxorpd	%xmm9, %xmm9, %xmm9
	vgatherqpd	(%rbx,%ymm8,8), %ymm9 {%k1}
	vmovupd	%ymm9, (%rdx,%r15,8)
	addq	$4, %r15
	vpaddq	%ymm2, %ymm7, %ymm7
	cmpq	%r15, %rax
	jne	.LBB0_11
	movq	%rax, %r14
	cmpq	%rax, %rdi
	je	.LBB0_15
.LBB0_13:
	movq	%r9, %rbx
	imulq	%r14, %rbx
	addq	%r11, %rbx
	.p2align	4
.LBB0_14:
	vmovq	(%rbx), %xmm7
	vmovq	%xmm7, (%rdx,%r14,8)
	incq	%r14
	addq	%r9, %rbx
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

	.section	".note.GNU-stack","",@progbits
