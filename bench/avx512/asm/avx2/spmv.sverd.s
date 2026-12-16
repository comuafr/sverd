	.att_syntax
	.file	"spmv.sverd"
	.text
	.globl	k_spmv
	.p2align	4
	.type	k_spmv,@function
k_spmv:
	testq	%rdi, %rdi
	jle	.LBB0_19
	pushq	%rbp
	pushq	%r15
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%rbx
	movabsq	$9223372036854775792, %rax
	xorl	%ebx, %ebx
	addq	$12, %rax
	movq	%rax, -32(%rsp)
	movq	%r9, -16(%rsp)
	movq	%rdi, -24(%rsp)
	jmp	.LBB0_2
	.p2align	4
.LBB0_3:
	vxorpd	%xmm0, %xmm0, %xmm0
.LBB0_17:
	vmovsd	%xmm0, (%r9,%rbx,8)
	incq	%rbx
	cmpq	%rdi, %rbx
	je	.LBB0_18
.LBB0_2:
	movslq	(%rsi,%rbx,4), %r12
	movslq	4(%rsi,%rbx,4), %r15
	movq	%r15, %rbp
	subq	%r12, %rbp
	jle	.LBB0_3
	cmpq	$4, %rbp
	jae	.LBB0_6
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%r13d, %r13d
	jmp	.LBB0_15
	.p2align	4
.LBB0_6:
	cmpq	$16, %rbp
	jae	.LBB0_8
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%r13d, %r13d
	jmp	.LBB0_12
.LBB0_8:
	movq	%rbp, %r13
	movabsq	$9223372036854775792, %rax
	andq	%rax, %r13
	leaq	60(%rdx), %rax
	leaq	(%rax,%r12,4), %r10
	leaq	96(%rcx), %rax
	leaq	(%rax,%r12,8), %r11
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%eax, %eax
	vxorpd	%xmm1, %xmm1, %xmm1
	vxorpd	%xmm2, %xmm2, %xmm2
	vxorpd	%xmm3, %xmm3, %xmm3
	.p2align	4
.LBB0_9:
	movslq	-52(%r10,%rax,4), %r14
	vmovsd	(%r8,%r14,8), %xmm4
	movslq	-48(%r10,%rax,4), %r14
	vmovhpd	(%r8,%r14,8), %xmm4, %xmm4
	movslq	-60(%r10,%rax,4), %r14
	vmovsd	(%r8,%r14,8), %xmm5
	movslq	-56(%r10,%rax,4), %r14
	vmovhpd	(%r8,%r14,8), %xmm5, %xmm5
	movslq	-36(%r10,%rax,4), %r14
	vmovsd	(%r8,%r14,8), %xmm6
	movslq	-32(%r10,%rax,4), %r14
	vmovhpd	(%r8,%r14,8), %xmm6, %xmm6
	movslq	-44(%r10,%rax,4), %r14
	vmovsd	(%r8,%r14,8), %xmm7
	movslq	-40(%r10,%rax,4), %r14
	vmovhpd	(%r8,%r14,8), %xmm7, %xmm7
	movslq	-20(%r10,%rax,4), %r14
	vmovsd	(%r8,%r14,8), %xmm8
	movslq	-16(%r10,%rax,4), %r14
	vmovhpd	(%r8,%r14,8), %xmm8, %xmm8
	movslq	-28(%r10,%rax,4), %r14
	vmovsd	(%r8,%r14,8), %xmm9
	movslq	-24(%r10,%rax,4), %r14
	vmovhpd	(%r8,%r14,8), %xmm9, %xmm9
	movslq	-4(%r10,%rax,4), %r14
	vmovsd	(%r8,%r14,8), %xmm10
	movslq	(%r10,%rax,4), %r14
	vmovhpd	(%r8,%r14,8), %xmm10, %xmm10
	movslq	-12(%r10,%rax,4), %r14
	vmovsd	(%r8,%r14,8), %xmm11
	movslq	-8(%r10,%rax,4), %r14
	vmovhpd	(%r8,%r14,8), %xmm11, %xmm11
	vinsertf128	$1, %xmm4, %ymm5, %ymm4
	vinsertf128	$1, %xmm6, %ymm7, %ymm5
	vinsertf128	$1, %xmm8, %ymm9, %ymm6
	vinsertf128	$1, %xmm10, %ymm11, %ymm7
	vfmadd231pd	-96(%r11,%rax,8), %ymm4, %ymm0
	vfmadd231pd	-64(%r11,%rax,8), %ymm5, %ymm1
	vfmadd231pd	-32(%r11,%rax,8), %ymm6, %ymm2
	vfmadd231pd	(%r11,%rax,8), %ymm7, %ymm3
	addq	$16, %rax
	cmpq	%rax, %r13
	jne	.LBB0_9
	vaddpd	%ymm0, %ymm1, %ymm0
	vaddpd	%ymm2, %ymm3, %ymm1
	vaddpd	%ymm0, %ymm1, %ymm0
	vextractf128	$1, %ymm0, %xmm1
	vaddpd	%xmm1, %xmm0, %xmm0
	vshufpd	$1, %xmm0, %xmm0, %xmm1
	vaddsd	%xmm1, %xmm0, %xmm0
	cmpq	%r13, %rbp
	je	.LBB0_17
	testb	$12, %bpl
	je	.LBB0_15
.LBB0_12:
	movq	%r13, %rax
	movq	%rbp, %r13
	andq	-32(%rsp), %r13
	vmovq	%xmm0, %xmm0
	leaq	(%rdx,%r12,4), %r10
	movq	%r12, -8(%rsp)
	leaq	(%rcx,%r12,8), %r11
	.p2align	4
.LBB0_13:
	movslq	(%r10,%rax,4), %r14
	movslq	4(%r10,%rax,4), %r12
	movslq	8(%r10,%rax,4), %r9
	movslq	12(%r10,%rax,4), %rdi
	vmovsd	(%r8,%r9,8), %xmm1
	vmovhpd	(%r8,%rdi,8), %xmm1, %xmm1
	vmovsd	(%r8,%r14,8), %xmm2
	vmovhpd	(%r8,%r12,8), %xmm2, %xmm2
	vinsertf128	$1, %xmm1, %ymm2, %ymm1
	vfmadd231pd	(%r11,%rax,8), %ymm1, %ymm0
	addq	$4, %rax
	cmpq	%rax, %r13
	jne	.LBB0_13
	vextractf128	$1, %ymm0, %xmm1
	vaddpd	%xmm1, %xmm0, %xmm0
	vshufpd	$1, %xmm0, %xmm0, %xmm1
	vaddsd	%xmm1, %xmm0, %xmm0
	cmpq	%r13, %rbp
	movq	-16(%rsp), %r9
	movq	-24(%rsp), %rdi
	movq	-8(%rsp), %r12
	je	.LBB0_17
.LBB0_15:
	addq	%r12, %r13
	.p2align	4
.LBB0_16:
	vmovsd	(%rcx,%r13,8), %xmm1
	movslq	(%rdx,%r13,4), %rax
	vfmadd231sd	(%r8,%rax,8), %xmm1, %xmm0
	incq	%r13
	cmpq	%r13, %r15
	jne	.LBB0_16
	jmp	.LBB0_17
.LBB0_18:
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%r15
	popq	%rbp
.LBB0_19:
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_spmv, .Lfunc_end0-k_spmv

	.section	".note.GNU-stack","",@progbits
