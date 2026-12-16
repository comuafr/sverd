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
	subq	$88, %rsp
	movq	%rcx, -96(%rsp)
	movq	%rdx, -104(%rsp)
	testq	%r8, %r8
	jle	.LBB0_32
	cmpq	$3, %rdi
	movl	$2, %ecx
	cmovgeq	%rdi, %rcx
	setge	%al
	addq	$-2, %rsi
	testq	%rsi, %rsi
	movq	%rsi, -80(%rsp)
	setg	%dl
	andb	%al, %dl
	cmpb	$1, %dl
	jne	.LBB0_32
	movq	-104(%rsp), %r12
	movq	-96(%rsp), %r15
	movq	%rdi, %rax
	sarq	$63, %rax
	leaq	-2(%rcx), %rsi
	vbroadcastsd	.LCPI0_0(%rip), %ymm0
	vbroadcastsd	.LCPI0_0(%rip), %zmm2
	vmovsd	.LCPI0_0(%rip), %xmm1
	andnq	%rdi, %rax, %rax
	testq	%rsi, %rsi
	movl	$1, %edi
	movq	%rsi, -40(%rsp)
	cmovleq	%rsi, %rdi
	leaq	(,%rax,8), %rbx
	movq	%rdi, %rdx
	subq	%rcx, %rdi
	notq	%rdx
	notq	%rdi
	addq	%rcx, %rdx
	movq	%rsi, %rcx
	leaq	(%r12,%rax,8), %r11
	leaq	8(%r15,%rax,8), %r14
	movq	%rdi, %r10
	andq	$-16, %r10
	andq	$-4, %rdi
	leaq	72(%r15,%rax,8), %r9
	movq	%rdx, -128(%rsp)
	subq	%r10, %rcx
	subq	%rdi, %rsi
	movq	%rdi, -112(%rsp)
	movq	%r11, 56(%rsp)
	movq	%r14, 48(%rsp)
	leaq	80(%r15,%rax,8), %r11
	leaq	72(%r12,%rax,8), %r14
	movq	%rcx, -64(%rsp)
	leaq	80(%r12,%rax,8), %rcx
	movq	%rsi, -48(%rsp)
	movq	%r9, 64(%rsp)
	movq	%r11, 40(%rsp)
	movq	%r14, 32(%rsp)
	leaq	(%r15,%rax,8), %r11
	leaq	8(%r12,%rax,8), %r14
	shlq	$4, %rax
	movq	%rcx, 72(%rsp)
	leaq	8(%r12,%rax), %rsi
	leaq	(%r12,%rax), %rdx
	leaq	72(%r15,%rax), %r9
	movq	%r11, 24(%rsp)
	leaq	72(%r12,%rax), %r11
	movq	%r14, 16(%rsp)
	movq	%rdx, -16(%rsp)
	movq	%rsi, -8(%rsp)
	leaq	8(%r15,%rax), %rsi
	addq	%r15, %rax
	movq	%r9, -24(%rsp)
	movq	%rax, 8(%rsp)
	leaq	1(%rdi), %rax
	movq	%r11, (%rsp)
	movq	%rsi, -32(%rsp)
	movq	%rax, -56(%rsp)
	jmp	.LBB0_3
	.p2align	4
.LBB0_31:
	movq	80(%rsp), %r8
	decq	%r8
	jle	.LBB0_32
.LBB0_3:
	movq	-8(%rsp), %rax
	movq	%r8, 80(%rsp)
	movq	-16(%rsp), %r15
	movq	-96(%rsp), %rcx
	movq	48(%rsp), %r12
	movq	56(%rsp), %rdx
	movq	64(%rsp), %r11
	movq	(%rsp), %r8
	movq	-104(%rsp), %r14
	movq	72(%rsp), %rbp
	movq	-80(%rsp), %rdi
	movq	%rax, -120(%rsp)
	movl	$1, %eax
	jmp	.LBB0_4
	.p2align	4
.LBB0_16:
	movq	-72(%rsp), %rax
	addq	%rbx, -120(%rsp)
	addq	%rbx, %rbp
	addq	%rbx, %r14
	addq	%rbx, %r8
	addq	%rbx, %r11
	addq	%rbx, %rdx
	addq	%rbx, %r12
	addq	%rbx, %rcx
	addq	%rbx, %r15
	cmpq	%rdi, %rax
	leaq	1(%rax), %rax
	je	.LBB0_17
.LBB0_4:
	movq	%rax, -72(%rsp)
	movq	-40(%rsp), %rax
	cmpq	$4, -128(%rsp)
	movl	$1, %esi
	jb	.LBB0_14
	cmpq	$16, -128(%rsp)
	jae	.LBB0_7
	xorl	%r13d, %r13d
	jmp	.LBB0_11
	.p2align	4
.LBB0_7:
	xorl	%eax, %eax
	.p2align	4
.LBB0_8:
	vmovupd	-80(%rbp,%rax,8), %zmm3
	vmovupd	-16(%rbp,%rax,8), %zmm4
	vaddpd	-64(%rbp,%rax,8), %zmm3, %zmm3
	vaddpd	(%rbp,%rax,8), %zmm4, %zmm4
	vaddpd	8(%r14,%rax,8), %zmm3, %zmm3
	vaddpd	72(%r14,%rax,8), %zmm4, %zmm4
	vaddpd	-64(%r8,%rax,8), %zmm3, %zmm3
	vaddpd	(%r8,%rax,8), %zmm4, %zmm4
	vmulpd	%zmm2, %zmm3, %zmm3
	vmulpd	%zmm2, %zmm4, %zmm4
	vmovupd	%zmm3, -64(%r11,%rax,8)
	vmovupd	%zmm4, (%r11,%rax,8)
	addq	$16, %rax
	cmpq	%rax, %r10
	jne	.LBB0_8
	cmpq	%r10, -128(%rsp)
	je	.LBB0_16
	movq	-64(%rsp), %rax
	testb	$12, -128(%rsp)
	leaq	1(%r10), %rsi
	movq	%r10, %r13
	je	.LBB0_14
.LBB0_11:
	movq	-112(%rsp), %rax
	movq	-120(%rsp), %rdi
	leaq	(%rdx,%r13,8), %rsi
	leaq	(%r14,%r13,8), %r9
	movq	%r12, -88(%rsp)
	subq	%r13, %rax
	leaq	(%rdi,%r13,8), %rdi
	leaq	(%r12,%r13,8), %r13
	xorl	%r12d, %r12d
	.p2align	4
.LBB0_12:
	vmovupd	(%rsi,%r12,8), %ymm3
	vaddpd	16(%rsi,%r12,8), %ymm3, %ymm3
	vaddpd	8(%r9,%r12,8), %ymm3, %ymm3
	vaddpd	(%rdi,%r12,8), %ymm3, %ymm3
	vmulpd	%ymm0, %ymm3, %ymm3
	vmovupd	%ymm3, (%r13,%r12,8)
	addq	$4, %r12
	cmpq	%r12, %rax
	jne	.LBB0_12
	movq	-128(%rsp), %rdi
	movq	-48(%rsp), %rax
	movq	-56(%rsp), %rsi
	movq	-88(%rsp), %r12
	cmpq	-112(%rsp), %rdi
	movq	-80(%rsp), %rdi
	je	.LBB0_16
.LBB0_14:
	leaq	(%rbx,%rsi,8), %r9
	incq	%rax
	shlq	$3, %rsi
	.p2align	4
.LBB0_15:
	vmovsd	-8(%r14,%r9), %xmm3
	decq	%rax
	vaddsd	8(%r14,%r9), %xmm3, %xmm3
	vaddsd	(%r14,%rsi), %xmm3, %xmm3
	vaddsd	(%r15,%rsi), %xmm3, %xmm3
	addq	$8, %rsi
	vmulsd	%xmm1, %xmm3, %xmm3
	vmovsd	%xmm3, (%rcx,%r9)
	addq	$8, %r9
	cmpq	$1, %rax
	jg	.LBB0_15
	jmp	.LBB0_16
	.p2align	4
.LBB0_17:
	movq	-32(%rsp), %rax
	movq	8(%rsp), %rcx
	movq	-104(%rsp), %r15
	movq	16(%rsp), %rdx
	movq	24(%rsp), %r11
	movq	32(%rsp), %r8
	movq	-24(%rsp), %r14
	movq	-96(%rsp), %r13
	movq	40(%rsp), %rbp
	movl	$1, %esi
	movq	%rax, -120(%rsp)
	jmp	.LBB0_18
	.p2align	4
.LBB0_30:
	movq	-72(%rsp), %rax
	addq	%rbx, -120(%rsp)
	addq	%rbx, %rbp
	addq	%rbx, %r13
	addq	%rbx, %r14
	addq	%rbx, %r8
	addq	%rbx, %r11
	addq	%rbx, %rdx
	addq	%rbx, %r15
	addq	%rbx, %rcx
	leaq	1(%rax), %rsi
	cmpq	%rdi, %rax
	je	.LBB0_31
.LBB0_18:
	movq	-40(%rsp), %rax
	cmpq	$4, -128(%rsp)
	movq	%rsi, -72(%rsp)
	movl	$1, %esi
	jb	.LBB0_28
	cmpq	$16, -128(%rsp)
	jae	.LBB0_21
	xorl	%r12d, %r12d
	jmp	.LBB0_25
	.p2align	4
.LBB0_21:
	xorl	%eax, %eax
	.p2align	4
.LBB0_22:
	vmovupd	-80(%rbp,%rax,8), %zmm3
	vmovupd	-16(%rbp,%rax,8), %zmm4
	vaddpd	-64(%rbp,%rax,8), %zmm3, %zmm3
	vaddpd	(%rbp,%rax,8), %zmm4, %zmm4
	vaddpd	8(%r13,%rax,8), %zmm3, %zmm3
	vaddpd	72(%r13,%rax,8), %zmm4, %zmm4
	vaddpd	-64(%r14,%rax,8), %zmm3, %zmm3
	vaddpd	(%r14,%rax,8), %zmm4, %zmm4
	vmulpd	%zmm2, %zmm3, %zmm3
	vmulpd	%zmm2, %zmm4, %zmm4
	vmovupd	%zmm3, -64(%r8,%rax,8)
	vmovupd	%zmm4, (%r8,%rax,8)
	addq	$16, %rax
	cmpq	%rax, %r10
	jne	.LBB0_22
	cmpq	%r10, -128(%rsp)
	je	.LBB0_30
	movq	-64(%rsp), %rax
	testb	$12, -128(%rsp)
	leaq	1(%r10), %rsi
	movq	%r10, %r12
	je	.LBB0_28
.LBB0_25:
	movq	-112(%rsp), %rax
	movq	-120(%rsp), %rdi
	leaq	(%r11,%r12,8), %rsi
	leaq	(%r13,%r12,8), %r9
	movq	%rdx, -88(%rsp)
	subq	%r12, %rax
	leaq	(%rdi,%r12,8), %rdi
	leaq	(%rdx,%r12,8), %r12
	xorl	%edx, %edx
	.p2align	4
.LBB0_26:
	vmovupd	(%rsi,%rdx,8), %ymm3
	vaddpd	16(%rsi,%rdx,8), %ymm3, %ymm3
	vaddpd	8(%r9,%rdx,8), %ymm3, %ymm3
	vaddpd	(%rdi,%rdx,8), %ymm3, %ymm3
	vmulpd	%ymm0, %ymm3, %ymm3
	vmovupd	%ymm3, (%r12,%rdx,8)
	addq	$4, %rdx
	cmpq	%rdx, %rax
	jne	.LBB0_26
	movq	-128(%rsp), %rdx
	movq	-48(%rsp), %rax
	movq	-56(%rsp), %rsi
	movq	-80(%rsp), %rdi
	cmpq	-112(%rsp), %rdx
	movq	-88(%rsp), %rdx
	je	.LBB0_30
.LBB0_28:
	leaq	(%rbx,%rsi,8), %r9
	incq	%rax
	shlq	$3, %rsi
	.p2align	4
.LBB0_29:
	vmovsd	-8(%r13,%r9), %xmm3
	decq	%rax
	vaddsd	8(%r13,%r9), %xmm3, %xmm3
	vaddsd	(%r13,%rsi), %xmm3, %xmm3
	vaddsd	(%rcx,%rsi), %xmm3, %xmm3
	addq	$8, %rsi
	vmulsd	%xmm1, %xmm3, %xmm3
	vmovsd	%xmm3, (%r15,%r9)
	addq	$8, %r9
	cmpq	$1, %rax
	jg	.LBB0_29
	jmp	.LBB0_30
.LBB0_32:
	addq	$88, %rsp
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
