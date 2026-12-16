	.file	"fortran.f90"
	.text
	.p2align 4
	.globl	k_daxpy
	.type	k_daxpy, @function
k_daxpy:
	vmovapd	%xmm0, %xmm2
	movq	%rdx, %rcx
	testq	%rdi, %rdi
	jle	.L25
	leaq	-1(%rdi), %rax
	cmpq	$6, %rax
	jbe	.L10
	movq	%rdi, %r8
	vbroadcastsd	%xmm0, %zmm1
	xorl	%eax, %eax
	xorl	%edx, %edx
	shrq	$3, %r8
	.p2align 6
	.p2align 4
	.p2align 3
.L4:
	vmovupd	(%rsi,%rax), %zmm0
	vfmadd213pd	(%rcx,%rax), %zmm1, %zmm0
	incq	%rdx
	vmovupd	%zmm0, (%rcx,%rax)
	addq	$64, %rax
	cmpq	%rdx, %r8
	jne	.L4
	movq	%rdi, %rax
	andq	$-8, %rax
	testb	$7, %dil
	je	.L24
	leaq	1(%rax), %rdx
.L3:
	subq	%rax, %rdi
	leaq	-1(%rdi), %r8
	cmpq	$2, %r8
	jbe	.L11
	vmovupd	(%rcx,%rax,8), %ymm3
	vbroadcastsd	%xmm2, %ymm0
	vfmadd132pd	(%rsi,%rax,8), %ymm3, %ymm0
	vmovupd	%ymm0, (%rcx,%rax,8)
	testb	$3, %dil
	je	.L24
	movq	%rdi, %r8
	andq	$-4, %r8
	addq	%r8, %rdx
.L6:
	subq	%r8, %rdi
	cmpq	$1, %rdi
	je	.L8
	addq	%r8, %rax
	vmovddup	%xmm2, %xmm0
	vmovupd	(%rcx,%rax,8), %xmm4
	vfmadd132pd	(%rsi,%rax,8), %xmm4, %xmm0
	vmovupd	%xmm0, (%rcx,%rax,8)
	testb	$1, %dil
	je	.L24
	andq	$-2, %rdi
	addq	%rdi, %rdx
.L8:
	vmovsd	-8(%rcx,%rdx,8), %xmm5
	vfmadd132sd	-8(%rsi,%rdx,8), %xmm5, %xmm2
	vmovsd	%xmm2, -8(%rcx,%rdx,8)
	vzeroupper
	ret
	.p2align 4
	.p2align 3
.L24:
	vzeroupper
.L25:
	ret
.L10:
	xorl	%eax, %eax
	movl	$1, %edx
	jmp	.L3
.L11:
	xorl	%r8d, %r8d
	jmp	.L6
	.size	k_daxpy, .-k_daxpy
	.section	.note.GNU-stack,"",@progbits
