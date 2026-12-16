	.att_syntax
	.file	"FIRModule"
	.text
	.globl	k_norm
	.p2align	4
	.type	k_norm,@function
k_norm:
	testq	%rdi, %rdi
	jle	.LBB0_10
	movl	%edi, %eax
	andl	$7, %eax
	cmpq	$8, %rdi
	jae	.LBB0_3
	movl	$1, %ecx
	vxorpd	%xmm0, %xmm0, %xmm0
	jmp	.LBB0_7
.LBB0_10:
	vxorps	%xmm0, %xmm0, %xmm0
	retq
.LBB0_3:
	movabsq	$9223372036854775800, %rcx
	vxorpd	%xmm0, %xmm0, %xmm0
	andq	%rcx, %rdi
	xorl	%ecx, %ecx
	.p2align	4
.LBB0_4:
	vmovsd	(%rsi,%rcx,8), %xmm1
	vmovsd	8(%rsi,%rcx,8), %xmm2
	vmovsd	40(%rsi,%rcx,8), %xmm3
	vfmadd213sd	%xmm0, %xmm1, %xmm1
	vmovsd	16(%rsi,%rcx,8), %xmm0
	vfmadd231sd	%xmm2, %xmm2, %xmm1
	vmovsd	24(%rsi,%rcx,8), %xmm2
	vfmadd213sd	%xmm1, %xmm0, %xmm0
	vfmadd213sd	%xmm0, %xmm2, %xmm2
	vmovsd	32(%rsi,%rcx,8), %xmm0
	vfmadd213sd	%xmm2, %xmm0, %xmm0
	vmovsd	48(%rsi,%rcx,8), %xmm2
	vfmadd213sd	%xmm0, %xmm3, %xmm3
	vmovsd	56(%rsi,%rcx,8), %xmm0
	addq	$8, %rcx
	vfmadd213sd	%xmm3, %xmm2, %xmm2
	vfmadd213sd	%xmm2, %xmm0, %xmm0
	cmpq	%rcx, %rdi
	jne	.LBB0_4
	testq	%rax, %rax
	je	.LBB0_9
	incq	%rcx
.LBB0_7:
	leaq	-8(%rsi,%rcx,8), %rcx
	xorl	%edx, %edx
	.p2align	4
.LBB0_8:
	vmovsd	(%rcx,%rdx,8), %xmm1
	incq	%rdx
	vfmadd231sd	%xmm1, %xmm1, %xmm0
	cmpq	%rdx, %rax
	jne	.LBB0_8
.LBB0_9:
	vsqrtsd	%xmm0, %xmm0, %xmm0
	retq
.Lfunc_end0:
	.size	k_norm, .Lfunc_end0-k_norm
	.section	".note.GNU-stack","",@progbits
