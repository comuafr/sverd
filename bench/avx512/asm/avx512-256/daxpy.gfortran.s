	.file	"fortran.f90"
	.text
	.p2align 4
	.globl	k_daxpy
	.type	k_daxpy, @function
k_daxpy:
	vmovapd	%xmm0, %xmm2
	movq	%rdx, %rcx
	testq	%rdi, %rdi
	jle	.L17
	leaq	-1(%rdi), %rax
	cmpq	$2, %rax
	jbe	.L8
	movq	%rdi, %r8
	vbroadcastsd	%xmm0, %ymm1
	xorl	%eax, %eax
	xorl	%edx, %edx
	shrq	$2, %r8
	.p2align 6
	.p2align 4
	.p2align 3
.L4:
	vmovupd	(%rsi,%rax), %ymm0
	vfmadd213pd	(%rcx,%rax), %ymm1, %ymm0
	addq	$1, %rdx
	vmovupd	%ymm0, (%rcx,%rax)
	addq	$32, %rax
	cmpq	%rdx, %r8
	jne	.L4
	movq	%rdi, %rax
	andq	$-4, %rax
	testb	$3, %dil
	je	.L16
	leaq	1(%rax), %rdx
	vzeroupper
.L3:
	subq	%rax, %rdi
	cmpq	$1, %rdi
	je	.L6
	vmovupd	(%rcx,%rax,8), %xmm3
	vmovddup	%xmm2, %xmm0
	vfmadd132pd	(%rsi,%rax,8), %xmm3, %xmm0
	vmovupd	%xmm0, (%rcx,%rax,8)
	testb	$1, %dil
	je	.L17
	andq	$-2, %rdi
	addq	%rdi, %rdx
.L6:
	vmovsd	-8(%rcx,%rdx,8), %xmm4
	vfmadd132sd	-8(%rsi,%rdx,8), %xmm4, %xmm2
	vmovsd	%xmm2, -8(%rcx,%rdx,8)
	ret
	.p2align 4,,10
	.p2align 3
.L16:
	vzeroupper
.L17:
	ret
.L8:
	xorl	%eax, %eax
	movl	$1, %edx
	jmp	.L3
	.size	k_daxpy, .-k_daxpy
	.section	.note.GNU-stack,"",@progbits
