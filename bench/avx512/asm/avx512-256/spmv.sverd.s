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
	leaq	12(%rax), %r14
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
	leaq	48(%rdx), %rax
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
	vmovupd	-48(%r10,%rax,4), %xmm4
	vmovupd	-32(%r10,%rax,4), %xmm5
	kxnorw	%k0, %k0, %k1
	vxorpd	%xmm6, %xmm6, %xmm6
	vgatherdpd	(%r8,%xmm4,8), %ymm6 {%k1}
	kxnorw	%k0, %k0, %k1
	vxorpd	%xmm4, %xmm4, %xmm4
	vgatherdpd	(%r8,%xmm5,8), %ymm4 {%k1}
	vmovupd	-16(%r10,%rax,4), %xmm5
	vmovupd	(%r10,%rax,4), %xmm7
	kxnorw	%k0, %k0, %k1
	vxorpd	%xmm8, %xmm8, %xmm8
	vgatherdpd	(%r8,%xmm5,8), %ymm8 {%k1}
	kxnorw	%k0, %k0, %k1
	vxorpd	%xmm5, %xmm5, %xmm5
	vgatherdpd	(%r8,%xmm7,8), %ymm5 {%k1}
	vfmadd231pd	-96(%r11,%rax,8), %ymm6, %ymm0
	vfmadd231pd	-64(%r11,%rax,8), %ymm4, %ymm1
	vfmadd231pd	-32(%r11,%rax,8), %ymm8, %ymm2
	vfmadd231pd	(%r11,%rax,8), %ymm5, %ymm3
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
	andq	%r14, %r13
	vmovq	%xmm0, %xmm0
	leaq	(%rdx,%r12,4), %r10
	leaq	(%rcx,%r12,8), %r11
	.p2align	4
.LBB0_13:
	vmovupd	(%r10,%rax,4), %xmm1
	kxnorw	%k0, %k0, %k1
	vxorpd	%xmm2, %xmm2, %xmm2
	vgatherdpd	(%r8,%xmm1,8), %ymm2 {%k1}
	vfmadd231pd	(%r11,%rax,8), %ymm2, %ymm0
	addq	$4, %rax
	cmpq	%rax, %r13
	jne	.LBB0_13
	vextractf128	$1, %ymm0, %xmm1
	vaddpd	%xmm1, %xmm0, %xmm0
	vshufpd	$1, %xmm0, %xmm0, %xmm1
	vaddsd	%xmm1, %xmm0, %xmm0
	cmpq	%r13, %rbp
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
