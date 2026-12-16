	.att_syntax
	.file	"nbody.sverd"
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
	jle	.LBB0_10
	pushq	%r14
	pushq	%rbx
	movq	32(%rsp), %rax
	movq	24(%rsp), %r10
	movabsq	$9223372036854775804, %r11
	andq	%rdi, %r11
	xorl	%ebx, %ebx
	vmovsd	.LCPI0_0(%rip), %xmm0
	vbroadcastsd	.LCPI0_0(%rip), %ymm15
	jmp	.LBB0_2
	.p2align	4
.LBB0_8:
	vmovsd	%xmm5, (%r9,%rbx,8)
	vmovsd	%xmm6, (%r10,%rbx,8)
	vmovsd	%xmm7, (%rax,%rbx,8)
	incq	%rbx
	cmpq	%rdi, %rbx
	je	.LBB0_9
.LBB0_2:
	vmovsd	(%rsi,%rbx,8), %xmm2
	vmovsd	(%rdx,%rbx,8), %xmm3
	vmovsd	(%rcx,%rbx,8), %xmm4
	cmpq	$4, %rdi
	jae	.LBB0_4
	vxorpd	%xmm5, %xmm5, %xmm5
	xorl	%r14d, %r14d
	vxorpd	%xmm6, %xmm6, %xmm6
	vxorpd	%xmm7, %xmm7, %xmm7
	jmp	.LBB0_7
	.p2align	4
.LBB0_4:
	vbroadcastsd	%xmm2, %ymm8
	vbroadcastsd	%xmm3, %ymm9
	vbroadcastsd	%xmm4, %ymm10
	vxorpd	%xmm5, %xmm5, %xmm5
	xorl	%r14d, %r14d
	vxorpd	%xmm6, %xmm6, %xmm6
	vxorpd	%xmm7, %xmm7, %xmm7
	.p2align	4
.LBB0_5:
	vmovupd	(%rsi,%r14,8), %ymm11
	vmovupd	(%rdx,%r14,8), %ymm12
	vsubpd	%ymm8, %ymm11, %ymm11
	vsubpd	%ymm9, %ymm12, %ymm12
	vmovupd	(%rcx,%r14,8), %ymm13
	vmulpd	%ymm12, %ymm12, %ymm14
	vsubpd	%ymm10, %ymm13, %ymm13
	vfmadd231pd	%ymm11, %ymm11, %ymm14
	vfmadd231pd	%ymm13, %ymm13, %ymm14
	vaddpd	%ymm15, %ymm14, %ymm14
	vmovapd	%ymm15, %ymm0
	vmovupd	(%r8,%r14,8), %ymm15
	vsqrtpd	%ymm14, %ymm1
	vmulpd	%ymm1, %ymm14, %ymm1
	vdivpd	%ymm1, %ymm15, %ymm1
	vmovapd	%ymm0, %ymm15
	vfmadd231pd	%ymm11, %ymm1, %ymm5
	vfmadd231pd	%ymm12, %ymm1, %ymm6
	vfmadd231pd	%ymm1, %ymm13, %ymm7
	addq	$4, %r14
	cmpq	%r14, %r11
	jne	.LBB0_5
	vextractf128	$1, %ymm5, %xmm1
	vaddpd	%xmm1, %xmm5, %xmm1
	vshufpd	$1, %xmm1, %xmm1, %xmm5
	vaddsd	%xmm5, %xmm1, %xmm5
	vextractf128	$1, %ymm6, %xmm1
	vaddpd	%xmm1, %xmm6, %xmm1
	vshufpd	$1, %xmm1, %xmm1, %xmm6
	vaddsd	%xmm6, %xmm1, %xmm6
	vextractf128	$1, %ymm7, %xmm1
	vaddpd	%xmm1, %xmm7, %xmm1
	vshufpd	$1, %xmm1, %xmm1, %xmm7
	vaddsd	%xmm7, %xmm1, %xmm7
	movq	%r11, %r14
	cmpq	%r11, %rdi
	vmovsd	.LCPI0_0(%rip), %xmm0
	je	.LBB0_8
	.p2align	4
.LBB0_7:
	vmovsd	(%rsi,%r14,8), %xmm1
	vmovsd	(%rdx,%r14,8), %xmm8
	vsubsd	%xmm2, %xmm1, %xmm1
	vsubsd	%xmm3, %xmm8, %xmm8
	vmovsd	(%rcx,%r14,8), %xmm9
	vmulsd	%xmm8, %xmm8, %xmm10
	vsubsd	%xmm4, %xmm9, %xmm9
	vfmadd231sd	%xmm1, %xmm1, %xmm10
	vfmadd231sd	%xmm9, %xmm9, %xmm10
	vaddsd	%xmm0, %xmm10, %xmm10
	vmovsd	(%r8,%r14,8), %xmm11
	vsqrtsd	%xmm10, %xmm10, %xmm12
	vmulsd	%xmm12, %xmm10, %xmm10
	vdivsd	%xmm10, %xmm11, %xmm10
	vfmadd231sd	%xmm1, %xmm10, %xmm5
	vfmadd231sd	%xmm8, %xmm10, %xmm6
	vfmadd231sd	%xmm10, %xmm9, %xmm7
	incq	%r14
	cmpq	%r14, %rdi
	jne	.LBB0_7
	jmp	.LBB0_8
.LBB0_9:
	popq	%rbx
	popq	%r14
.LBB0_10:
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_nbody, .Lfunc_end0-k_nbody

	.section	".note.GNU-stack","",@progbits
