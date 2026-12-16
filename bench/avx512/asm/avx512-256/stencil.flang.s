	.att_syntax
	.file	"FIRModule"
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
	movq	%rcx, -88(%rsp)
	movq	%rdx, -96(%rsp)
	testq	%r8, %r8
	jle	.LBB0_20
	cmpq	$3, %rdi
	movl	$2, %ecx
	cmovgeq	%rdi, %rcx
	setge	%al
	addq	$-2, %rsi
	testq	%rsi, %rsi
	setg	%dl
	andb	%al, %dl
	cmpb	$1, %dl
	jne	.LBB0_20
	movq	%rdi, %rax
	sarq	$63, %rax
	andnq	%rdi, %rax, %rax
	leaq	-2(%rcx), %r10
	testq	%r10, %r10
	movl	$1, %edi
	cmovleq	%r10, %rdi
	movq	%rdi, %r9
	notq	%r9
	addq	%rcx, %r9
	subq	%rcx, %rdi
	notq	%rdi
	andq	$-8, %rdi
	movq	%r10, %rcx
	subq	%rdi, %rcx
	movq	%rcx, -80(%rsp)
	leaq	(,%rax,8), %rbx
	movq	-96(%rsp), %rdx
	leaq	(%rdx,%rax,8), %rcx
	addq	$48, %rcx
	movq	%rcx, -16(%rsp)
	movq	-88(%rsp), %rcx
	leaq	40(%rcx,%rax,8), %r11
	movq	%r11, -24(%rsp)
	leaq	48(%rcx,%rax,8), %r11
	movq	%r11, -32(%rsp)
	leaq	(%rdx,%rax,8), %r11
	addq	$40, %r11
	movq	%r11, -40(%rsp)
	shlq	$4, %rax
	leaq	(%rdx,%rax), %r11
	addq	$40, %r11
	movq	%r11, -56(%rsp)
	addq	%rax, %rdx
	movq	%rdx, -64(%rsp)
	leaq	(%rcx,%rax), %rdx
	addq	$40, %rdx
	movq	%rdx, -72(%rsp)
	addq	%rcx, %rax
	movq	%rax, -48(%rsp)
	vmovsd	.LCPI0_0(%rip), %xmm0
	vbroadcastsd	.LCPI0_0(%rip), %ymm1
	jmp	.LBB0_3
	.p2align	4
.LBB0_19:
	movq	-8(%rsp), %r8
	decq	%r8
	jle	.LBB0_20
.LBB0_3:
	movq	%r8, -8(%rsp)
	movq	-64(%rsp), %r15
	movq	-88(%rsp), %rcx
	movq	-24(%rsp), %r13
	movq	-56(%rsp), %r12
	movq	-96(%rsp), %rdx
	movq	-16(%rsp), %r14
	movl	$1, %ebp
	jmp	.LBB0_4
	.p2align	4
.LBB0_10:
	addq	%rbx, %r14
	addq	%rbx, %rdx
	addq	%rbx, %r12
	addq	%rbx, %r13
	addq	%rbx, %rcx
	addq	%rbx, %r15
	cmpq	%rsi, %rbp
	leaq	1(%rbp), %rbp
	je	.LBB0_11
.LBB0_4:
	movl	$1, %r8d
	movq	%r10, %rax
	cmpq	$8, %r9
	jb	.LBB0_8
	xorl	%eax, %eax
	.p2align	4
.LBB0_6:
	vmovupd	-48(%r14,%rax,8), %ymm2
	vmovupd	-16(%r14,%rax,8), %ymm3
	vaddpd	-32(%r14,%rax,8), %ymm2, %ymm2
	vaddpd	(%r14,%rax,8), %ymm3, %ymm3
	vaddpd	8(%rdx,%rax,8), %ymm2, %ymm2
	vaddpd	40(%rdx,%rax,8), %ymm3, %ymm3
	vaddpd	-32(%r12,%rax,8), %ymm2, %ymm2
	vaddpd	(%r12,%rax,8), %ymm3, %ymm3
	vmulpd	%ymm1, %ymm2, %ymm2
	vmulpd	%ymm1, %ymm3, %ymm3
	vmovupd	%ymm2, -32(%r13,%rax,8)
	vmovupd	%ymm3, (%r13,%rax,8)
	addq	$8, %rax
	cmpq	%rax, %rdi
	jne	.LBB0_6
	movq	-80(%rsp), %rax
	leaq	1(%rdi), %r8
	cmpq	%rdi, %r9
	je	.LBB0_10
.LBB0_8:
	incq	%rax
	leaq	(%rbx,%r8,8), %r11
	shlq	$3, %r8
	.p2align	4
.LBB0_9:
	vmovsd	-8(%rdx,%r11), %xmm2
	vaddsd	8(%rdx,%r11), %xmm2, %xmm2
	vaddsd	(%rdx,%r8), %xmm2, %xmm2
	vaddsd	(%r15,%r8), %xmm2, %xmm2
	vmulsd	%xmm0, %xmm2, %xmm2
	vmovsd	%xmm2, (%rcx,%r11)
	decq	%rax
	addq	$8, %r11
	addq	$8, %r8
	cmpq	$1, %rax
	jg	.LBB0_9
	jmp	.LBB0_10
	.p2align	4
.LBB0_11:
	movl	$1, %ebp
	movq	-48(%rsp), %rcx
	movq	-96(%rsp), %r15
	movq	-40(%rsp), %r12
	movq	-72(%rsp), %rdx
	movq	-88(%rsp), %r14
	movq	-32(%rsp), %r13
	jmp	.LBB0_12
	.p2align	4
.LBB0_18:
	addq	%rbx, %r13
	addq	%rbx, %r14
	addq	%rbx, %rdx
	addq	%rbx, %r12
	addq	%rbx, %r15
	addq	%rbx, %rcx
	cmpq	%rsi, %rbp
	leaq	1(%rbp), %rbp
	je	.LBB0_19
.LBB0_12:
	movq	%r10, %rax
	movl	$1, %r8d
	cmpq	$8, %r9
	jb	.LBB0_16
	xorl	%eax, %eax
	.p2align	4
.LBB0_14:
	vmovupd	-48(%r13,%rax,8), %ymm2
	vmovupd	-16(%r13,%rax,8), %ymm3
	vaddpd	-32(%r13,%rax,8), %ymm2, %ymm2
	vaddpd	(%r13,%rax,8), %ymm3, %ymm3
	vaddpd	8(%r14,%rax,8), %ymm2, %ymm2
	vaddpd	40(%r14,%rax,8), %ymm3, %ymm3
	vaddpd	-32(%rdx,%rax,8), %ymm2, %ymm2
	vaddpd	(%rdx,%rax,8), %ymm3, %ymm3
	vmulpd	%ymm1, %ymm2, %ymm2
	vmulpd	%ymm1, %ymm3, %ymm3
	vmovupd	%ymm2, -32(%r12,%rax,8)
	vmovupd	%ymm3, (%r12,%rax,8)
	addq	$8, %rax
	cmpq	%rax, %rdi
	jne	.LBB0_14
	movq	-80(%rsp), %rax
	leaq	1(%rdi), %r8
	cmpq	%rdi, %r9
	je	.LBB0_18
.LBB0_16:
	incq	%rax
	leaq	(%rbx,%r8,8), %r11
	shlq	$3, %r8
	.p2align	4
.LBB0_17:
	vmovsd	-8(%r14,%r11), %xmm2
	vaddsd	8(%r14,%r11), %xmm2, %xmm2
	vaddsd	(%r14,%r8), %xmm2, %xmm2
	vaddsd	(%rcx,%r8), %xmm2, %xmm2
	vmulsd	%xmm0, %xmm2, %xmm2
	vmovsd	%xmm2, (%r15,%r11)
	decq	%rax
	addq	$8, %r11
	addq	$8, %r8
	cmpq	$1, %rax
	jg	.LBB0_17
	jmp	.LBB0_18
.LBB0_20:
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
