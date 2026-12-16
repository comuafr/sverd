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
	movabsq	$9223372036854775776, %rax
	xorl	%ebx, %ebx
	leaq	24(%rax), %r14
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
	movslq	4(%rsi,%rbx,4), %r15
	movslq	(%rsi,%rbx,4), %r12
	movq	%r15, %rbp
	subq	%r12, %rbp
	jle	.LBB0_3
	cmpq	$8, %rbp
	jae	.LBB0_6
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%r13d, %r13d
	jmp	.LBB0_15
	.p2align	4
.LBB0_6:
	cmpq	$32, %rbp
	jae	.LBB0_8
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%r13d, %r13d
	jmp	.LBB0_12
.LBB0_8:
	leaq	96(%rdx), %rax
	movq	%rbp, %r13
	vxorpd	%xmm0, %xmm0, %xmm0
	vxorpd	%xmm1, %xmm1, %xmm1
	vxorpd	%xmm2, %xmm2, %xmm2
	vxorpd	%xmm3, %xmm3, %xmm3
	leaq	(%rax,%r12,4), %r10
	leaq	192(%rcx), %rax
	leaq	(%rax,%r12,8), %r11
	movabsq	$9223372036854775776, %rax
	andq	%rax, %r13
	xorl	%eax, %eax
	.p2align	4
.LBB0_9:
	vmovupd	-96(%r10,%rax,4), %ymm4
	vmovupd	-64(%r10,%rax,4), %ymm5
	vmovupd	-32(%r10,%rax,4), %ymm6
	vmovupd	(%r10,%rax,4), %ymm7
	kxnorb	%k0, %k0, %k1
	vxorpd	%xmm8, %xmm8, %xmm8
	vgatherdpd	(%r8,%ymm4,8), %zmm8 {%k1}
	kxnorb	%k0, %k0, %k1
	vxorpd	%xmm4, %xmm4, %xmm4
	vfmadd231pd	-192(%r11,%rax,8), %zmm8, %zmm0
	vgatherdpd	(%r8,%ymm5,8), %zmm4 {%k1}
	kxnorb	%k0, %k0, %k1
	vxorpd	%xmm5, %xmm5, %xmm5
	vfmadd231pd	-128(%r11,%rax,8), %zmm4, %zmm1
	vgatherdpd	(%r8,%ymm6,8), %zmm5 {%k1}
	kxnorb	%k0, %k0, %k1
	vxorpd	%xmm6, %xmm6, %xmm6
	vfmadd231pd	-64(%r11,%rax,8), %zmm5, %zmm2
	vgatherdpd	(%r8,%ymm7,8), %zmm6 {%k1}
	vfmadd231pd	(%r11,%rax,8), %zmm6, %zmm3
	addq	$32, %rax
	cmpq	%rax, %r13
	jne	.LBB0_9
	vaddpd	%zmm0, %zmm1, %zmm0
	vaddpd	%zmm2, %zmm3, %zmm2
	vaddpd	%zmm0, %zmm2, %zmm0
	vextractf64x4	$1, %zmm0, %ymm1
	vaddpd	%zmm1, %zmm0, %zmm0
	vextractf128	$1, %ymm0, %xmm1
	vaddpd	%xmm1, %xmm0, %xmm0
	vshufpd	$1, %xmm0, %xmm0, %xmm1
	vaddsd	%xmm1, %xmm0, %xmm0
	cmpq	%r13, %rbp
	je	.LBB0_17
	testb	$24, %bpl
	je	.LBB0_15
.LBB0_12:
	leaq	(%rdx,%r12,4), %r10
	leaq	(%rcx,%r12,8), %r11
	movq	%r13, %rax
	movq	%rbp, %r13
	andq	%r14, %r13
	vmovq	%xmm0, %xmm0
	.p2align	4
.LBB0_13:
	vmovupd	(%r10,%rax,4), %ymm1
	kxnorb	%k0, %k0, %k1
	vxorpd	%xmm2, %xmm2, %xmm2
	vgatherdpd	(%r8,%ymm1,8), %zmm2 {%k1}
	vfmadd231pd	(%r11,%rax,8), %zmm2, %zmm0
	addq	$8, %rax
	cmpq	%rax, %r13
	jne	.LBB0_13
	vextractf64x4	$1, %zmm0, %ymm1
	vaddpd	%zmm1, %zmm0, %zmm0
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
	movslq	(%rdx,%r13,4), %rax
	vmovsd	(%rcx,%r13,8), %xmm1
	incq	%r13
	vfmadd231sd	(%r8,%rax,8), %xmm1, %xmm0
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
