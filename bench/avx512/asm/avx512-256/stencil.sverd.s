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
	subq	$32, %rsp
	movq	%rcx, -104(%rsp)
	movq	%rdx, -112(%rsp)
	movq	%rdi, -120(%rsp)
	movq	%r8, 16(%rsp)
	testq	%r8, %r8
	jle	.LBB0_23
	cmpq	$3, %rsi
	movl	$2, %ecx
	cmovlq	%rcx, %rsi
	movq	-120(%rsp), %rax
	cmpq	$3, %rax
	cmovgeq	%rax, %rcx
	movq	%rcx, -128(%rsp)
	addq	$-2, %rsi
	movq	%rsi, -88(%rsp)
	je	.LBB0_23
	addq	$-2, -128(%rsp)
	je	.LBB0_23
	movq	-128(%rsp), %r9
	andq	$-8, %r9
	movq	-120(%rsp), %rsi
	movq	%rsi, %rax
	shlq	$4, %rax
	movq	-112(%rsp), %rdx
	leaq	(%rdx,%rax), %rcx
	addq	$40, %rcx
	movq	%rcx, 8(%rsp)
	leaq	(,%rsi,8), %rcx
	movq	%rcx, -96(%rsp)
	movq	-104(%rsp), %rcx
	leaq	40(%rcx,%rsi,8), %rdi
	movq	%rdi, (%rsp)
	leaq	48(%rdx,%rsi,8), %rdi
	movq	%rdi, -8(%rsp)
	leaq	(%rdx,%rsi,8), %rdi
	movq	%rdi, -16(%rsp)
	leaq	8(%rcx,%rsi,8), %rdi
	movq	%rdi, -24(%rsp)
	leaq	8(%rdx,%rax), %rdi
	movq	%rdi, -32(%rsp)
	leaq	40(%rcx,%rax), %rdi
	movq	%rdi, -40(%rsp)
	leaq	40(%rdx,%rsi,8), %rdi
	movq	%rdi, -48(%rsp)
	leaq	48(%rcx,%rsi,8), %rdi
	movq	%rdi, -56(%rsp)
	leaq	(%rcx,%rsi,8), %rdi
	movq	%rdi, -64(%rsp)
	leaq	8(%rdx,%rsi,8), %rdx
	movq	%rdx, -72(%rsp)
	addq	%rcx, %rax
	addq	$8, %rax
	movq	%rax, -80(%rsp)
	xorl	%eax, %eax
	vmovsd	.LCPI0_0(%rip), %xmm0
	vbroadcastsd	.LCPI0_0(%rip), %ymm1
	jmp	.LBB0_4
	.p2align	4
.LBB0_22:
	movq	24(%rsp), %rax
	incq	%rax
	cmpq	16(%rsp), %rax
	je	.LBB0_23
.LBB0_4:
	movq	%rax, 24(%rsp)
	movq	-32(%rsp), %r13
	movq	-24(%rsp), %r12
	movq	-16(%rsp), %r10
	movq	-8(%rsp), %r15
	movq	(%rsp), %rbp
	movq	-112(%rsp), %rdx
	movq	8(%rsp), %r8
	xorl	%ebx, %ebx
	jmp	.LBB0_5
	.p2align	4
.LBB0_7:
	incq	%rbx
	movq	-96(%rsp), %rax
	addq	%rax, %r8
	addq	%rax, %rdx
	addq	%rax, %rbp
	addq	%rax, %r15
	addq	%rax, %r10
	addq	%rax, %r12
	addq	%rax, %r13
	cmpq	-88(%rsp), %rbx
	je	.LBB0_8
.LBB0_5:
	cmpq	$10, -120(%rsp)
	jge	.LBB0_9
	xorl	%edi, %edi
	jmp	.LBB0_12
	.p2align	4
.LBB0_9:
	xorl	%ecx, %ecx
	.p2align	4
.LBB0_10:
	vmovupd	-48(%r15,%rcx,8), %ymm2
	vmovupd	-16(%r15,%rcx,8), %ymm3
	vaddpd	-32(%r15,%rcx,8), %ymm2, %ymm2
	vaddpd	(%r15,%rcx,8), %ymm3, %ymm3
	vaddpd	8(%rdx,%rcx,8), %ymm2, %ymm2
	vaddpd	40(%rdx,%rcx,8), %ymm3, %ymm3
	vaddpd	-32(%r8,%rcx,8), %ymm2, %ymm2
	vaddpd	(%r8,%rcx,8), %ymm3, %ymm3
	vmulpd	%ymm1, %ymm2, %ymm2
	vmulpd	%ymm1, %ymm3, %ymm3
	vmovupd	%ymm2, -32(%rbp,%rcx,8)
	vmovupd	%ymm3, (%rbp,%rcx,8)
	addq	$8, %rcx
	cmpq	%rcx, %r9
	jne	.LBB0_10
	movq	%r9, %rdi
	cmpq	%r9, -128(%rsp)
	je	.LBB0_7
.LBB0_12:
	leaq	(%rdx,%rdi,8), %rcx
	leaq	(%r10,%rdi,8), %r14
	movq	-128(%rsp), %rax
	subq	%rdi, %rax
	leaq	(%r12,%rdi,8), %rsi
	leaq	(,%rdi,8), %rdi
	addq	%r13, %rdi
	xorl	%r11d, %r11d
	.p2align	4
.LBB0_13:
	vmovsd	(%r14,%r11,8), %xmm2
	vaddsd	16(%r14,%r11,8), %xmm2, %xmm2
	vaddsd	8(%rcx,%r11,8), %xmm2, %xmm2
	vaddsd	(%rdi,%r11,8), %xmm2, %xmm2
	vmulsd	%xmm0, %xmm2, %xmm2
	vmovsd	%xmm2, (%rsi,%r11,8)
	incq	%r11
	cmpq	%r11, %rax
	jne	.LBB0_13
	jmp	.LBB0_7
	.p2align	4
.LBB0_8:
	movq	-80(%rsp), %r13
	movq	-72(%rsp), %r12
	movq	-64(%rsp), %r10
	movq	-56(%rsp), %r15
	movq	-48(%rsp), %rbp
	movq	-104(%rsp), %rdx
	movq	-40(%rsp), %r8
	xorl	%ebx, %ebx
	jmp	.LBB0_15
	.p2align	4
.LBB0_14:
	incq	%rbx
	movq	-96(%rsp), %rax
	addq	%rax, %r8
	addq	%rax, %rdx
	addq	%rax, %rbp
	addq	%rax, %r15
	addq	%rax, %r10
	addq	%rax, %r12
	addq	%rax, %r13
	cmpq	-88(%rsp), %rbx
	je	.LBB0_22
.LBB0_15:
	cmpq	$10, -120(%rsp)
	jge	.LBB0_17
	xorl	%edi, %edi
	jmp	.LBB0_20
	.p2align	4
.LBB0_17:
	xorl	%ecx, %ecx
	.p2align	4
.LBB0_18:
	vmovupd	-48(%r15,%rcx,8), %ymm2
	vmovupd	-16(%r15,%rcx,8), %ymm3
	vaddpd	-32(%r15,%rcx,8), %ymm2, %ymm2
	vaddpd	(%r15,%rcx,8), %ymm3, %ymm3
	vaddpd	8(%rdx,%rcx,8), %ymm2, %ymm2
	vaddpd	40(%rdx,%rcx,8), %ymm3, %ymm3
	vaddpd	-32(%r8,%rcx,8), %ymm2, %ymm2
	vaddpd	(%r8,%rcx,8), %ymm3, %ymm3
	vmulpd	%ymm1, %ymm2, %ymm2
	vmulpd	%ymm1, %ymm3, %ymm3
	vmovupd	%ymm2, -32(%rbp,%rcx,8)
	vmovupd	%ymm3, (%rbp,%rcx,8)
	addq	$8, %rcx
	cmpq	%rcx, %r9
	jne	.LBB0_18
	movq	%r9, %rdi
	cmpq	%r9, -128(%rsp)
	je	.LBB0_14
.LBB0_20:
	leaq	(%rdx,%rdi,8), %rcx
	leaq	(%r10,%rdi,8), %r14
	movq	-128(%rsp), %rax
	subq	%rdi, %rax
	leaq	(%r12,%rdi,8), %rsi
	leaq	(,%rdi,8), %rdi
	addq	%r13, %rdi
	xorl	%r11d, %r11d
	.p2align	4
.LBB0_21:
	vmovsd	(%r14,%r11,8), %xmm2
	vaddsd	16(%r14,%r11,8), %xmm2, %xmm2
	vaddsd	8(%rcx,%r11,8), %xmm2, %xmm2
	vaddsd	(%rdi,%r11,8), %xmm2, %xmm2
	vmulsd	%xmm0, %xmm2, %xmm2
	vmovsd	%xmm2, (%rsi,%r11,8)
	incq	%r11
	cmpq	%r11, %rax
	jne	.LBB0_21
	jmp	.LBB0_14
.LBB0_23:
	addq	$32, %rsp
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
