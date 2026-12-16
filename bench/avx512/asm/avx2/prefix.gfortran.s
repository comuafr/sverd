	.file	"fortran.f90"
	.text
	.p2align 4
	.globl	k_prefix
	.type	k_prefix, @function
k_prefix:
	testq	%rdi, %rdi
	jle	.L5
	addq	$1, %rdi
	vxorpd	%xmm0, %xmm0, %xmm0
	movl	$1, %eax
	.p2align 5
	.p2align 4
	.p2align 3
.L3:
	vaddsd	-8(%rsi,%rax,8), %xmm0, %xmm0
	vmovsd	%xmm0, -8(%rdx,%rax,8)
	addq	$1, %rax
	cmpq	%rdi, %rax
	jne	.L3
.L5:
	ret
	.size	k_prefix, .-k_prefix
	.section	.note.GNU-stack,"",@progbits
