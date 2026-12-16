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
	andl	$7, %eax
	cmpq	$8, %rdi
	jae	.LBB0_4
	movl	$1, %ecx
	vxorpd	%xmm0, %xmm0, %xmm0
	jmp	.LBB0_8
.LBB0_1:
	vxorps	%xmm0, %xmm0, %xmm0
	retq
.LBB0_4:
	movabsq	$9223372036854775800, %rcx
	vxorpd	%xmm0, %xmm0, %xmm0
	andq	%rcx, %rdi
	xorl	%ecx, %ecx
	.p2align	4
.LBB0_5:
	vmovsd	(%rsi,%rcx,8), %xmm1
	vmovsd	8(%rsi,%rcx,8), %xmm2
	vfmadd231sd	(%rdx,%rcx,8), %xmm1, %xmm0
	vmovsd	16(%rsi,%rcx,8), %xmm1
	vfmadd231sd	8(%rdx,%rcx,8), %xmm2, %xmm0
	vfmadd132sd	16(%rdx,%rcx,8), %xmm0, %xmm1
	vmovsd	24(%rsi,%rcx,8), %xmm0
	vfmadd132sd	24(%rdx,%rcx,8), %xmm1, %xmm0
	vmovsd	32(%rsi,%rcx,8), %xmm1
	vfmadd132sd	32(%rdx,%rcx,8), %xmm0, %xmm1
	vmovsd	40(%rsi,%rcx,8), %xmm0
	vfmadd132sd	40(%rdx,%rcx,8), %xmm1, %xmm0
	vmovsd	48(%rsi,%rcx,8), %xmm1
	vfmadd132sd	48(%rdx,%rcx,8), %xmm0, %xmm1
	vmovsd	56(%rsi,%rcx,8), %xmm0
	vfmadd132sd	56(%rdx,%rcx,8), %xmm1, %xmm0
	addq	$8, %rcx
	cmpq	%rcx, %rdi
	jne	.LBB0_5
	testq	%rax, %rax
	je	.LBB0_10
	incq	%rcx
.LBB0_8:
	leaq	-8(%rdx,%rcx,8), %rdx
	leaq	-8(%rsi,%rcx,8), %rcx
	xorl	%esi, %esi
	.p2align	4
.LBB0_9:
	vmovsd	(%rcx,%rsi,8), %xmm1
	vfmadd231sd	(%rdx,%rsi,8), %xmm1, %xmm0
	incq	%rsi
	cmpq	%rsi, %rax
	jne	.LBB0_9
.LBB0_10:
	retq
.Lfunc_end0:
	.size	k_dot, .Lfunc_end0-k_dot
	.section	".note.GNU-stack","",@progbits
