	.file	"fortran.f90"
	.text
	.p2align 4
	.globl	k_expsum
	.type	k_expsum, @function
k_expsum:
	testq	%rdi, %rdi
	jle	.L9
	leaq	8(%rsp), %r10
	andq	$-64, %rsp
	leaq	-1(%rdi), %rax
	pushq	-8(%r10)
	pushq	%rbp
	movq	%rsp, %rbp
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%r10
	pushq	%rbx
	movq	%rsi, %r12
	movq	%rdi, %r13
	subq	$72, %rsp
	cmpq	$6, %rax
	jbe	.L10
	movq	%rdi, %r14
	xorl	%ebx, %ebx
	vxorpd	%xmm1, %xmm1, %xmm1
	shrq	$3, %r14
	.p2align 4
	.p2align 3
.L5:
	vmovsd	%xmm1, -56(%rbp)
	movq	%rbx, %rax
	incq	%rbx
	salq	$6, %rax
	vmovupd	(%r12,%rax), %zmm0
	call	_ZGVeN8v_exp@PLT
	vmovsd	-56(%rbp), %xmm1
	vunpckhpd	%xmm0, %xmm0, %xmm3
	valignq	$3, %ymm0, %ymm0, %ymm2
	vaddsd	%xmm0, %xmm1, %xmm1
	vaddsd	%xmm3, %xmm1, %xmm1
	vextractf64x2	$1, %ymm0, %xmm3
	vextractf64x4	$0x1, %zmm0, %ymm0
	vaddsd	%xmm3, %xmm1, %xmm1
	vaddsd	%xmm2, %xmm1, %xmm1
	vunpckhpd	%xmm0, %xmm0, %xmm2
	vaddsd	%xmm0, %xmm1, %xmm1
	vaddsd	%xmm2, %xmm1, %xmm1
	vextractf64x2	$1, %ymm0, %xmm2
	valignq	$3, %ymm0, %ymm0, %ymm0
	vaddsd	%xmm2, %xmm1, %xmm1
	vaddsd	%xmm0, %xmm1, %xmm1
	cmpq	%rbx, %r14
	jne	.L5
	movq	%r13, %rax
	andq	$-8, %rax
	testb	$7, %r13b
	je	.L15
	leaq	1(%rax), %rbx
.L3:
	movq	%r13, %r14
	subq	%rax, %r14
	leaq	-1(%r14), %rdx
	cmpq	$2, %rdx
	jbe	.L7
	vmovupd	(%r12,%rax,8), %ymm0
	vmovsd	%xmm1, -56(%rbp)
	call	_ZGVdN4v_exp@PLT
	vmovsd	-56(%rbp), %xmm1
	vunpckhpd	%xmm0, %xmm0, %xmm2
	vaddsd	%xmm0, %xmm1, %xmm1
	vaddsd	%xmm2, %xmm1, %xmm1
	vextractf64x2	$1, %ymm0, %xmm2
	valignq	$3, %ymm0, %ymm0, %ymm0
	vaddsd	%xmm2, %xmm1, %xmm1
	vaddsd	%xmm0, %xmm1, %xmm1
	testb	$3, %r14b
	je	.L15
	andq	$-4, %r14
	addq	%r14, %rbx
.L7:
	leaq	(%r12,%rbx,8), %r12
	vmovsd	%xmm1, -56(%rbp)
	vmovsd	-8(%r12), %xmm0
	vzeroupper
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
	addq	$72, %rsp
	vmovapd	%xmm1, %xmm0
	popq	%rbx
	popq	%r10
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%rbp
	leaq	-8(%r10), %rsp
	ret
	.p2align 4
	.p2align 3
.L15:
	vzeroupper
	jmp	.L1
	.p2align 4
	.p2align 3
.L9:
	vxorpd	%xmm1, %xmm1, %xmm1
	vmovapd	%xmm1, %xmm0
	ret
.L10:
	xorl	%eax, %eax
	movl	$1, %ebx
	vxorpd	%xmm1, %xmm1, %xmm1
	jmp	.L3
	.size	k_expsum, .-k_expsum
	.section	.note.GNU-stack,"",@progbits
