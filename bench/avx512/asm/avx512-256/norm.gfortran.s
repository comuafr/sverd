	.file	"fortran.f90"
	.text
	.p2align 4
	.globl	k_norm
	.type	k_norm, @function
k_norm:
	testq	%rdi, %rdi
	jle	.L6
	leaq	-1(%rdi), %rax
	cmpq	$2, %rax
	jbe	.L7
	movq	%rdi, %rcx
	xorl	%eax, %eax
	vxorpd	%xmm0, %xmm0, %xmm0
	shrq	$2, %rcx
	.p2align 6
	.p2align 4
	.p2align 3
.L4:
	movq	%rax, %rdx
	addq	$1, %rax
	salq	$5, %rdx
	vmovupd	(%rsi,%rdx), %ymm1
	vmulpd	%ymm1, %ymm1, %ymm1
	vaddsd	%xmm1, %xmm0, %xmm0
	vunpckhpd	%xmm1, %xmm1, %xmm2
	vaddsd	%xmm2, %xmm0, %xmm0
	vextractf64x2	$1, %ymm1, %xmm2
	valignq	$3, %ymm1, %ymm1, %ymm1
	vaddsd	%xmm2, %xmm0, %xmm0
	vaddsd	%xmm1, %xmm0, %xmm0
	cmpq	%rax, %rcx
	jne	.L4
	movq	%rdi, %rax
	andq	$-4, %rax
	testb	$3, %dil
	je	.L9
	addq	$1, %rax
	vzeroupper
.L3:
	leaq	(%rsi,%rax,8), %rdx
	vmovsd	-8(%rdx), %xmm1
	vfmadd231sd	%xmm1, %xmm1, %xmm0
	cmpq	%rax, %rdi
	jle	.L5
	vmovsd	(%rdx), %xmm1
	addq	$2, %rax
	vfmadd231sd	%xmm1, %xmm1, %xmm0
	cmpq	%rax, %rdi
	jl	.L5
	vmovsd	8(%rdx), %xmm1
	vfmadd231sd	%xmm1, %xmm1, %xmm0
.L5:
	vsqrtsd	%xmm0, %xmm0, %xmm0
	ret
	.p2align 4,,10
	.p2align 3
.L9:
	vzeroupper
	vsqrtsd	%xmm0, %xmm0, %xmm0
	ret
	.p2align 4,,10
	.p2align 3
.L6:
	vxorpd	%xmm0, %xmm0, %xmm0
	ret
.L7:
	movl	$1, %eax
	vxorpd	%xmm0, %xmm0, %xmm0
	jmp	.L3
	.size	k_norm, .-k_norm
	.section	.note.GNU-stack,"",@progbits
