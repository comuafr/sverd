	.file	"fortran.f90"
	.text
	.p2align 4
	.globl	k_dot
	.type	k_dot, @function
k_dot:
	movq	%rdx, %rcx
	testq	%rdi, %rdi
	jle	.L9
	leaq	-1(%rdi), %rax
	cmpq	$2, %rax
	jbe	.L10
	movq	%rdi, %r8
	xorl	%eax, %eax
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%edx, %edx
	shrq	$2, %r8
	.p2align 6
	.p2align 4
	.p2align 3
.L5:
	vmovupd	(%rcx,%rax), %ymm1
	vmulpd	(%rsi,%rax), %ymm1, %ymm1
	addq	$1, %rdx
	addq	$32, %rax
	vaddsd	%xmm1, %xmm0, %xmm0
	vunpckhpd	%xmm1, %xmm1, %xmm2
	vaddsd	%xmm2, %xmm0, %xmm0
	vextractf64x2	$1, %ymm1, %xmm2
	valignq	$3, %ymm1, %ymm1, %ymm1
	vaddsd	%xmm2, %xmm0, %xmm0
	vaddsd	%xmm1, %xmm0, %xmm0
	cmpq	%rdx, %r8
	jne	.L5
	movq	%rdi, %rax
	andq	$-4, %rax
	testb	$3, %dil
	je	.L17
	leaq	1(%rax), %rdx
	vzeroupper
.L3:
	subq	%rax, %rdi
	cmpq	$1, %rdi
	je	.L7
	vmovupd	(%rcx,%rax,8), %xmm1
	vmulpd	(%rsi,%rax,8), %xmm1, %xmm1
	vaddsd	%xmm1, %xmm0, %xmm0
	vunpckhpd	%xmm1, %xmm1, %xmm1
	vaddsd	%xmm1, %xmm0, %xmm0
	testb	$1, %dil
	je	.L1
	andq	$-2, %rdi
	addq	%rdi, %rdx
.L7:
	vmovsd	-8(%rsi,%rdx,8), %xmm4
	vfmadd231sd	-8(%rcx,%rdx,8), %xmm4, %xmm0
	ret
	.p2align 4,,10
	.p2align 3
.L17:
	vzeroupper
.L1:
	ret
	.p2align 4,,10
	.p2align 3
.L9:
	vxorpd	%xmm0, %xmm0, %xmm0
	ret
.L10:
	xorl	%eax, %eax
	movl	$1, %edx
	vxorpd	%xmm0, %xmm0, %xmm0
	jmp	.L3
	.size	k_dot, .-k_dot
	.section	.note.GNU-stack,"",@progbits
