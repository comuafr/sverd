	.file	"fortran.f90"
	.text
	.p2align 4
	.globl	k_expsum
	.type	k_expsum, @function
k_expsum:
	testq	%rdi, %rdi
	jle	.L7
	leaq	8(%rsp), %r10
	andq	$-32, %rsp
	leaq	-1(%rdi), %rax
	pushq	-8(%r10)
	pushq	%rbp
	movq	%rsp, %rbp
	pushq	%r14
	pushq	%r13
	movq	%rdi, %r13
	pushq	%r12
	movq	%rsi, %r12
	pushq	%r10
	pushq	%rbx
	subq	$40, %rsp
	cmpq	$2, %rax
	jbe	.L8
	movq	%rdi, %r14
	xorl	%ebx, %ebx
	vxorpd	%xmm1, %xmm1, %xmm1
	shrq	$2, %r14
	.p2align 4
	.p2align 3
.L5:
	movq	%rbx, %rax
	vmovsd	%xmm1, -56(%rbp)
	addq	$1, %rbx
	salq	$5, %rax
	vmovupd	(%r12,%rax), %ymm0
	call	_ZGVdN4v_exp@PLT
	vmovsd	-56(%rbp), %xmm1
	vunpckhpd	%xmm0, %xmm0, %xmm2
	vaddsd	%xmm0, %xmm1, %xmm1
	vaddsd	%xmm2, %xmm1, %xmm1
	vextractf64x2	$1, %ymm0, %xmm2
	valignq	$3, %ymm0, %ymm0, %ymm0
	vaddsd	%xmm2, %xmm1, %xmm1
	vaddsd	%xmm0, %xmm1, %xmm1
	cmpq	%rbx, %r14
	jne	.L5
	movq	%r13, %rbx
	andq	$-4, %rbx
	testb	$3, %r13b
	je	.L9
	addq	$1, %rbx
	vzeroupper
.L3:
	leaq	(%r12,%rbx,8), %r12
	vmovsd	%xmm1, -56(%rbp)
	vmovsd	-8(%r12), %xmm0
	call	exp@PLT
	vmovsd	-56(%rbp), %xmm1
	vaddsd	%xmm0, %xmm1, %xmm1
	cmpq	%rbx, %r13
	jle	.L1
	vmovsd	(%r12), %xmm0
	vmovsd	%xmm1, -56(%rbp)
	addq	$2, %rbx
	call	exp@PLT
	vmovsd	-56(%rbp), %xmm1
	vaddsd	%xmm0, %xmm1, %xmm1
	cmpq	%rbx, %r13
	jl	.L1
	vmovsd	8(%r12), %xmm0
	vmovsd	%xmm1, -56(%rbp)
	call	exp@PLT
	vmovsd	-56(%rbp), %xmm1
	vaddsd	%xmm0, %xmm1, %xmm1
.L1:
	addq	$40, %rsp
	vmovapd	%xmm1, %xmm0
	popq	%rbx
	popq	%r10
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%rbp
	leaq	-8(%r10), %rsp
	ret
	.p2align 4,,10
	.p2align 3
.L9:
	vzeroupper
	jmp	.L1
	.p2align 4,,10
	.p2align 3
.L7:
	vxorpd	%xmm1, %xmm1, %xmm1
	vmovapd	%xmm1, %xmm0
	ret
.L8:
	movl	$1, %ebx
	vxorpd	%xmm1, %xmm1, %xmm1
	jmp	.L3
	.size	k_expsum, .-k_expsum
	.section	.note.GNU-stack,"",@progbits
