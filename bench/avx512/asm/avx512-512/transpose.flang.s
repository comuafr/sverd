	.att_syntax
	.file	"FIRModule"
	.section	.rodata,"a",@progbits
	.p2align	6, 0x0
.LCPI0_0:
	.quad	1
	.quad	2
	.quad	3
	.quad	4
	.quad	5
	.quad	6
	.quad	7
	.quad	8
.LCPI0_5:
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
	.quad	7
.LCPI0_2:
	.quad	15
.LCPI0_3:
	.quad	23
.LCPI0_4:
	.quad	32
.LCPI0_6:
	.quad	8
	.text
	.globl	k_transpose
	.p2align	4
	.type	k_transpose,@function
k_transpose:
	pushq	%rbp
	pushq	%r15
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%rbx
	movq	%rdx, -32(%rsp)
	xorl	%r8d, %r8d
	testq	%rdi, %rdi
	cmovgq	%rdi, %r8
	jle	.LBB0_15
	vmovdqa64	.LCPI0_5(%rip), %zmm1
	vpbroadcastq	.LCPI0_6(%rip), %zmm3
	vmovdqa64	.LCPI0_0(%rip), %zmm4
	vpbroadcastq	.LCPI0_1(%rip), %zmm5
	vpbroadcastq	.LCPI0_2(%rip), %zmm6
	vpbroadcastq	.LCPI0_3(%rip), %zmm7
	vpbroadcastq	.LCPI0_4(%rip), %zmm8
	movq	-32(%rsp), %rcx
	movabsq	$9223372036854775776, %rdx
	movl	%r8d, %eax
	movq	%r8, %r14
	movq	%r8, %r9
	andq	$-8, %r9
	andl	$31, %eax
	leaq	(,%r8,8), %r12
	vpbroadcastq	%r8, %zmm0
	movl	$1, %r13d
	vpternlogd	$255, %zmm2, %zmm2, %zmm2
	movq	%rsi, %rbp
	andq	%rdx, %r14
	orq	$24, %rdx
	movq	%rax, -24(%rsp)
	movl	%r8d, %eax
	andl	$7, %eax
	negq	%r9
	andq	%r8, %rdx
	movq	%rax, -8(%rsp)
	movq	%r9, -16(%rsp)
	leaq	-8(%rcx), %r15
	jmp	.LBB0_2
	.p2align	4
.LBB0_14:
	addq	%r12, %r15
	addq	$8, %rbp
	cmpq	%r8, %r13
	leaq	1(%r13), %r13
	je	.LBB0_15
.LBB0_2:
	movl	$1, %r11d
	movq	%r8, %rax
	cmpq	$8, %rdi
	jl	.LBB0_12
	movq	-32(%rsp), %rcx
	leaq	-1(%r13), %rax
	leaq	-8(%rsi,%r13,8), %r10
	imulq	%r8, %rax
	leaq	(%rcx,%rax,8), %rbx
	cmpq	$32, %rdi
	jge	.LBB0_5
	movl	$1, %ecx
	xorl	%r9d, %r9d
	jmp	.LBB0_9
	.p2align	4
.LBB0_5:
	movq	%r14, %rax
	vmovdqa64	%zmm4, %zmm9
	.p2align	4
.LBB0_6:
	vpaddq	%zmm2, %zmm9, %zmm10
	vpaddq	%zmm5, %zmm9, %zmm11
	vpaddq	%zmm6, %zmm9, %zmm12
	vpaddq	%zmm7, %zmm9, %zmm13
	kxnorb	%k0, %k0, %k1
	vxorpd	%xmm14, %xmm14, %xmm14
	vpaddq	%zmm8, %zmm9, %zmm9
	addq	$-32, %rax
	vmovq	%xmm10, %rcx
	vpmullq	%zmm0, %zmm10, %zmm10
	vpmullq	%zmm0, %zmm11, %zmm11
	vpmullq	%zmm0, %zmm12, %zmm12
	vpmullq	%zmm0, %zmm13, %zmm13
	vgatherqpd	(%r10,%zmm10,8), %zmm14 {%k1}
	kxnorb	%k0, %k0, %k1
	vxorpd	%xmm10, %xmm10, %xmm10
	vgatherqpd	(%r10,%zmm11,8), %zmm10 {%k1}
	kxnorb	%k0, %k0, %k1
	vxorpd	%xmm11, %xmm11, %xmm11
	vgatherqpd	(%r10,%zmm12,8), %zmm11 {%k1}
	kxnorb	%k0, %k0, %k1
	vxorpd	%xmm12, %xmm12, %xmm12
	vgatherqpd	(%r10,%zmm13,8), %zmm12 {%k1}
	vmovupd	%zmm14, (%rbx,%rcx,8)
	vmovupd	%zmm10, 64(%rbx,%rcx,8)
	vmovupd	%zmm11, 128(%rbx,%rcx,8)
	vmovupd	%zmm12, 192(%rbx,%rcx,8)
	jne	.LBB0_6
	cmpq	%r14, %rdi
	je	.LBB0_14
	movq	-24(%rsp), %rax
	leaq	1(%r14), %r11
	movq	%r14, %r9
	movq	%r11, %rcx
	testb	$24, %r8b
	je	.LBB0_12
.LBB0_9:
	addq	-16(%rsp), %r9
	vpbroadcastq	%rcx, %zmm9
	vpaddq	%zmm1, %zmm9, %zmm9
	.p2align	4
.LBB0_10:
	vpaddq	%zmm2, %zmm9, %zmm10
	kxnorb	%k0, %k0, %k1
	vxorpd	%xmm11, %xmm11, %xmm11
	vpaddq	%zmm3, %zmm9, %zmm9
	addq	$8, %r9
	vmovq	%xmm10, %rax
	vpmullq	%zmm0, %zmm10, %zmm10
	vgatherqpd	(%r10,%zmm10,8), %zmm11 {%k1}
	vmovupd	%zmm11, (%rbx,%rax,8)
	jne	.LBB0_10
	movq	-8(%rsp), %rax
	leaq	1(%rdx), %r11
	cmpq	%rdx, %rdi
	je	.LBB0_14
.LBB0_12:
	leaq	(%r15,%r11,8), %r9
	decq	%r11
	xorl	%ecx, %ecx
	imulq	%r12, %r11
	addq	%rbp, %r11
	.p2align	4
.LBB0_13:
	vmovq	(%r11), %xmm9
	addq	%r12, %r11
	vmovq	%xmm9, (%r9,%rcx,8)
	incq	%rcx
	cmpq	%rcx, %rax
	jne	.LBB0_13
	jmp	.LBB0_14
.LBB0_15:
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%r15
	popq	%rbp
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_transpose, .Lfunc_end0-k_transpose
	.section	".note.GNU-stack","",@progbits
