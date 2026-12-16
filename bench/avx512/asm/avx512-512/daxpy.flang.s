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
	cmpq	$8, %rdi
	jae	.LBB0_3
	movq	%rdi, %rax
	jmp	.LBB0_12
.LBB0_3:
	movabsq	$9223372036854775776, %rcx
	cmpq	$32, %rdi
	jae	.LBB0_5
	xorl	%r8d, %r8d
	jmp	.LBB0_9
.LBB0_5:
	movq	%rdi, %r8
	andq	%rcx, %r8
	vbroadcastsd	%xmm0, %zmm1
	movl	%edi, %eax
	andl	$31, %eax
	xorl	%r10d, %r10d
	leaq	1(%r8), %r9
	.p2align	4
.LBB0_6:
	vmovupd	(%rsi,%r10,8), %zmm2
	vmovupd	64(%rsi,%r10,8), %zmm3
	vmovupd	128(%rsi,%r10,8), %zmm4
	vmovupd	192(%rsi,%r10,8), %zmm5
	vfmadd213pd	(%rdx,%r10,8), %zmm1, %zmm2
	vfmadd213pd	64(%rdx,%r10,8), %zmm1, %zmm3
	vfmadd213pd	128(%rdx,%r10,8), %zmm1, %zmm4
	vfmadd213pd	192(%rdx,%r10,8), %zmm1, %zmm5
	vmovupd	%zmm2, (%rdx,%r10,8)
	vmovupd	%zmm3, 64(%rdx,%r10,8)
	vmovupd	%zmm4, 128(%rdx,%r10,8)
	vmovupd	%zmm5, 192(%rdx,%r10,8)
	addq	$32, %r10
	cmpq	%r10, %r8
	jne	.LBB0_6
	cmpq	%r8, %rdi
	je	.LBB0_14
	testb	$24, %dil
	je	.LBB0_12
.LBB0_9:
	addq	$24, %rcx
	vbroadcastsd	%xmm0, %zmm1
	movl	%edi, %eax
	andl	$7, %eax
	andq	%rdi, %rcx
	leaq	1(%rcx), %r9
	.p2align	4
.LBB0_10:
	vmovupd	(%rsi,%r8,8), %zmm2
	vfmadd213pd	(%rdx,%r8,8), %zmm1, %zmm2
	vmovupd	%zmm2, (%rdx,%r8,8)
	addq	$8, %r8
	cmpq	%r8, %rcx
	jne	.LBB0_10
	cmpq	%rcx, %rdi
	je	.LBB0_14
.LBB0_12:
	leaq	-8(%rdx,%r9,8), %rcx
	leaq	-8(%rsi,%r9,8), %rdx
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
