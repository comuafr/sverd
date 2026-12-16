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
	movabsq	$9223372036854775800, %r11
	andq	%rdi, %r11
	xorl	%ebx, %ebx
	vmovsd	.LCPI0_0(%rip), %xmm0
	vbroadcastsd	.LCPI0_0(%rip), %ymm1
	jmp	.LBB0_2
	.p2align	4
.LBB0_8:
	vmovsd	%xmm7, (%r9,%rbx,8)
	vmovsd	%xmm8, (%r10,%rbx,8)
	vmovsd	%xmm5, (%rax,%rbx,8)
	incq	%rbx
	cmpq	%rdi, %rbx
	je	.LBB0_9
.LBB0_2:
	vmovsd	(%rsi,%rbx,8), %xmm2
	vmovsd	(%rdx,%rbx,8), %xmm3
	vmovsd	(%rcx,%rbx,8), %xmm4
	cmpq	$8, %rdi
	jae	.LBB0_4
	vxorpd	%xmm7, %xmm7, %xmm7
	xorl	%r14d, %r14d
	vxorpd	%xmm8, %xmm8, %xmm8
	vxorpd	%xmm5, %xmm5, %xmm5
	jmp	.LBB0_7
	.p2align	4
.LBB0_4:
	vbroadcastsd	%xmm2, %ymm7
	vbroadcastsd	%xmm3, %ymm11
	vbroadcastsd	%xmm4, %ymm12
	vxorpd	%xmm9, %xmm9, %xmm9
	xorl	%r14d, %r14d
	vxorpd	%xmm13, %xmm13, %xmm13
	vxorpd	%xmm8, %xmm8, %xmm8
	vxorpd	%xmm10, %xmm10, %xmm10
	vxorpd	%xmm5, %xmm5, %xmm5
	vxorpd	%xmm6, %xmm6, %xmm6
	.p2align	4
.LBB0_5:
	vmovupd	(%rsi,%r14,8), %ymm14
	vmovupd	32(%rsi,%r14,8), %ymm15
	vsubpd	%ymm7, %ymm14, %ymm14
	vmovupd	(%rdx,%r14,8), %ymm16
	vsubpd	%ymm7, %ymm15, %ymm15
	vmovupd	32(%rdx,%r14,8), %ymm17
	vsubpd	%ymm11, %ymm16, %ymm16
	vmovupd	(%rcx,%r14,8), %ymm18
	vsubpd	%ymm11, %ymm17, %ymm17
	vmovupd	32(%rcx,%r14,8), %ymm19
	vsubpd	%ymm12, %ymm18, %ymm18
	vmulpd	%ymm16, %ymm16, %ymm20
	vmulpd	%ymm17, %ymm17, %ymm21
	vsubpd	%ymm12, %ymm19, %ymm19
	vfmadd231pd	%ymm14, %ymm14, %ymm20
	vfmadd231pd	%ymm15, %ymm15, %ymm21
	vfmadd231pd	%ymm18, %ymm18, %ymm20
	vfmadd231pd	%ymm19, %ymm19, %ymm21
	vaddpd	%ymm1, %ymm20, %ymm20
	vaddpd	%ymm1, %ymm21, %ymm21
	vmovupd	(%r8,%r14,8), %ymm22
	vsqrtpd	%ymm20, %ymm23
	vsqrtpd	%ymm21, %ymm24
	vmovupd	32(%r8,%r14,8), %ymm25
	vmulpd	%ymm23, %ymm20, %ymm20
	vdivpd	%ymm20, %ymm22, %ymm20
	vmulpd	%ymm24, %ymm21, %ymm21
	vdivpd	%ymm21, %ymm25, %ymm21
	vfmadd231pd	%ymm14, %ymm20, %ymm9
	vfmadd231pd	%ymm15, %ymm21, %ymm13
	vfmadd231pd	%ymm16, %ymm20, %ymm8
	vfmadd231pd	%ymm17, %ymm21, %ymm10
	vfmadd231pd	%ymm20, %ymm18, %ymm5
	vfmadd231pd	%ymm21, %ymm19, %ymm6
	addq	$8, %r14
	cmpq	%r14, %r11
	jne	.LBB0_5
	vaddpd	%ymm9, %ymm13, %ymm7
	vextractf128	$1, %ymm7, %xmm9
	vaddpd	%xmm7, %xmm9, %xmm7
	vshufpd	$1, %xmm7, %xmm7, %xmm9
	vaddsd	%xmm7, %xmm9, %xmm7
	vaddpd	%ymm8, %ymm10, %ymm8
	vextractf128	$1, %ymm8, %xmm9
	vaddpd	%xmm9, %xmm8, %xmm8
	vshufpd	$1, %xmm8, %xmm8, %xmm9
	vaddsd	%xmm9, %xmm8, %xmm8
	vaddpd	%ymm5, %ymm6, %ymm5
	vextractf128	$1, %ymm5, %xmm6
	vaddpd	%xmm6, %xmm5, %xmm5
	vshufpd	$1, %xmm5, %xmm5, %xmm6
	vaddsd	%xmm6, %xmm5, %xmm5
	movq	%r11, %r14
	cmpq	%r11, %rdi
	je	.LBB0_8
	.p2align	4
.LBB0_7:
	vmovsd	(%rsi,%r14,8), %xmm6
	vmovsd	(%rdx,%r14,8), %xmm9
	vsubsd	%xmm2, %xmm6, %xmm6
	vsubsd	%xmm3, %xmm9, %xmm9
	vmovsd	(%rcx,%r14,8), %xmm10
	vsubsd	%xmm4, %xmm10, %xmm10
	vmulsd	%xmm9, %xmm9, %xmm11
	vfmadd231sd	%xmm6, %xmm6, %xmm11
	vfmadd231sd	%xmm10, %xmm10, %xmm11
	vaddsd	%xmm0, %xmm11, %xmm11
	vmovsd	(%r8,%r14,8), %xmm12
	vsqrtsd	%xmm11, %xmm11, %xmm13
	vmulsd	%xmm13, %xmm11, %xmm11
	vdivsd	%xmm11, %xmm12, %xmm11
	vfmadd231sd	%xmm6, %xmm11, %xmm7
	vfmadd231sd	%xmm9, %xmm11, %xmm8
	vfmadd231sd	%xmm11, %xmm10, %xmm5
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
