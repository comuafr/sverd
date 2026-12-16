	.file	"fortran.f90"
	.text
	.p2align 4
	.globl	k_transpose
	.type	k_transpose, @function
k_transpose:
	testq	%rdi, %rdi
	jle	.L13
	movq	%rdi, %r9
	movq	%rdi, %r8
	movq	%rdi, %r10
	pushq	%r13
	salq	$4, %r9
	shrq	%r8
	pushq	%r12
	movq	%rdx, %r13
	pushq	%rbp
	negq	%r10
	pushq	%rbx
	movq	%rsi, %rbp
	movq	%rsi, %rbx
	movq	$-1, %r11
	.p2align 4
	.p2align 3
.L7:
	cmpq	$1, %rdi
	je	.L8
.L6:
	leaq	8(%r13,%r11,8), %rsi
	movq	%rbx, %rdx
	xorl	%eax, %eax
	.p2align 6
	.p2align 4
	.p2align 3
.L4:
	vmovsd	(%rdx), %xmm0
	vmovhpd	(%rdx,%rdi,8), %xmm0, %xmm0
	movq	%rax, %rcx
	incq	%rax
	salq	$4, %rcx
	addq	%r9, %rdx
	vmovupd	%xmm0, (%rsi,%rcx)
	cmpq	%rax, %r8
	jne	.L4
	testb	$1, %dil
	je	.L5
	movq	%rdi, %rax
	orq	$1, %rax
.L3:
	leaq	(%rax,%r11), %rdx
	imulq	%rdi, %rax
	addq	%rdi, %r11
	addq	$8, %rbx
	addq	%r10, %rax
	incq	%r10
	vmovsd	0(%rbp,%rax,8), %xmm0
	vmovsd	%xmm0, 0(%r13,%rdx,8)
	testq	%r10, %r10
	jne	.L7
.L11:
	popq	%rbx
	popq	%rbp
	popq	%r12
	popq	%r13
	ret
	.p2align 4
	.p2align 3
.L5:
	incq	%r10
	je	.L11
	addq	%rdi, %r11
	addq	$8, %rbx
	jmp	.L6
	.p2align 4
	.p2align 3
.L8:
	movl	$1, %eax
	jmp	.L3
.L13:
	ret
	.size	k_transpose, .-k_transpose
	.section	.note.GNU-stack,"",@progbits
