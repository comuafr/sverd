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
	movq	-24(%rsp), %rax
	movabsq	$9223372036854775776, %r8
	movq	%rdi, %rsi
	leaq	192(%rcx), %r15
	movl	$1, %r12d
	andq	%r8, %rsi
	orq	$24, %r8
	andq	%rdi, %r8
	leaq	1(%rsi), %r10
	leaq	1(%r8), %rdx
	addq	$192, %rax
	movq	%rax, -16(%rsp)
	movq	-32(%rsp), %rax
	leaq	(,%rax,8), %r14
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
	movq	-24(%rsp), %rbp
	movq	-16(%rsp), %rbx
	leaq	(%r9,%rax,8), %r13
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
	cmpq	$8, %rdi
	jb	.LBB0_13
	cmpq	$32, %rdi
	jae	.LBB0_6
	xorl	%r9d, %r9d
	jmp	.LBB0_10
	.p2align	4
.LBB0_6:
	vbroadcastsd	%xmm0, %zmm1
	xorl	%r11d, %r11d
	.p2align	4
.LBB0_7:
	vmovupd	-192(%rbx,%r11,8), %zmm2
	vmovupd	-128(%rbx,%r11,8), %zmm3
	vmovupd	-64(%rbx,%r11,8), %zmm4
	vmovupd	(%rbx,%r11,8), %zmm5
	vfmadd213pd	-192(%r15,%r11,8), %zmm1, %zmm2
	vfmadd213pd	-128(%r15,%r11,8), %zmm1, %zmm3
	vfmadd213pd	-64(%r15,%r11,8), %zmm1, %zmm4
	vfmadd213pd	(%r15,%r11,8), %zmm1, %zmm5
	vmovupd	%zmm2, -192(%r15,%r11,8)
	vmovupd	%zmm3, -128(%r15,%r11,8)
	vmovupd	%zmm4, -64(%r15,%r11,8)
	vmovupd	%zmm5, (%r15,%r11,8)
	addq	$32, %r11
	cmpq	%r11, %rsi
	jne	.LBB0_7
	cmpq	%rsi, %rdi
	je	.LBB0_15
	movq	%rsi, %r9
	movq	%r10, %r11
	testb	$24, %dil
	je	.LBB0_13
.LBB0_10:
	vbroadcastsd	%xmm0, %zmm1
	.p2align	4
.LBB0_11:
	vmovupd	(%rbp,%r9,8), %zmm2
	vfmadd213pd	(%rcx,%r9,8), %zmm1, %zmm2
	vmovupd	%zmm2, (%rcx,%r9,8)
	addq	$8, %r9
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
