	.att_syntax
	.file	"FIRModule"
	.text
	.globl	k_dgemm
	.p2align	4
	.type	k_dgemm,@function
k_dgemm:
	pushq	%rbp
	pushq	%r15
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%rbx
	movq	%rdx, -8(%rsp)
	movq	%rsi, -24(%rsp)
	xorl	%eax, %eax
	testq	%rdi, %rdi
	cmovgq	%rdi, %rax
	movq	%rax, -32(%rsp)
	jle	.LBB0_17
	movabsq	$9223372036854775792, %r8
	movq	%rdi, %rsi
	andq	%r8, %rsi
	leaq	1(%rsi), %r10
	orq	$12, %r8
	andq	%rdi, %r8
	leaq	1(%r8), %rdx
	movq	-24(%rsp), %rax
	addq	$96, %rax
	movq	%rax, -16(%rsp)
	movq	-32(%rsp), %rax
	leaq	(,%rax,8), %r14
	leaq	96(%rcx), %r15
	movl	$1, %r12d
	jmp	.LBB0_2
	.p2align	4
.LBB0_16:
	addq	%r14, %r15
	addq	%r14, %rcx
	cmpq	%rdi, %r12
	leaq	1(%r12), %r12
	je	.LBB0_17
.LBB0_2:
	leaq	-1(%r12), %rax
	imulq	-32(%rsp), %rax
	movq	-8(%rsp), %r9
	leaq	(%r9,%rax,8), %r13
	movq	-24(%rsp), %rbp
	movq	-16(%rsp), %rbx
	movl	$1, %eax
	jmp	.LBB0_3
	.p2align	4
.LBB0_15:
	addq	%r14, %rbx
	addq	%r14, %rbp
	cmpq	%rdi, %rax
	leaq	1(%rax), %rax
	je	.LBB0_16
.LBB0_3:
	vmovsd	-8(%r13,%rax,8), %xmm0
	movl	$1, %r11d
	cmpq	$4, %rdi
	jb	.LBB0_13
	cmpq	$16, %rdi
	jae	.LBB0_6
	xorl	%r9d, %r9d
	jmp	.LBB0_10
	.p2align	4
.LBB0_6:
	vbroadcastsd	%xmm0, %ymm1
	xorl	%r11d, %r11d
	.p2align	4
.LBB0_7:
	vmovupd	-96(%rbx,%r11,8), %ymm2
	vmovupd	-64(%rbx,%r11,8), %ymm3
	vmovupd	-32(%rbx,%r11,8), %ymm4
	vmovupd	(%rbx,%r11,8), %ymm5
	vfmadd213pd	-96(%r15,%r11,8), %ymm1, %ymm2
	vfmadd213pd	-64(%r15,%r11,8), %ymm1, %ymm3
	vfmadd213pd	-32(%r15,%r11,8), %ymm1, %ymm4
	vfmadd213pd	(%r15,%r11,8), %ymm1, %ymm5
	vmovupd	%ymm2, -96(%r15,%r11,8)
	vmovupd	%ymm3, -64(%r15,%r11,8)
	vmovupd	%ymm4, -32(%r15,%r11,8)
	vmovupd	%ymm5, (%r15,%r11,8)
	addq	$16, %r11
	cmpq	%r11, %rsi
	jne	.LBB0_7
	cmpq	%rsi, %rdi
	je	.LBB0_15
	movq	%rsi, %r9
	movq	%r10, %r11
	testb	$12, %dil
	je	.LBB0_13
.LBB0_10:
	vbroadcastsd	%xmm0, %ymm1
	.p2align	4
.LBB0_11:
	vmovupd	(%rbp,%r9,8), %ymm2
	vfmadd213pd	(%rcx,%r9,8), %ymm1, %ymm2
	vmovupd	%ymm2, (%rcx,%r9,8)
	addq	$4, %r9
	cmpq	%r9, %r8
	jne	.LBB0_11
	movq	%rdx, %r11
	cmpq	%r8, %rdi
	je	.LBB0_15
.LBB0_13:
	decq	%r11
	.p2align	4
.LBB0_14:
	vmovsd	(%rbp,%r11,8), %xmm1
	vfmadd213sd	(%rcx,%r11,8), %xmm0, %xmm1
	vmovsd	%xmm1, (%rcx,%r11,8)
	incq	%r11
	cmpq	%r11, %rdi
	jne	.LBB0_14
	jmp	.LBB0_15
.LBB0_17:
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%r15
	popq	%rbp
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_dgemm, .Lfunc_end0-k_dgemm
	.section	".note.GNU-stack","",@progbits
