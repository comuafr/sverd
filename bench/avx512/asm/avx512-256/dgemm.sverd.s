	.att_syntax
	.file	"dgemm.sverd"
	.text
	.globl	k_dgemm
	.p2align	4
	.type	k_dgemm,@function
k_dgemm:
	testq	%rdi, %rdi
	jle	.LBB0_32
	pushq	%rbp
	pushq	%r15
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%rbx
	movabsq	$9223372036854775792, %r13
	leaq	14(%r13), %r8
	andq	%rdi, %r8
	movq	%rdi, %r9
	andq	%r13, %r9
	orq	$12, %r13
	andq	%rdi, %r13
	leaq	(,%rdi,8), %r15
	leaq	(%rsi,%rdi,8), %rax
	addq	$96, %rax
	movq	%rax, -32(%rsp)
	movq	%rdi, %rbx
	shlq	$4, %rbx
	leaq	96(%rcx), %r14
	leaq	96(%rsi), %rax
	movq	%rax, -48(%rsp)
	leaq	(%rsi,%rdi,8), %rax
	movq	%rax, -40(%rsp)
	xorl	%eax, %eax
	movq	%rdx, -16(%rsp)
	movq	%rsi, -24(%rsp)
	jmp	.LBB0_2
	.p2align	4
.LBB0_30:
	movq	-8(%rsp), %rax
	incq	%rax
	addq	%r15, %r14
	addq	%r15, %rcx
	cmpq	%rdi, %rax
	je	.LBB0_31
.LBB0_2:
	movq	%rax, -8(%rsp)
	imulq	%rdi, %rax
	leaq	(%rdx,%rax,8), %r11
	cmpq	$1, %rdi
	jne	.LBB0_4
	xorl	%ebp, %ebp
	jmp	.LBB0_19
	.p2align	4
.LBB0_4:
	movq	-40(%rsp), %r15
	movq	-48(%rsp), %r10
	movq	-32(%rsp), %rdx
	xorl	%ebp, %ebp
	jmp	.LBB0_5
	.p2align	4
.LBB0_17:
	addq	$2, %rbp
	addq	%rbx, %rdx
	addq	%rbx, %r10
	addq	%rbx, %r15
	addq	%rbx, %rsi
	cmpq	%r8, %rbp
	je	.LBB0_18
.LBB0_5:
	vmovsd	(%r11,%rbp,8), %xmm0
	vmovsd	8(%r11,%rbp,8), %xmm1
	cmpq	$4, %rdi
	jae	.LBB0_7
	xorl	%eax, %eax
	jmp	.LBB0_16
	.p2align	4
.LBB0_7:
	cmpq	$16, %rdi
	jae	.LBB0_9
	xorl	%r12d, %r12d
	jmp	.LBB0_13
	.p2align	4
.LBB0_9:
	vbroadcastsd	%xmm0, %ymm2
	vbroadcastsd	%xmm1, %ymm3
	xorl	%r12d, %r12d
	.p2align	4
.LBB0_10:
	vmovupd	-96(%r10,%r12,8), %ymm4
	vmovupd	-64(%r10,%r12,8), %ymm5
	vmovupd	-32(%r10,%r12,8), %ymm6
	vmovupd	(%r10,%r12,8), %ymm7
	vfmadd213pd	-96(%r14,%r12,8), %ymm2, %ymm4
	vfmadd213pd	-64(%r14,%r12,8), %ymm2, %ymm5
	vfmadd213pd	-32(%r14,%r12,8), %ymm2, %ymm6
	vfmadd213pd	(%r14,%r12,8), %ymm2, %ymm7
	vfmadd231pd	-96(%rdx,%r12,8), %ymm3, %ymm4
	vfmadd231pd	-64(%rdx,%r12,8), %ymm3, %ymm5
	vfmadd231pd	-32(%rdx,%r12,8), %ymm3, %ymm6
	vfmadd231pd	(%rdx,%r12,8), %ymm3, %ymm7
	vmovupd	%ymm4, -96(%r14,%r12,8)
	vmovupd	%ymm5, -64(%r14,%r12,8)
	vmovupd	%ymm6, -32(%r14,%r12,8)
	vmovupd	%ymm7, (%r14,%r12,8)
	addq	$16, %r12
	cmpq	%r12, %r9
	jne	.LBB0_10
	cmpq	%r9, %rdi
	je	.LBB0_17
	movq	%r9, %r12
	movq	%r9, %rax
	testb	$12, %dil
	je	.LBB0_16
.LBB0_13:
	vbroadcastsd	%xmm0, %ymm2
	vbroadcastsd	%xmm1, %ymm3
	.p2align	4
.LBB0_14:
	vmovupd	(%rsi,%r12,8), %ymm4
	vfmadd213pd	(%rcx,%r12,8), %ymm2, %ymm4
	vfmadd231pd	(%r15,%r12,8), %ymm3, %ymm4
	vmovupd	%ymm4, (%rcx,%r12,8)
	addq	$4, %r12
	cmpq	%r12, %r13
	jne	.LBB0_14
	movq	%r13, %rax
	cmpq	%r13, %rdi
	je	.LBB0_17
	.p2align	4
.LBB0_16:
	vmovsd	(%rsi,%rax,8), %xmm2
	vfmadd213sd	(%rcx,%rax,8), %xmm0, %xmm2
	vfmadd231sd	(%r15,%rax,8), %xmm1, %xmm2
	vmovsd	%xmm2, (%rcx,%rax,8)
	incq	%rax
	cmpq	%rax, %rdi
	jne	.LBB0_16
	jmp	.LBB0_17
	.p2align	4
.LBB0_18:
	testb	$1, %dil
	movq	-16(%rsp), %rdx
	movq	-24(%rsp), %rsi
	leaq	(,%rdi,8), %r15
	je	.LBB0_30
.LBB0_19:
	movq	%rbp, %rax
	imulq	%rdi, %rax
	leaq	(%rsi,%rax,8), %r10
	vmovsd	(%r11,%rbp,8), %xmm0
	cmpq	$4, %rdi
	jae	.LBB0_21
	xorl	%r11d, %r11d
	jmp	.LBB0_29
	.p2align	4
.LBB0_21:
	cmpq	$16, %rdi
	jae	.LBB0_23
	xorl	%eax, %eax
	jmp	.LBB0_26
.LBB0_23:
	vbroadcastsd	%xmm0, %ymm1
	imulq	%r15, %rbp
	addq	-48(%rsp), %rbp
	xorl	%eax, %eax
	.p2align	4
.LBB0_24:
	vmovupd	-96(%rbp,%rax,8), %ymm2
	vmovupd	-64(%rbp,%rax,8), %ymm3
	vmovupd	-32(%rbp,%rax,8), %ymm4
	vmovupd	(%rbp,%rax,8), %ymm5
	vfmadd213pd	-96(%r14,%rax,8), %ymm1, %ymm2
	vfmadd213pd	-64(%r14,%rax,8), %ymm1, %ymm3
	vfmadd213pd	-32(%r14,%rax,8), %ymm1, %ymm4
	vfmadd213pd	(%r14,%rax,8), %ymm1, %ymm5
	vmovupd	%ymm2, -96(%r14,%rax,8)
	vmovupd	%ymm3, -64(%r14,%rax,8)
	vmovupd	%ymm4, -32(%r14,%rax,8)
	vmovupd	%ymm5, (%r14,%rax,8)
	addq	$16, %rax
	cmpq	%rax, %r9
	jne	.LBB0_24
	movq	%r9, %rax
	movq	%r9, %r11
	testb	$12, %dil
	je	.LBB0_29
.LBB0_26:
	vbroadcastsd	%xmm0, %ymm1
	.p2align	4
.LBB0_27:
	vmovupd	(%r10,%rax,8), %ymm2
	vfmadd213pd	(%rcx,%rax,8), %ymm1, %ymm2
	vmovupd	%ymm2, (%rcx,%rax,8)
	addq	$4, %rax
	cmpq	%rax, %r13
	jne	.LBB0_27
	movq	%r13, %r11
	.p2align	4
.LBB0_29:
	vmovsd	(%r10,%r11,8), %xmm1
	vfmadd213sd	(%rcx,%r11,8), %xmm0, %xmm1
	vmovsd	%xmm1, (%rcx,%r11,8)
	incq	%r11
	cmpq	%r11, %rdi
	jne	.LBB0_29
	jmp	.LBB0_30
.LBB0_31:
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%r15
	popq	%rbp
.LBB0_32:
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_dgemm, .Lfunc_end0-k_dgemm

	.section	".note.GNU-stack","",@progbits
