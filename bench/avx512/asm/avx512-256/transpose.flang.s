	.att_syntax
	.file	"FIRModule"
	.section	.rodata.cst32,"aM",@progbits,32
	.p2align	5, 0x0
.LCPI0_0:
	.quad	1
	.quad	2
	.quad	3
	.quad	4
.LCPI0_5:
	.quad	0
	.quad	1
	.quad	2
	.quad	3
	.section	.rodata.cst8,"aM",@progbits,8
	.p2align	3, 0x0
.LCPI0_1:
	.quad	3
.LCPI0_2:
	.quad	7
.LCPI0_3:
	.quad	11
.LCPI0_4:
	.quad	16
.LCPI0_6:
	.quad	4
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
	xorl	%eax, %eax
	testq	%rdi, %rdi
	cmovgq	%rdi, %rax
	jle	.LBB0_15
	movabsq	$9223372036854775792, %rdx
	movq	%rax, %r14
	andq	%rdx, %r14
	movl	%eax, %ecx
	andl	$15, %ecx
	movq	%rcx, -24(%rsp)
	vpbroadcastq	%rax, %ymm0
	orq	$12, %rdx
	andq	%rax, %rdx
	movl	%eax, %ecx
	andl	$3, %ecx
	movq	%rcx, -8(%rsp)
	movq	%rax, %rcx
	andq	$-4, %rcx
	negq	%rcx
	movq	%rcx, -16(%rsp)
	movq	-32(%rsp), %rcx
	leaq	-8(%rcx), %r15
	leaq	(,%rax,8), %r12
	movl	$1, %r13d
	vmovdqa	.LCPI0_5(%rip), %ymm1
	vpcmpeqd	%ymm2, %ymm2, %ymm2
	vpbroadcastq	.LCPI0_6(%rip), %ymm3
	vmovdqa	.LCPI0_0(%rip), %ymm4
	vpbroadcastq	.LCPI0_1(%rip), %ymm5
	vpbroadcastq	.LCPI0_2(%rip), %ymm6
	vpbroadcastq	.LCPI0_3(%rip), %ymm7
	vpbroadcastq	.LCPI0_4(%rip), %ymm8
	movq	%rsi, %rbp
	jmp	.LBB0_2
	.p2align	4
.LBB0_14:
	addq	%r12, %r15
	addq	$8, %rbp
	cmpq	%rax, %r13
	leaq	1(%r13), %r13
	je	.LBB0_15
.LBB0_2:
	movq	%rax, %r8
	movl	$1, %r11d
	cmpq	$4, %rdi
	jl	.LBB0_12
	leaq	-1(%r13), %rcx
	imulq	%rax, %rcx
	leaq	(%rsi,%r13,8), %r10
	addq	$-8, %r10
	movq	-32(%rsp), %r8
	leaq	(%r8,%rcx,8), %rbx
	cmpq	$16, %rdi
	jge	.LBB0_5
	movl	$1, %ecx
	xorl	%r9d, %r9d
	jmp	.LBB0_9
	.p2align	4
.LBB0_5:
	movq	%r14, %r8
	vmovdqa	%ymm4, %ymm9
	.p2align	4
.LBB0_6:
	vpaddq	%ymm2, %ymm9, %ymm10
	vpaddq	%ymm5, %ymm9, %ymm11
	vpmullq	%ymm0, %ymm10, %ymm12
	vpmullq	%ymm0, %ymm11, %ymm11
	vpaddq	%ymm6, %ymm9, %ymm13
	vpmullq	%ymm0, %ymm13, %ymm13
	kxnorw	%k0, %k0, %k1
	vxorpd	%xmm14, %xmm14, %xmm14
	vgatherqpd	(%r10,%ymm12,8), %ymm14 {%k1}
	kxnorw	%k0, %k0, %k1
	vxorpd	%xmm12, %xmm12, %xmm12
	vgatherqpd	(%r10,%ymm11,8), %ymm12 {%k1}
	vpaddq	%ymm7, %ymm9, %ymm11
	vpmullq	%ymm0, %ymm11, %ymm11
	kxnorw	%k0, %k0, %k1
	vxorpd	%xmm15, %xmm15, %xmm15
	vgatherqpd	(%r10,%ymm13,8), %ymm15 {%k1}
	kxnorw	%k0, %k0, %k1
	vxorpd	%xmm13, %xmm13, %xmm13
	vgatherqpd	(%r10,%ymm11,8), %ymm13 {%k1}
	vmovq	%xmm10, %rcx
	vmovupd	%ymm14, (%rbx,%rcx,8)
	vmovupd	%ymm12, 32(%rbx,%rcx,8)
	vmovupd	%ymm15, 64(%rbx,%rcx,8)
	vmovupd	%ymm13, 96(%rbx,%rcx,8)
	vpaddq	%ymm8, %ymm9, %ymm9
	addq	$-16, %r8
	jne	.LBB0_6
	cmpq	%r14, %rdi
	je	.LBB0_14
	movq	%r14, %r9
	leaq	1(%r14), %r11
	movq	%r11, %rcx
	movq	-24(%rsp), %r8
	testb	$12, %al
	je	.LBB0_12
.LBB0_9:
	addq	-16(%rsp), %r9
	vpbroadcastq	%rcx, %ymm9
	vpaddq	%ymm1, %ymm9, %ymm9
	.p2align	4
.LBB0_10:
	vpaddq	%ymm2, %ymm9, %ymm10
	vpmullq	%ymm0, %ymm10, %ymm11
	kxnorw	%k0, %k0, %k1
	vxorpd	%xmm12, %xmm12, %xmm12
	vgatherqpd	(%r10,%ymm11,8), %ymm12 {%k1}
	vmovq	%xmm10, %rcx
	vmovupd	%ymm12, (%rbx,%rcx,8)
	vpaddq	%ymm3, %ymm9, %ymm9
	addq	$4, %r9
	jne	.LBB0_10
	movq	-8(%rsp), %r8
	leaq	1(%rdx), %r11
	cmpq	%rdx, %rdi
	je	.LBB0_14
.LBB0_12:
	leaq	(%r15,%r11,8), %r9
	decq	%r11
	imulq	%r12, %r11
	addq	%rbp, %r11
	xorl	%ecx, %ecx
	.p2align	4
.LBB0_13:
	vmovq	(%r11), %xmm9
	vmovq	%xmm9, (%r9,%rcx,8)
	incq	%rcx
	addq	%r12, %r11
	cmpq	%rcx, %r8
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
