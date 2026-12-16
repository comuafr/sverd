	.file	"fortran.f90"
	.text
	.p2align 4
	.globl	k_spmv
	.type	k_spmv, @function
k_spmv:
	pushq	%rbx
	movq	%rdi, %rbx
	testq	%rdi, %rdi
	jle	.L9
	movq	%rsi, %r11
	movq	%rcx, %rdi
	movq	%rdx, %rsi
	xorl	%r10d, %r10d
	.p2align 4
	.p2align 3
.L5:
	movslq	(%r11,%r10,4), %rax
	addq	$1, %r10
	vxorpd	%xmm1, %xmm1, %xmm1
	movl	(%r11,%r10,4), %ecx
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
	cmpq	%rbx, %r10
	jne	.L5
.L9:
	popq	%rbx
	ret
	.size	k_spmv, .-k_spmv
	.section	.note.GNU-stack,"",@progbits
