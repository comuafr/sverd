	.att_syntax
	.file	"FIRModule"
	.text
	.globl	_QMintegrate_modPsquare_law
	.p2align	4
	.type	_QMintegrate_modPsquare_law,@function
_QMintegrate_modPsquare_law:
	vmovsd	(%rdi), %xmm0
	vmulsd	_QMintegrate_modEcoeff(%rip), %xmm0, %xmm1
	vmulsd	%xmm1, %xmm0, %xmm0
	retq
.Lfunc_end0:
	.size	_QMintegrate_modPsquare_law, .Lfunc_end0-_QMintegrate_modPsquare_law

	.section	.rodata.cst8,"aM",@progbits,8
	.p2align	3, 0x0
.LCPI1_0:
	.quad	0x3fe0000000000000
	.text
	.globl	_QMintegrate_modPintegrate
	.p2align	4
	.type	_QMintegrate_modPintegrate,@function
_QMintegrate_modPintegrate:
	.cfi_startproc
	pushq	%r15
	.cfi_def_cfa_offset 16
	pushq	%r14
	.cfi_def_cfa_offset 24
	pushq	%r12
	.cfi_def_cfa_offset 32
	pushq	%rbx
	.cfi_def_cfa_offset 40
	subq	$40, %rsp
	.cfi_def_cfa_offset 80
	.cfi_offset %rbx, -40
	.cfi_offset %r12, -32
	.cfi_offset %r14, -24
	.cfi_offset %r15, -16
	movq	(%rcx), %r15
	testq	%r15, %r15
	jle	.LBB1_1
	vmovsd	(%rdx), %xmm0
	vmovsd	(%rsi), %xmm2
	leaq	32(%rsp), %r14
	movq	%rdi, %rbx
	xorl	%r12d, %r12d
	vcvtsi2sd	%r15, %xmm15, %xmm1
	vsubsd	%xmm2, %xmm0, %xmm0
	vmovsd	%xmm2, 24(%rsp)
	vdivsd	%xmm1, %xmm0, %xmm0
	vmovsd	%xmm0, 16(%rsp)
	vxorpd	%xmm0, %xmm0, %xmm0
	.p2align	4
.LBB1_3:
	vmovsd	%xmm0, 8(%rsp)
	vcvtsi2sd	%r12, %xmm15, %xmm0
	vaddsd	.LCPI1_0(%rip), %xmm0, %xmm0
	vmovsd	16(%rsp), %xmm1
	movq	%r14, %rdi
	vfmadd213sd	24(%rsp), %xmm1, %xmm0
	vmovsd	%xmm0, 32(%rsp)
	callq	*%rbx
	vmovsd	8(%rsp), %xmm1
	incq	%r12
	vfmadd231sd	16(%rsp), %xmm0, %xmm1
	vmovsd	%xmm1, 8(%rsp)
	vmovsd	8(%rsp), %xmm0
	cmpq	%r12, %r15
	jne	.LBB1_3
	jmp	.LBB1_4
.LBB1_1:
	vxorpd	%xmm0, %xmm0, %xmm0
.LBB1_4:
	addq	$40, %rsp
	.cfi_def_cfa_offset 40
	popq	%rbx
	.cfi_def_cfa_offset 32
	popq	%r12
	.cfi_def_cfa_offset 24
	popq	%r14
	.cfi_def_cfa_offset 16
	popq	%r15
	.cfi_def_cfa_offset 8
	retq
.Lfunc_end1:
	.size	_QMintegrate_modPintegrate, .Lfunc_end1-_QMintegrate_modPintegrate
	.cfi_endproc

	.section	.rodata.cst8,"aM",@progbits,8
	.p2align	3, 0x0
.LCPI2_0:
	.quad	0x3fe0000000000000
	.text
	.globl	k_integrate
	.p2align	4
	.type	k_integrate,@function
k_integrate:
	vmovsd	%xmm2, _QMintegrate_modEcoeff(%rip)
	testq	%rdi, %rdi
	jle	.LBB2_1
	vcvtsi2sd	%rdi, %xmm15, %xmm3
	vsubsd	%xmm0, %xmm1, %xmm1
	movl	%edi, %eax
	andl	$7, %eax
	vdivsd	%xmm3, %xmm1, %xmm3
	cmpq	$8, %rdi
	jae	.LBB2_4
	vxorpd	%xmm1, %xmm1, %xmm1
	xorl	%ecx, %ecx
	jmp	.LBB2_7
.LBB2_1:
	vxorps	%xmm0, %xmm0, %xmm0
	retq
.LBB2_4:
	vmovsd	.LCPI2_0(%rip), %xmm4
	movabsq	$9223372036854775800, %rcx
	vxorpd	%xmm1, %xmm1, %xmm1
	andq	%rcx, %rdi
	xorl	%ecx, %ecx
	.p2align	4
.LBB2_5:
	vcvtsi2sd	%rcx, %xmm15, %xmm5
	leaq	1(%rcx), %rdx
	vaddsd	%xmm4, %xmm5, %xmm5
	vfmadd213sd	%xmm0, %xmm3, %xmm5
	vmulsd	%xmm5, %xmm2, %xmm6
	vmulsd	%xmm6, %xmm5, %xmm5
	vfmadd213sd	%xmm1, %xmm3, %xmm5
	vcvtsi2sd	%rdx, %xmm15, %xmm1
	leaq	2(%rcx), %rdx
	vaddsd	%xmm4, %xmm1, %xmm1
	vfmadd213sd	%xmm0, %xmm3, %xmm1
	vmulsd	%xmm1, %xmm2, %xmm6
	vmulsd	%xmm6, %xmm1, %xmm1
	vcvtsi2sd	%rdx, %xmm15, %xmm6
	leaq	3(%rcx), %rdx
	vfmadd213sd	%xmm5, %xmm3, %xmm1
	vaddsd	%xmm4, %xmm6, %xmm5
	vfmadd213sd	%xmm0, %xmm3, %xmm5
	vmulsd	%xmm5, %xmm2, %xmm6
	vmulsd	%xmm6, %xmm5, %xmm5
	vfmadd213sd	%xmm1, %xmm3, %xmm5
	vcvtsi2sd	%rdx, %xmm15, %xmm1
	leaq	4(%rcx), %rdx
	vaddsd	%xmm4, %xmm1, %xmm1
	vfmadd213sd	%xmm0, %xmm3, %xmm1
	vmulsd	%xmm1, %xmm2, %xmm6
	vmulsd	%xmm6, %xmm1, %xmm1
	vfmadd213sd	%xmm5, %xmm3, %xmm1
	vcvtsi2sd	%rdx, %xmm15, %xmm5
	leaq	5(%rcx), %rdx
	vaddsd	%xmm4, %xmm5, %xmm5
	vfmadd213sd	%xmm0, %xmm3, %xmm5
	vmulsd	%xmm5, %xmm2, %xmm6
	vmulsd	%xmm6, %xmm5, %xmm5
	vcvtsi2sd	%rdx, %xmm15, %xmm6
	leaq	6(%rcx), %rdx
	vfmadd213sd	%xmm1, %xmm3, %xmm5
	vaddsd	%xmm4, %xmm6, %xmm1
	vfmadd213sd	%xmm0, %xmm3, %xmm1
	vmulsd	%xmm1, %xmm2, %xmm6
	vmulsd	%xmm6, %xmm1, %xmm1
	vfmadd213sd	%xmm5, %xmm3, %xmm1
	vcvtsi2sd	%rdx, %xmm15, %xmm5
	leaq	7(%rcx), %rdx
	addq	$8, %rcx
	vaddsd	%xmm4, %xmm5, %xmm5
	vfmadd213sd	%xmm0, %xmm3, %xmm5
	vmulsd	%xmm5, %xmm2, %xmm6
	vmulsd	%xmm6, %xmm5, %xmm5
	vfmadd213sd	%xmm1, %xmm3, %xmm5
	vcvtsi2sd	%rdx, %xmm15, %xmm1
	vaddsd	%xmm4, %xmm1, %xmm1
	vfmadd213sd	%xmm0, %xmm3, %xmm1
	vmulsd	%xmm1, %xmm2, %xmm6
	vmulsd	%xmm6, %xmm1, %xmm1
	vfmadd213sd	%xmm5, %xmm3, %xmm1
	cmpq	%rdi, %rcx
	jne	.LBB2_5
	testq	%rax, %rax
	je	.LBB2_9
.LBB2_7:
	vmovsd	.LCPI2_0(%rip), %xmm4
	.p2align	4
.LBB2_8:
	vcvtsi2sd	%rcx, %xmm15, %xmm5
	incq	%rcx
	decq	%rax
	vaddsd	%xmm4, %xmm5, %xmm5
	vfmadd213sd	%xmm0, %xmm3, %xmm5
	vmulsd	%xmm5, %xmm2, %xmm6
	vmulsd	%xmm6, %xmm5, %xmm5
	vfmadd231sd	%xmm5, %xmm3, %xmm1
	jne	.LBB2_8
.LBB2_9:
	vmovapd	%xmm1, %xmm0
	retq
.Lfunc_end2:
	.size	k_integrate, .Lfunc_end2-k_integrate

	.type	_QMintegrate_modEcoeff,@object
	.bss
	.globl	_QMintegrate_modEcoeff
	.p2align	3, 0x0
_QMintegrate_modEcoeff:
	.quad	0x0000000000000000
	.size	_QMintegrate_modEcoeff, 8
	.section	".note.GNU-stack","",@progbits
