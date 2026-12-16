	.att_syntax
	.file	"stencil.sverd"
	.section	.rodata.cst8,"aM",@progbits,8
	.p2align	3, 0x0
.LCPI0_0:
	.quad	0x3fd0000000000000
	.text
	.globl	k_stencil
	.p2align	4
	.type	k_stencil,@function
k_stencil:
	pushq	%rbp
	pushq	%r15
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%rbx
	subq	$40, %rsp
	movq	%rcx, -104(%rsp)
	movq	%rdx, -112(%rsp)
	movq	%r8, 24(%rsp)
	testq	%r8, %r8
	jle	.LBB0_35
	cmpq	$3, %rsi
	movl	$2, %eax
	cmovlq	%rax, %rsi
	cmpq	$3, %rdi
	cmovgeq	%rdi, %rax
	addq	$-2, %rsi
	movq	%rax, -128(%rsp)
	movq	%rsi, -80(%rsp)
	je	.LBB0_35
	addq	$-2, -128(%rsp)
	je	.LBB0_35
	movq	-112(%rsp), %rdx
	movq	-104(%rsp), %rbx
	vbroadcastsd	.LCPI0_0(%rip), %ymm0
	vbroadcastsd	.LCPI0_0(%rip), %zmm2
	vmovsd	.LCPI0_0(%rip), %xmm1
	movq	%rdi, %rax
	shlq	$4, %rax
	movq	-128(%rsp), %rsi
	leaq	(,%rdi,8), %r8
	movq	%rdi, -88(%rsp)
	movq	%r8, -96(%rsp)
	leaq	80(%rdx,%rdi,8), %r10
	leaq	72(%rdx,%rax), %rcx
	leaq	8(%rdx,%rax), %r11
	leaq	72(%rbx,%rdi,8), %r8
	movq	%rsi, %r9
	andq	$-4, %rsi
	andq	$-16, %r9
	movq	%rsi, -120(%rsp)
	movq	%r10, (%rsp)
	leaq	8(%rbx,%rdi,8), %r10
	movq	%r11, -8(%rsp)
	leaq	(%rdx,%rdi,8), %r11
	movq	%rcx, 16(%rsp)
	movq	%r8, 8(%rsp)
	movq	%r10, -16(%rsp)
	leaq	72(%rbx,%rax), %r10
	leaq	8(%rbx,%rax), %rax
	movq	%r11, -24(%rsp)
	leaq	72(%rdx,%rdi,8), %r11
	movq	%rax, -56(%rsp)
	leaq	8(%rdx,%rdi,8), %rax
	movq	%r10, -32(%rsp)
	leaq	80(%rbx,%rdi,8), %r10
	movq	%r11, -40(%rsp)
	movq	%rax, -64(%rsp)
	leaq	(%rbx,%rdi,8), %rax
	movq	%r10, -48(%rsp)
	movq	%rax, -72(%rsp)
	xorl	%eax, %eax
	jmp	.LBB0_4
	.p2align	4
.LBB0_34:
	movq	32(%rsp), %rax
	incq	%rax
	cmpq	24(%rsp), %rax
	je	.LBB0_35
.LBB0_4:
	movq	-24(%rsp), %r14
	movq	-16(%rsp), %r10
	movq	-8(%rsp), %r15
	movq	(%rsp), %rbp
	movq	8(%rsp), %r12
	movq	-112(%rsp), %rdx
	movq	16(%rsp), %r8
	xorl	%ecx, %ecx
	movq	%rax, 32(%rsp)
	jmp	.LBB0_5
	.p2align	4
.LBB0_7:
	movq	-96(%rsp), %rax
	movq	-88(%rsp), %rdi
	incq	%rcx
	addq	%rax, %r8
	addq	%rax, %rdx
	addq	%rax, %r12
	addq	%rax, %rbp
	addq	%rax, %r15
	addq	%rax, %r10
	addq	%rax, %r14
	cmpq	-80(%rsp), %rcx
	je	.LBB0_8
.LBB0_5:
	cmpq	$6, %rdi
	jge	.LBB0_9
	xorl	%r11d, %r11d
	jmp	.LBB0_18
	.p2align	4
.LBB0_9:
	cmpq	$18, %rdi
	jge	.LBB0_11
	xorl	%edi, %edi
	jmp	.LBB0_15
	.p2align	4
.LBB0_11:
	xorl	%ebx, %ebx
	.p2align	4
.LBB0_12:
	vmovupd	-80(%rbp,%rbx,8), %zmm3
	vmovupd	-16(%rbp,%rbx,8), %zmm4
	vaddpd	-64(%rbp,%rbx,8), %zmm3, %zmm3
	vaddpd	(%rbp,%rbx,8), %zmm4, %zmm4
	vaddpd	8(%rdx,%rbx,8), %zmm3, %zmm3
	vaddpd	72(%rdx,%rbx,8), %zmm4, %zmm4
	vaddpd	-64(%r8,%rbx,8), %zmm3, %zmm3
	vaddpd	(%r8,%rbx,8), %zmm4, %zmm4
	vmulpd	%zmm2, %zmm3, %zmm3
	vmulpd	%zmm2, %zmm4, %zmm4
	vmovupd	%zmm3, -64(%r12,%rbx,8)
	vmovupd	%zmm4, (%r12,%rbx,8)
	addq	$16, %rbx
	cmpq	%rbx, %r9
	jne	.LBB0_12
	cmpq	%r9, -128(%rsp)
	je	.LBB0_7
	testb	$12, -128(%rsp)
	movq	%r9, %rdi
	movq	%r9, %r11
	je	.LBB0_18
.LBB0_15:
	movq	-120(%rsp), %rax
	leaq	(%r15,%rdi,8), %r13
	leaq	(%rdx,%rdi,8), %rbx
	leaq	(%r10,%rdi,8), %rsi
	leaq	(%r14,%rdi,8), %r11
	subq	%rdi, %rax
	xorl	%edi, %edi
	.p2align	4
.LBB0_16:
	vmovupd	(%r11,%rdi,8), %ymm3
	vaddpd	16(%r11,%rdi,8), %ymm3, %ymm3
	vaddpd	8(%rbx,%rdi,8), %ymm3, %ymm3
	vaddpd	(%r13,%rdi,8), %ymm3, %ymm3
	vmulpd	%ymm0, %ymm3, %ymm3
	vmovupd	%ymm3, (%rsi,%rdi,8)
	addq	$4, %rdi
	cmpq	%rdi, %rax
	jne	.LBB0_16
	movq	-120(%rsp), %rax
	movq	%rax, %r11
	cmpq	%rax, -128(%rsp)
	je	.LBB0_7
.LBB0_18:
	movq	-128(%rsp), %rsi
	leaq	(%rdx,%r11,8), %r13
	leaq	(%r14,%r11,8), %rbx
	leaq	(%r10,%r11,8), %rax
	xorl	%edi, %edi
	subq	%r11, %rsi
	leaq	(%r15,%r11,8), %r11
	.p2align	4
.LBB0_19:
	vmovsd	(%rbx,%rdi,8), %xmm3
	vaddsd	16(%rbx,%rdi,8), %xmm3, %xmm3
	vaddsd	8(%r13,%rdi,8), %xmm3, %xmm3
	vaddsd	(%r11,%rdi,8), %xmm3, %xmm3
	vmulsd	%xmm1, %xmm3, %xmm3
	vmovsd	%xmm3, (%rax,%rdi,8)
	incq	%rdi
	cmpq	%rdi, %rsi
	jne	.LBB0_19
	jmp	.LBB0_7
	.p2align	4
.LBB0_8:
	movq	-72(%rsp), %r14
	movq	-64(%rsp), %r10
	movq	-56(%rsp), %r15
	movq	-48(%rsp), %rbp
	movq	-40(%rsp), %r12
	movq	-104(%rsp), %rdx
	movq	-32(%rsp), %r8
	xorl	%ecx, %ecx
	jmp	.LBB0_21
	.p2align	4
.LBB0_20:
	movq	-96(%rsp), %rax
	movq	-88(%rsp), %rdi
	incq	%rcx
	addq	%rax, %r8
	addq	%rax, %rdx
	addq	%rax, %r12
	addq	%rax, %rbp
	addq	%rax, %r15
	addq	%rax, %r10
	addq	%rax, %r14
	cmpq	-80(%rsp), %rcx
	je	.LBB0_34
.LBB0_21:
	cmpq	$6, %rdi
	jge	.LBB0_23
	xorl	%r11d, %r11d
	jmp	.LBB0_32
	.p2align	4
.LBB0_23:
	cmpq	$18, %rdi
	jge	.LBB0_25
	xorl	%edi, %edi
	jmp	.LBB0_29
	.p2align	4
.LBB0_25:
	xorl	%ebx, %ebx
	.p2align	4
.LBB0_26:
	vmovupd	-80(%rbp,%rbx,8), %zmm3
	vmovupd	-16(%rbp,%rbx,8), %zmm4
	vaddpd	-64(%rbp,%rbx,8), %zmm3, %zmm3
	vaddpd	(%rbp,%rbx,8), %zmm4, %zmm4
	vaddpd	8(%rdx,%rbx,8), %zmm3, %zmm3
	vaddpd	72(%rdx,%rbx,8), %zmm4, %zmm4
	vaddpd	-64(%r8,%rbx,8), %zmm3, %zmm3
	vaddpd	(%r8,%rbx,8), %zmm4, %zmm4
	vmulpd	%zmm2, %zmm3, %zmm3
	vmulpd	%zmm2, %zmm4, %zmm4
	vmovupd	%zmm3, -64(%r12,%rbx,8)
	vmovupd	%zmm4, (%r12,%rbx,8)
	addq	$16, %rbx
	cmpq	%rbx, %r9
	jne	.LBB0_26
	cmpq	%r9, -128(%rsp)
	je	.LBB0_20
	testb	$12, -128(%rsp)
	movq	%r9, %rdi
	movq	%r9, %r11
	je	.LBB0_32
.LBB0_29:
	movq	-120(%rsp), %rax
	leaq	(%r15,%rdi,8), %r13
	leaq	(%rdx,%rdi,8), %rbx
	leaq	(%r10,%rdi,8), %rsi
	leaq	(%r14,%rdi,8), %r11
	subq	%rdi, %rax
	xorl	%edi, %edi
	.p2align	4
.LBB0_30:
	vmovupd	(%r11,%rdi,8), %ymm3
	vaddpd	16(%r11,%rdi,8), %ymm3, %ymm3
	vaddpd	8(%rbx,%rdi,8), %ymm3, %ymm3
	vaddpd	(%r13,%rdi,8), %ymm3, %ymm3
	vmulpd	%ymm0, %ymm3, %ymm3
	vmovupd	%ymm3, (%rsi,%rdi,8)
	addq	$4, %rdi
	cmpq	%rdi, %rax
	jne	.LBB0_30
	movq	-120(%rsp), %rax
	movq	%rax, %r11
	cmpq	%rax, -128(%rsp)
	je	.LBB0_20
.LBB0_32:
	movq	-128(%rsp), %rsi
	leaq	(%rdx,%r11,8), %r13
	leaq	(%r14,%r11,8), %rbx
	leaq	(%r10,%r11,8), %rax
	xorl	%edi, %edi
	subq	%r11, %rsi
	leaq	(%r15,%r11,8), %r11
	.p2align	4
.LBB0_33:
	vmovsd	(%rbx,%rdi,8), %xmm3
	vaddsd	16(%rbx,%rdi,8), %xmm3, %xmm3
	vaddsd	8(%r13,%rdi,8), %xmm3, %xmm3
	vaddsd	(%r11,%rdi,8), %xmm3, %xmm3
	vmulsd	%xmm1, %xmm3, %xmm3
	vmovsd	%xmm3, (%rax,%rdi,8)
	incq	%rdi
	cmpq	%rdi, %rsi
	jne	.LBB0_33
	jmp	.LBB0_20
.LBB0_35:
	addq	$40, %rsp
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%r15
	popq	%rbp
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_stencil, .Lfunc_end0-k_stencil

	.section	".note.GNU-stack","",@progbits
