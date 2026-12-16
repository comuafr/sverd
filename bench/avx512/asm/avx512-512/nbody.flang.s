	.att_syntax
	.file	"FIRModule"
	.section	.rodata.cst8,"aM",@progbits,8
	.p2align	3, 0x0
.LCPI0_0:
	.quad	0x3eb0c6f7a0b5ed8d
	.text
	.globl	k_nbody
	.p2align	4
	.type	k_nbody,@function
k_nbody:
	testq	%rdi, %rdi
	jle	.LBB0_9
	pushq	%rbp
	pushq	%r15
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%rbx
	vmovsd	.LCPI0_0(%rip), %xmm0
	movq	56(%rsp), %r10
	movabsq	$9223372036854775804, %rbx
	movl	%edi, %r11d
	andl	$3, %r11d
	movl	$1, %ebp
	andq	%rdi, %rbx
	negq	%rbx
	jmp	.LBB0_2
	.p2align	4
.LBB0_7:
	movq	64(%rsp), %rax
	vmovsd	%xmm6, -8(%r9,%rbp,8)
	vmovsd	%xmm5, -8(%r10,%rbp,8)
	cmpq	%rdi, %rbp
	vmovsd	%xmm1, -8(%rax,%rbp,8)
	leaq	1(%rbp), %rbp
	je	.LBB0_8
.LBB0_2:
	vmovsd	-8(%rsi,%rbp,8), %xmm2
	vmovsd	-8(%rdx,%rbp,8), %xmm3
	vmovsd	-8(%rcx,%rbp,8), %xmm4
	movl	$1, %r14d
	vxorpd	%xmm1, %xmm1, %xmm1
	vxorpd	%xmm5, %xmm5, %xmm5
	vxorpd	%xmm6, %xmm6, %xmm6
	cmpq	$4, %rdi
	jb	.LBB0_5
	.p2align	4
.LBB0_3:
	vmovsd	-8(%rdx,%r14,8), %xmm9
	vmovsd	-8(%rsi,%r14,8), %xmm7
	vmovsd	-8(%rcx,%r14,8), %xmm11
	vmovsd	(%rsi,%r14,8), %xmm8
	vmovsd	(%rdx,%r14,8), %xmm10
	vmovsd	(%rcx,%r14,8), %xmm12
	vmovsd	(%r8,%r14,8), %xmm15
	leaq	4(%rbx,%r14), %rax
	vsubsd	%xmm3, %xmm9, %xmm9
	vsubsd	%xmm2, %xmm7, %xmm7
	vsubsd	%xmm4, %xmm11, %xmm11
	vmulsd	%xmm9, %xmm9, %xmm13
	vfmadd231sd	%xmm7, %xmm7, %xmm13
	vfmadd231sd	%xmm11, %xmm11, %xmm13
	vaddsd	%xmm0, %xmm13, %xmm13
	vsqrtsd	%xmm13, %xmm13, %xmm14
	vmulsd	%xmm14, %xmm13, %xmm13
	vmovsd	-8(%r8,%r14,8), %xmm14
	vdivsd	%xmm13, %xmm14, %xmm13
	vfmadd231sd	%xmm7, %xmm13, %xmm6
	vsubsd	%xmm2, %xmm8, %xmm7
	vsubsd	%xmm3, %xmm10, %xmm8
	vsubsd	%xmm4, %xmm12, %xmm10
	vfmadd231sd	%xmm9, %xmm13, %xmm5
	vfmadd231sd	%xmm13, %xmm11, %xmm1
	vmovsd	8(%rsi,%r14,8), %xmm11
	vmulsd	%xmm8, %xmm8, %xmm12
	vfmadd231sd	%xmm7, %xmm7, %xmm12
	vsubsd	%xmm2, %xmm11, %xmm11
	vfmadd231sd	%xmm10, %xmm10, %xmm12
	vaddsd	%xmm0, %xmm12, %xmm9
	vsqrtsd	%xmm9, %xmm9, %xmm12
	vmulsd	%xmm12, %xmm9, %xmm9
	vmovsd	8(%rdx,%r14,8), %xmm12
	vdivsd	%xmm9, %xmm15, %xmm9
	vsubsd	%xmm3, %xmm12, %xmm12
	vmulsd	%xmm12, %xmm12, %xmm13
	vfmadd231sd	%xmm11, %xmm11, %xmm13
	vfmadd231sd	%xmm7, %xmm9, %xmm6
	vmovsd	8(%rcx,%r14,8), %xmm7
	vfmadd231sd	%xmm8, %xmm9, %xmm5
	vfmadd231sd	%xmm9, %xmm10, %xmm1
	vmovsd	16(%rdx,%r14,8), %xmm10
	vmovsd	16(%rsi,%r14,8), %xmm9
	vsubsd	%xmm4, %xmm7, %xmm7
	vsubsd	%xmm3, %xmm10, %xmm10
	vsubsd	%xmm2, %xmm9, %xmm9
	vfmadd231sd	%xmm7, %xmm7, %xmm13
	vaddsd	%xmm0, %xmm13, %xmm8
	vmovsd	8(%r8,%r14,8), %xmm13
	vsqrtsd	%xmm8, %xmm8, %xmm14
	vmulsd	%xmm14, %xmm8, %xmm8
	vdivsd	%xmm8, %xmm13, %xmm8
	vfmadd231sd	%xmm11, %xmm8, %xmm6
	vmovsd	16(%rcx,%r14,8), %xmm11
	vfmadd231sd	%xmm12, %xmm8, %xmm5
	vmulsd	%xmm10, %xmm10, %xmm12
	vfmadd231sd	%xmm8, %xmm7, %xmm1
	vmovsd	16(%r8,%r14,8), %xmm8
	addq	$4, %r14
	vfmadd231sd	%xmm9, %xmm9, %xmm12
	vsubsd	%xmm4, %xmm11, %xmm11
	vfmadd231sd	%xmm11, %xmm11, %xmm12
	vaddsd	%xmm0, %xmm12, %xmm7
	vsqrtsd	%xmm7, %xmm7, %xmm12
	vmulsd	%xmm7, %xmm12, %xmm7
	vdivsd	%xmm7, %xmm8, %xmm7
	vfmadd231sd	%xmm9, %xmm7, %xmm6
	vfmadd231sd	%xmm10, %xmm7, %xmm5
	vfmadd231sd	%xmm7, %xmm11, %xmm1
	cmpq	$1, %rax
	jne	.LBB0_3
	testq	%r11, %r11
	je	.LBB0_7
.LBB0_5:
	leaq	-8(%r8), %rax
	leaq	(%rax,%r14,8), %r15
	leaq	-8(%rcx), %rax
	leaq	(%rax,%r14,8), %r12
	leaq	-8(%rdx), %rax
	leaq	(%rax,%r14,8), %r13
	leaq	-8(%rsi), %rax
	leaq	(%rax,%r14,8), %r14
	xorl	%eax, %eax
	.p2align	4
.LBB0_6:
	vmovsd	(%r13,%rax,8), %xmm8
	vmovsd	(%r14,%rax,8), %xmm7
	vmovsd	(%r12,%rax,8), %xmm9
	vmovsd	(%r15,%rax,8), %xmm11
	incq	%rax
	vsubsd	%xmm3, %xmm8, %xmm8
	vsubsd	%xmm2, %xmm7, %xmm7
	vsubsd	%xmm4, %xmm9, %xmm9
	vmulsd	%xmm8, %xmm8, %xmm10
	vfmadd231sd	%xmm7, %xmm7, %xmm10
	vfmadd231sd	%xmm9, %xmm9, %xmm10
	vaddsd	%xmm0, %xmm10, %xmm10
	vsqrtsd	%xmm10, %xmm10, %xmm12
	vmulsd	%xmm12, %xmm10, %xmm10
	vdivsd	%xmm10, %xmm11, %xmm10
	vfmadd231sd	%xmm7, %xmm10, %xmm6
	vfmadd231sd	%xmm8, %xmm10, %xmm5
	vfmadd231sd	%xmm10, %xmm9, %xmm1
	cmpq	%rax, %r11
	jne	.LBB0_6
	jmp	.LBB0_7
.LBB0_8:
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%r15
	popq	%rbp
.LBB0_9:
	retq
.Lfunc_end0:
	.size	k_nbody, .Lfunc_end0-k_nbody
	.section	".note.GNU-stack","",@progbits
