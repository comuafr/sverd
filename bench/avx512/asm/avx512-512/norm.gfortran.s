	.file	"fortran.f90"
	.text
	.p2align 4
	.globl	k_norm
	.type	k_norm, @function
k_norm:
	testq	%rdi, %rdi
	jle	.L8
	leaq	-1(%rdi), %rax
	cmpq	$6, %rax
	jbe	.L9
	movq	%rdi, %rcx
	xorl	%eax, %eax
	vxorpd	%xmm0, %xmm0, %xmm0
	shrq	$3, %rcx
	.p2align 4
	.p2align 3
.L4:
	movq	%rax, %rdx
	incq	%rax
	salq	$6, %rdx
	vmovupd	(%rsi,%rdx), %zmm1
	vmulpd	%zmm1, %zmm1, %zmm1
	vaddsd	%xmm1, %xmm0, %xmm0
	vunpckhpd	%xmm1, %xmm1, %xmm3
	valignq	$3, %ymm1, %ymm1, %ymm2
	vaddsd	%xmm3, %xmm0, %xmm0
	vextractf64x2	$1, %ymm1, %xmm3
	vextractf64x4	$0x1, %zmm1, %ymm1
	vaddsd	%xmm3, %xmm0, %xmm0
	vaddsd	%xmm2, %xmm0, %xmm0
	vunpckhpd	%xmm1, %xmm1, %xmm2
	vaddsd	%xmm1, %xmm0, %xmm0
	vaddsd	%xmm2, %xmm0, %xmm0
	vextractf64x2	$1, %ymm1, %xmm2
	valignq	$3, %ymm1, %ymm1, %ymm1
	vaddsd	%xmm2, %xmm0, %xmm0
	vaddsd	%xmm1, %xmm0, %xmm0
	cmpq	%rax, %rcx
	jne	.L4
	movq	%rdi, %rcx
	andq	$-8, %rcx
	testb	$7, %dil
	je	.L5
	leaq	1(%rcx), %rax
.L3:
	movq	%rdi, %rdx
	subq	%rcx, %rdx
	leaq	-1(%rdx), %r8
	cmpq	$2, %r8
	jbe	.L6
	vmovupd	(%rsi,%rcx,8), %ymm1
	vmulpd	%ymm1, %ymm1, %ymm1
	vaddsd	%xmm1, %xmm0, %xmm0
	vunpckhpd	%xmm1, %xmm1, %xmm2
	vaddsd	%xmm2, %xmm0, %xmm0
	vextractf64x2	$1, %ymm1, %xmm2
	valignq	$3, %ymm1, %ymm1, %ymm1
	vaddsd	%xmm2, %xmm0, %xmm0
	vaddsd	%xmm1, %xmm0, %xmm0
	testb	$3, %dl
	je	.L5
	andq	$-4, %rdx
	addq	%rdx, %rax
.L6:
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
	vzeroupper
	ret
	.p2align 4
	.p2align 3
.L8:
	vxorpd	%xmm0, %xmm0, %xmm0
	ret
.L9:
	xorl	%ecx, %ecx
	movl	$1, %eax
	vxorpd	%xmm0, %xmm0, %xmm0
	jmp	.L3
	.size	k_norm, .-k_norm
	.section	.note.GNU-stack,"",@progbits
