	.att_syntax
	.file	"FIRModule"
	.text
	.globl	k_daxpy
	.p2align	4
	.type	k_daxpy,@function
k_daxpy:
	testq	%rdi, %rdi
	jle	.LBB0_14
	movl	$1, %r9d
	cmpq	$4, %rdi
	jae	.LBB0_3
	movq	%rdi, %rax
	jmp	.LBB0_12
.LBB0_3:
	movabsq	$9223372036854775792, %rcx
	cmpq	$16, %rdi
	jae	.LBB0_5
	xorl	%r8d, %r8d
	jmp	.LBB0_9
.LBB0_5:
	movq	%rdi, %r8
	andq	%rcx, %r8
	movl	%edi, %eax
	andl	$15, %eax
	leaq	1(%r8), %r9
	vbroadcastsd	%xmm0, %ymm1
	xorl	%r10d, %r10d
	.p2align	4
.LBB0_6:
	vmovupd	(%rsi,%r10,8), %ymm2
	vmovupd	32(%rsi,%r10,8), %ymm3
	vmovupd	64(%rsi,%r10,8), %ymm4
	vmovupd	96(%rsi,%r10,8), %ymm5
	vfmadd213pd	(%rdx,%r10,8), %ymm1, %ymm2
	vfmadd213pd	32(%rdx,%r10,8), %ymm1, %ymm3
	vfmadd213pd	64(%rdx,%r10,8), %ymm1, %ymm4
	vfmadd213pd	96(%rdx,%r10,8), %ymm1, %ymm5
	vmovupd	%ymm2, (%rdx,%r10,8)
	vmovupd	%ymm3, 32(%rdx,%r10,8)
	vmovupd	%ymm4, 64(%rdx,%r10,8)
	vmovupd	%ymm5, 96(%rdx,%r10,8)
	addq	$16, %r10
	cmpq	%r10, %r8
	jne	.LBB0_6
	cmpq	%r8, %rdi
	je	.LBB0_14
	testb	$12, %dil
	je	.LBB0_12
.LBB0_9:
	addq	$12, %rcx
	andq	%rdi, %rcx
	movl	%edi, %eax
	andl	$3, %eax
	leaq	1(%rcx), %r9
	vbroadcastsd	%xmm0, %ymm1
	.p2align	4
.LBB0_10:
	vmovupd	(%rsi,%r8,8), %ymm2
	vfmadd213pd	(%rdx,%r8,8), %ymm1, %ymm2
	vmovupd	%ymm2, (%rdx,%r8,8)
	addq	$4, %r8
	cmpq	%r8, %rcx
	jne	.LBB0_10
	cmpq	%rcx, %rdi
	je	.LBB0_14
.LBB0_12:
	leaq	(%rdx,%r9,8), %rcx
	addq	$-8, %rcx
	leaq	(%rsi,%r9,8), %rdx
	addq	$-8, %rdx
	xorl	%esi, %esi
	.p2align	4
.LBB0_13:
	vmovsd	(%rdx,%rsi,8), %xmm1
	vfmadd213sd	(%rcx,%rsi,8), %xmm0, %xmm1
	vmovsd	%xmm1, (%rcx,%rsi,8)
	incq	%rsi
	cmpq	%rsi, %rax
	jne	.LBB0_13
.LBB0_14:
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_daxpy, .Lfunc_end0-k_daxpy
	.section	".note.GNU-stack","",@progbits
