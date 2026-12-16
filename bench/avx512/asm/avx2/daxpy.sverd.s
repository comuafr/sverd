	.att_syntax
	.file	"daxpy.sverd"
	.text
	.globl	k_daxpy
	.p2align	4
	.type	k_daxpy,@function
k_daxpy:
	testq	%rdi, %rdi
	jle	.LBB0_13
	cmpq	$4, %rdi
	jae	.LBB0_4
	xorl	%eax, %eax
	jmp	.LBB0_3
.LBB0_4:
	movabsq	$9223372036854775792, %rcx
	cmpq	$16, %rdi
	jae	.LBB0_6
	xorl	%eax, %eax
	jmp	.LBB0_10
.LBB0_6:
	movq	%rdi, %rax
	andq	%rcx, %rax
	vbroadcastsd	%xmm0, %ymm1
	xorl	%r8d, %r8d
	.p2align	4
.LBB0_7:
	vmovupd	(%rsi,%r8,8), %ymm2
	vmovupd	32(%rsi,%r8,8), %ymm3
	vmovupd	64(%rsi,%r8,8), %ymm4
	vmovupd	96(%rsi,%r8,8), %ymm5
	vfmadd213pd	(%rdx,%r8,8), %ymm1, %ymm2
	vfmadd213pd	32(%rdx,%r8,8), %ymm1, %ymm3
	vfmadd213pd	64(%rdx,%r8,8), %ymm1, %ymm4
	vfmadd213pd	96(%rdx,%r8,8), %ymm1, %ymm5
	vmovupd	%ymm2, (%rdx,%r8,8)
	vmovupd	%ymm3, 32(%rdx,%r8,8)
	vmovupd	%ymm4, 64(%rdx,%r8,8)
	vmovupd	%ymm5, 96(%rdx,%r8,8)
	addq	$16, %r8
	cmpq	%r8, %rax
	jne	.LBB0_7
	cmpq	%rax, %rdi
	je	.LBB0_13
	testb	$12, %dil
	je	.LBB0_3
.LBB0_10:
	movq	%rax, %r8
	addq	$12, %rcx
	movq	%rcx, %rax
	andq	%rdi, %rax
	vbroadcastsd	%xmm0, %ymm1
	.p2align	4
.LBB0_11:
	vmovupd	(%rsi,%r8,8), %ymm2
	vfmadd213pd	(%rdx,%r8,8), %ymm1, %ymm2
	vmovupd	%ymm2, (%rdx,%r8,8)
	addq	$4, %r8
	cmpq	%r8, %rax
	jne	.LBB0_11
	jmp	.LBB0_12
.LBB0_3:
	vmovsd	(%rsi,%rax,8), %xmm1
	vfmadd213sd	(%rdx,%rax,8), %xmm0, %xmm1
	vmovsd	%xmm1, (%rdx,%rax,8)
	incq	%rax
.LBB0_12:
	cmpq	%rax, %rdi
	jne	.LBB0_3
.LBB0_13:
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_daxpy, .Lfunc_end0-k_daxpy

	.section	".note.GNU-stack","",@progbits
