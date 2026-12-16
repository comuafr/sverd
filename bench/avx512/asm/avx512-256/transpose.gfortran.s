	.file	"fortran.f90"
	.text
	.p2align 4
	.globl	k_transpose
	.type	k_transpose, @function
k_transpose:
	movq	%rdi, %rax
	testq	%rdi, %rdi
	jle	.L7
	movq	%rdi, %r9
	leaq	-8(%rdx), %rcx
	leaq	1(%rax), %r8
	negq	%r9
	leaq	0(,%rdi,8), %rdi
	.p2align 4
	.p2align 3
.L4:
	movq	%rsi, %rdx
	movl	$1, %eax
	.p2align 5
	.p2align 4
	.p2align 3
.L3:
	vmovsd	(%rdx), %xmm0
	addq	%rdi, %rdx
	vmovsd	%xmm0, (%rcx,%rax,8)
	addq	$1, %rax
	cmpq	%r8, %rax
	jne	.L3
	addq	$1, %r9
	addq	$8, %rsi
	addq	%rdi, %rcx
	testq	%r9, %r9
	jne	.L4
.L7:
	ret
	.size	k_transpose, .-k_transpose
	.section	.note.GNU-stack,"",@progbits
