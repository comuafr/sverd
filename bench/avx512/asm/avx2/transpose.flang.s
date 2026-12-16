	.att_syntax
	.file	"FIRModule"
	.text
	.globl	k_transpose
	.p2align	4
	.type	k_transpose,@function
k_transpose:
	xorl	%eax, %eax
	testq	%rdi, %rdi
	cmovgq	%rdi, %rax
	jle	.LBB0_10
	pushq	%rbp
	pushq	%r15
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%rbx
	movabsq	$9223372036854775804, %rcx
	andq	%rax, %rcx
	movl	%eax, %r8d
	andl	$3, %r8d
	movq	%r8, -8(%rsp)
	leaq	(,%rax,8), %r10
	leaq	(%r10,%r10,2), %r11
	movq	%rax, %rbx
	shlq	$5, %rbx
	movq	%rax, %r14
	shlq	$4, %r14
	leaq	-8(%rdx), %r15
	movl	$1, %r12d
	jmp	.LBB0_2
	.p2align	4
.LBB0_8:
	addq	$8, %rsi
	addq	%r10, %rdx
	addq	%r10, %r15
	cmpq	%rax, %r12
	leaq	1(%r12), %r12
	je	.LBB0_9
.LBB0_2:
	movq	%rax, %r13
	movl	$1, %ebp
	cmpq	$4, %rdi
	jl	.LBB0_6
	movq	%rsi, %r9
	xorl	%r13d, %r13d
	.p2align	4
.LBB0_4:
	vmovsd	(%r9), %xmm0
	vmovhps	(%r9,%r10), %xmm0, %xmm0
	vmovsd	(%r9,%r14), %xmm1
	vmovhps	(%r9,%r11), %xmm1, %xmm1
	vmovups	%xmm1, 16(%rdx,%r13,8)
	vmovups	%xmm0, (%rdx,%r13,8)
	addq	$4, %r13
	addq	%rbx, %r9
	cmpq	%r13, %rcx
	jne	.LBB0_4
	movq	-8(%rsp), %r13
	leaq	1(%rcx), %rbp
	cmpq	%rcx, %rdi
	je	.LBB0_8
.LBB0_6:
	leaq	(%r15,%rbp,8), %r9
	decq	%rbp
	imulq	%r10, %rbp
	addq	%rsi, %rbp
	xorl	%r8d, %r8d
	.p2align	4
.LBB0_7:
	vmovsd	(%rbp), %xmm0
	vmovsd	%xmm0, (%r9,%r8,8)
	incq	%r8
	addq	%r10, %rbp
	cmpq	%r8, %r13
	jne	.LBB0_7
	jmp	.LBB0_8
.LBB0_9:
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%r15
	popq	%rbp
.LBB0_10:
	retq
.Lfunc_end0:
	.size	k_transpose, .Lfunc_end0-k_transpose
	.section	".note.GNU-stack","",@progbits
