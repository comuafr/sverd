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
	jle	.LBB0_8
	pushq	%r15
	pushq	%r14
	pushq	%rbx
	movq	40(%rsp), %rax
	movq	32(%rsp), %r10
	movabsq	$9223372036854775806, %r11
	andq	%rdi, %r11
	negq	%r11
	movl	$1, %ebx
	vmovsd	.LCPI0_0(%rip), %xmm0
	jmp	.LBB0_2
	.p2align	4
.LBB0_5:
	vmovsd	-8(%rsi,%r14,8), %xmm7
	vsubsd	%xmm6, %xmm7, %xmm6
	vmovsd	-8(%rdx,%r14,8), %xmm7
	vsubsd	%xmm5, %xmm7, %xmm5
	vmovsd	-8(%rcx,%r14,8), %xmm7
	vsubsd	%xmm4, %xmm7, %xmm4
	vmulsd	%xmm5, %xmm5, %xmm7
	vfmadd231sd	%xmm6, %xmm6, %xmm7
	vfmadd231sd	%xmm4, %xmm4, %xmm7
	vaddsd	%xmm0, %xmm7, %xmm7
	vmovsd	-8(%r8,%r14,8), %xmm8
	vsqrtsd	%xmm7, %xmm7, %xmm9
	vmulsd	%xmm7, %xmm9, %xmm7
	vdivsd	%xmm7, %xmm8, %xmm7
	vfmadd231sd	%xmm6, %xmm7, %xmm3
	vfmadd231sd	%xmm5, %xmm7, %xmm2
	vfmadd231sd	%xmm7, %xmm4, %xmm1
.LBB0_6:
	vmovsd	%xmm3, -8(%r9,%rbx,8)
	vmovsd	%xmm2, -8(%r10,%rbx,8)
	vmovsd	%xmm1, -8(%rax,%rbx,8)
	cmpq	%rdi, %rbx
	leaq	1(%rbx), %rbx
	je	.LBB0_7
.LBB0_2:
	vmovsd	-8(%rsi,%rbx,8), %xmm6
	vmovsd	-8(%rdx,%rbx,8), %xmm5
	vmovsd	-8(%rcx,%rbx,8), %xmm4
	vxorpd	%xmm1, %xmm1, %xmm1
	movl	$1, %r14d
	vxorpd	%xmm2, %xmm2, %xmm2
	vxorpd	%xmm3, %xmm3, %xmm3
	cmpq	$1, %rdi
	je	.LBB0_5
	.p2align	4
.LBB0_3:
	vmovsd	-8(%rsi,%r14,8), %xmm7
	vmovsd	(%rsi,%r14,8), %xmm8
	vmovsd	-8(%rdx,%r14,8), %xmm9
	vmovsd	(%rdx,%r14,8), %xmm10
	vsubsd	%xmm6, %xmm7, %xmm7
	vsubsd	%xmm5, %xmm9, %xmm9
	vmovsd	-8(%rcx,%r14,8), %xmm11
	vmovsd	(%rcx,%r14,8), %xmm12
	vsubsd	%xmm4, %xmm11, %xmm11
	vmulsd	%xmm9, %xmm9, %xmm13
	vfmadd231sd	%xmm7, %xmm7, %xmm13
	vfmadd231sd	%xmm11, %xmm11, %xmm13
	vaddsd	%xmm0, %xmm13, %xmm13
	vsqrtsd	%xmm13, %xmm13, %xmm14
	vmulsd	%xmm14, %xmm13, %xmm13
	vmovsd	-8(%r8,%r14,8), %xmm14
	vdivsd	%xmm13, %xmm14, %xmm13
	vmovsd	(%r8,%r14,8), %xmm14
	vsubsd	%xmm6, %xmm8, %xmm8
	vsubsd	%xmm5, %xmm10, %xmm10
	vfmadd231sd	%xmm7, %xmm13, %xmm3
	vsubsd	%xmm4, %xmm12, %xmm7
	vmulsd	%xmm10, %xmm10, %xmm12
	vfmadd231sd	%xmm8, %xmm8, %xmm12
	vfmadd231sd	%xmm9, %xmm13, %xmm2
	vfmadd231sd	%xmm7, %xmm7, %xmm12
	vaddsd	%xmm0, %xmm12, %xmm9
	vsqrtsd	%xmm9, %xmm9, %xmm12
	vfmadd231sd	%xmm13, %xmm11, %xmm1
	vmulsd	%xmm12, %xmm9, %xmm9
	vdivsd	%xmm9, %xmm14, %xmm9
	vfmadd231sd	%xmm8, %xmm9, %xmm3
	vfmadd231sd	%xmm10, %xmm9, %xmm2
	vfmadd231sd	%xmm9, %xmm7, %xmm1
	leaq	(%r11,%r14), %r15
	addq	$2, %r15
	addq	$2, %r14
	cmpq	$1, %r15
	jne	.LBB0_3
	testb	$1, %dil
	jne	.LBB0_5
	jmp	.LBB0_6
.LBB0_7:
	popq	%rbx
	popq	%r14
	popq	%r15
.LBB0_8:
	retq
.Lfunc_end0:
	.size	k_nbody, .Lfunc_end0-k_nbody
	.section	".note.GNU-stack","",@progbits
