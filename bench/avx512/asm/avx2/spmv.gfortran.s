	.file	"fortran.f90"
	.text
	.p2align 4
	.globl	k_spmv
	.type	k_spmv, @function
k_spmv:
	movq	%rdi, %r11
	testq	%rdi, %rdi
	jle	.L11
	pushq	%rbx
	movq	%rcx, %rdi
	movq	%rsi, %rbx
	xorl	%r10d, %r10d
	movq	%rdx, %rsi
	.p2align 4
	.p2align 3
.L5:
	movslq	(%rbx,%r10,4), %rax
	addq	$1, %r10
	vxorpd	%xmm1, %xmm1, %xmm1
	movl	(%rbx,%r10,4), %ecx
	cmpl	%eax, %ecx
	jle	.L3
	.p2align 5
	.p2align 4
	.p2align 3
.L4:
	movslq	(%rsi,%rax,4), %rdx
	vmovsd	(%r8,%rdx,8), %xmm0
	vmulsd	(%rdi,%rax,8), %xmm0, %xmm0
	addq	$1, %rax
	vaddsd	%xmm0, %xmm1, %xmm1
	cmpl	%eax, %ecx
	jg	.L4
.L3:
	vmovsd	%xmm1, -8(%r9,%r10,8)
	cmpq	%r11, %r10
	jne	.L5
	popq	%rbx
	ret
.L11:
	ret
	.size	k_spmv, .-k_spmv
	.section	.note.GNU-stack,"",@progbits
