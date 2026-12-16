	.file	"fortran.f90"
	.text
	.p2align 4
	.globl	k_dot
	.type	k_dot, @function
k_dot:
	movq	%rdi, %r8
	movq	%rdx, %rcx
	testq	%rdi, %rdi
	jle	.L9
	leaq	-1(%rdi), %rax
	cmpq	$6, %rax
	jbe	.L10
	shrq	$3, %rdi
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%eax, %eax
	xorl	%edx, %edx
	.p2align 4
	.p2align 3
.L5:
	vmovupd	(%rcx,%rax), %zmm1
	vmulpd	(%rsi,%rax), %zmm1, %zmm1
	incq	%rdx
	addq	$64, %rax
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
	cmpq	%rdx, %rdi
	jne	.L5
	movq	%r8, %rdi
	andq	$-8, %rdi
	testb	$7, %r8b
	je	.L17
	leaq	1(%rdi), %rax
.L3:
	movq	%r8, %rdx
	subq	%rdi, %rdx
	leaq	-1(%rdx), %r9
	cmpq	$2, %r9
	jbe	.L7
	vmovupd	(%rsi,%rdi,8), %ymm1
	vmulpd	(%rcx,%rdi,8), %ymm1, %ymm1
	vaddsd	%xmm1, %xmm0, %xmm0
	vunpckhpd	%xmm1, %xmm1, %xmm2
	vaddsd	%xmm2, %xmm0, %xmm0
	vextractf64x2	$1, %ymm1, %xmm2
	valignq	$3, %ymm1, %ymm1, %ymm1
	vaddsd	%xmm2, %xmm0, %xmm0
	vaddsd	%xmm1, %xmm0, %xmm0
	testb	$3, %dl
	je	.L17
	andq	$-4, %rdx
	addq	%rdx, %rax
.L7:
	leaq	0(,%rax,8), %rdx
	addq	%rdx, %rsi
	addq	%rdx, %rcx
	vmovsd	-8(%rsi), %xmm5
	vfmadd231sd	-8(%rcx), %xmm5, %xmm0
	cmpq	%rax, %r8
	jle	.L17
	addq	$2, %rax
	vmovsd	(%rsi), %xmm6
	vfmadd231sd	(%rcx), %xmm6, %xmm0
	cmpq	%rax, %r8
	jl	.L17
	vmovsd	8(%rsi), %xmm7
	vfmadd231sd	8(%rcx), %xmm7, %xmm0
	vzeroupper
	ret
	.p2align 4
	.p2align 3
.L17:
	vzeroupper
	ret
	.p2align 4
	.p2align 3
.L9:
	vxorpd	%xmm0, %xmm0, %xmm0
	ret
.L10:
	xorl	%edi, %edi
	movl	$1, %eax
	vxorpd	%xmm0, %xmm0, %xmm0
	jmp	.L3
	.size	k_dot, .-k_dot
	.section	.note.GNU-stack,"",@progbits
