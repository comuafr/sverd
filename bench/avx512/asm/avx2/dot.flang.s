	.att_syntax
	.file	"FIRModule"
	.text
	.globl	k_dot
	.p2align	4
	.type	k_dot,@function
k_dot:
	testq	%rdi, %rdi
	jle	.LBB0_1
	movl	%edi, %eax
	andl	$3, %eax
	cmpq	$4, %rdi
	jae	.LBB0_4
	movl	$1, %ecx
	vxorpd	%xmm0, %xmm0, %xmm0
	jmp	.LBB0_7
.LBB0_1:
	vxorps	%xmm0, %xmm0, %xmm0
	retq
.LBB0_4:
	movabsq	$9223372036854775804, %rcx
	andq	%rcx, %rdi
	negq	%rdi
	movl	$1, %ecx
	vxorpd	%xmm0, %xmm0, %xmm0
	.p2align	4
.LBB0_5:
	vmovsd	-8(%rsi,%rcx,8), %xmm1
	vmovsd	(%rsi,%rcx,8), %xmm2
	vfmadd231sd	-8(%rdx,%rcx,8), %xmm1, %xmm0
	vfmadd231sd	(%rdx,%rcx,8), %xmm2, %xmm0
	vmovsd	8(%rsi,%rcx,8), %xmm1
	vfmadd132sd	8(%rdx,%rcx,8), %xmm0, %xmm1
	vmovsd	16(%rsi,%rcx,8), %xmm0
	vfmadd132sd	16(%rdx,%rcx,8), %xmm1, %xmm0
	leaq	(%rdi,%rcx), %r8
	addq	$4, %r8
	addq	$4, %rcx
	cmpq	$1, %r8
	jne	.LBB0_5
	testq	%rax, %rax
	je	.LBB0_9
.LBB0_7:
	leaq	(%rdx,%rcx,8), %rdx
	addq	$-8, %rdx
	leaq	(%rsi,%rcx,8), %rcx
	addq	$-8, %rcx
	xorl	%esi, %esi
	.p2align	4
.LBB0_8:
	vmovsd	(%rcx,%rsi,8), %xmm1
	vfmadd231sd	(%rdx,%rsi,8), %xmm1, %xmm0
	incq	%rsi
	cmpq	%rsi, %rax
	jne	.LBB0_8
.LBB0_9:
	retq
.Lfunc_end0:
	.size	k_dot, .Lfunc_end0-k_dot
	.section	".note.GNU-stack","",@progbits
