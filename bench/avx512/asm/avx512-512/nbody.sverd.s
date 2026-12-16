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
	jle	.LBB0_16
	pushq	%r15
	pushq	%r14
	pushq	%r12
	pushq	%rbx
	vbroadcastsd	.LCPI0_0(%rip), %ymm1
	vbroadcastsd	.LCPI0_0(%rip), %zmm2
	vmovsd	.LCPI0_0(%rip), %xmm0
	movq	48(%rsp), %rax
	movq	40(%rsp), %r10
	movabsq	$9223372036854775792, %r11
	movq	%rdi, %rbx
	xorl	%r14d, %r14d
	andq	%r11, %rbx
	orq	$12, %r11
	andq	%rdi, %r11
	jmp	.LBB0_2
	.p2align	4
.LBB0_14:
	vmovsd	%xmm6, (%r9,%r14,8)
	vmovsd	%xmm7, (%r10,%r14,8)
	vmovsd	%xmm8, (%rax,%r14,8)
	incq	%r14
	cmpq	%rdi, %r14
	je	.LBB0_15
.LBB0_2:
	vmovsd	(%rsi,%r14,8), %xmm3
	vmovsd	(%rdx,%r14,8), %xmm4
	vmovsd	(%rcx,%r14,8), %xmm5
	cmpq	$4, %rdi
	jae	.LBB0_4
	vxorpd	%xmm6, %xmm6, %xmm6
	xorl	%r12d, %r12d
	vxorpd	%xmm7, %xmm7, %xmm7
	vxorpd	%xmm8, %xmm8, %xmm8
	jmp	.LBB0_13
	.p2align	4
.LBB0_4:
	cmpq	$16, %rdi
	jae	.LBB0_6
	vxorpd	%xmm6, %xmm6, %xmm6
	xorl	%r15d, %r15d
	vxorpd	%xmm7, %xmm7, %xmm7
	vxorpd	%xmm8, %xmm8, %xmm8
	jmp	.LBB0_10
	.p2align	4
.LBB0_6:
	vbroadcastsd	%xmm3, %zmm6
	vbroadcastsd	%xmm4, %zmm12
	vbroadcastsd	%xmm5, %zmm13
	vxorpd	%xmm11, %xmm11, %xmm11
	xorl	%r15d, %r15d
	vxorpd	%xmm14, %xmm14, %xmm14
	vxorpd	%xmm7, %xmm7, %xmm7
	vxorpd	%xmm10, %xmm10, %xmm10
	vxorpd	%xmm8, %xmm8, %xmm8
	vxorpd	%xmm9, %xmm9, %xmm9
	.p2align	4
.LBB0_7:
	vmovupd	(%rdx,%r15,8), %zmm17
	vmovupd	64(%rdx,%r15,8), %zmm18
	vmovupd	(%rsi,%r15,8), %zmm15
	vmovupd	64(%rsi,%r15,8), %zmm16
	vmovupd	(%rcx,%r15,8), %zmm19
	vmovupd	64(%rcx,%r15,8), %zmm20
	vmovupd	(%r8,%r15,8), %zmm23
	vmovupd	64(%r8,%r15,8), %zmm26
	addq	$16, %r15
	vsubpd	%zmm12, %zmm17, %zmm17
	vsubpd	%zmm12, %zmm18, %zmm18
	vsubpd	%zmm6, %zmm15, %zmm15
	vsubpd	%zmm6, %zmm16, %zmm16
	vsubpd	%zmm13, %zmm19, %zmm19
	vsubpd	%zmm13, %zmm20, %zmm20
	vmulpd	%zmm17, %zmm17, %zmm21
	vmulpd	%zmm18, %zmm18, %zmm22
	vfmadd231pd	%zmm15, %zmm15, %zmm21
	vfmadd231pd	%zmm16, %zmm16, %zmm22
	vfmadd231pd	%zmm19, %zmm19, %zmm21
	vfmadd231pd	%zmm20, %zmm20, %zmm22
	vaddpd	%zmm2, %zmm21, %zmm21
	vaddpd	%zmm2, %zmm22, %zmm22
	vsqrtpd	%zmm21, %zmm24
	vsqrtpd	%zmm22, %zmm25
	vmulpd	%zmm24, %zmm21, %zmm21
	vmulpd	%zmm25, %zmm22, %zmm22
	vdivpd	%zmm21, %zmm23, %zmm21
	vdivpd	%zmm22, %zmm26, %zmm22
	vfmadd231pd	%zmm15, %zmm21, %zmm11
	vfmadd231pd	%zmm16, %zmm22, %zmm14
	vfmadd231pd	%zmm17, %zmm21, %zmm7
	vfmadd231pd	%zmm18, %zmm22, %zmm10
	vfmadd231pd	%zmm21, %zmm19, %zmm8
	vfmadd231pd	%zmm22, %zmm20, %zmm9
	cmpq	%r15, %rbx
	jne	.LBB0_7
	vaddpd	%zmm11, %zmm14, %zmm6
	vaddpd	%zmm7, %zmm10, %zmm7
	vaddpd	%zmm8, %zmm9, %zmm8
	vextractf64x4	$1, %zmm6, %ymm11
	vextractf64x4	$1, %zmm7, %ymm10
	vextractf64x4	$1, %zmm8, %ymm9
	vaddpd	%zmm11, %zmm6, %zmm6
	vaddpd	%zmm10, %zmm7, %zmm7
	vaddpd	%zmm9, %zmm8, %zmm8
	vextractf128	$1, %ymm6, %xmm11
	vextractf128	$1, %ymm7, %xmm10
	vextractf128	$1, %ymm8, %xmm9
	vaddpd	%xmm6, %xmm11, %xmm6
	vaddpd	%xmm7, %xmm10, %xmm7
	vaddpd	%xmm9, %xmm8, %xmm8
	vshufpd	$1, %xmm6, %xmm6, %xmm11
	vshufpd	$1, %xmm7, %xmm7, %xmm10
	vshufpd	$1, %xmm8, %xmm8, %xmm9
	vaddsd	%xmm6, %xmm11, %xmm6
	vaddsd	%xmm7, %xmm10, %xmm7
	vaddsd	%xmm9, %xmm8, %xmm8
	cmpq	%rbx, %rdi
	je	.LBB0_14
	movq	%rbx, %r15
	movq	%rbx, %r12
	testb	$12, %dil
	je	.LBB0_13
.LBB0_10:
	vbroadcastsd	%xmm3, %ymm9
	vbroadcastsd	%xmm4, %ymm10
	vbroadcastsd	%xmm5, %ymm11
	vmovq	%xmm6, %xmm6
	vmovq	%xmm7, %xmm7
	vmovq	%xmm8, %xmm8
	.p2align	4
.LBB0_11:
	vmovupd	(%rdx,%r15,8), %ymm13
	vmovupd	(%rsi,%r15,8), %ymm12
	vmovupd	(%rcx,%r15,8), %ymm14
	vmovupd	(%r8,%r15,8), %ymm16
	addq	$4, %r15
	vsubpd	%ymm10, %ymm13, %ymm13
	vsubpd	%ymm9, %ymm12, %ymm12
	vsubpd	%ymm11, %ymm14, %ymm14
	vmulpd	%ymm13, %ymm13, %ymm15
	vfmadd231pd	%ymm12, %ymm12, %ymm15
	vfmadd231pd	%ymm14, %ymm14, %ymm15
	vaddpd	%ymm1, %ymm15, %ymm15
	vsqrtpd	%ymm15, %ymm17
	vmulpd	%ymm17, %ymm15, %ymm15
	vdivpd	%ymm15, %ymm16, %ymm15
	vfmadd231pd	%ymm12, %ymm15, %ymm6
	vfmadd231pd	%ymm13, %ymm15, %ymm7
	vfmadd231pd	%ymm15, %ymm14, %ymm8
	cmpq	%r15, %r11
	jne	.LBB0_11
	vextractf128	$1, %ymm6, %xmm9
	movq	%r11, %r12
	vaddpd	%xmm6, %xmm9, %xmm6
	vshufpd	$1, %xmm6, %xmm6, %xmm9
	vaddsd	%xmm6, %xmm9, %xmm6
	vextractf128	$1, %ymm7, %xmm9
	vaddpd	%xmm7, %xmm9, %xmm7
	vshufpd	$1, %xmm7, %xmm7, %xmm9
	vaddsd	%xmm7, %xmm9, %xmm7
	vextractf128	$1, %ymm8, %xmm9
	vaddpd	%xmm9, %xmm8, %xmm8
	vshufpd	$1, %xmm8, %xmm8, %xmm9
	vaddsd	%xmm9, %xmm8, %xmm8
	cmpq	%r11, %rdi
	je	.LBB0_14
	.p2align	4
.LBB0_13:
	vmovsd	(%rdx,%r12,8), %xmm10
	vmovsd	(%rsi,%r12,8), %xmm9
	vmovsd	(%rcx,%r12,8), %xmm11
	vmovsd	(%r8,%r12,8), %xmm13
	incq	%r12
	vsubsd	%xmm4, %xmm10, %xmm10
	vsubsd	%xmm3, %xmm9, %xmm9
	vsubsd	%xmm5, %xmm11, %xmm11
	vmulsd	%xmm10, %xmm10, %xmm12
	vfmadd231sd	%xmm9, %xmm9, %xmm12
	vfmadd231sd	%xmm11, %xmm11, %xmm12
	vaddsd	%xmm0, %xmm12, %xmm12
	vsqrtsd	%xmm12, %xmm12, %xmm14
	vmulsd	%xmm14, %xmm12, %xmm12
	vdivsd	%xmm12, %xmm13, %xmm12
	vfmadd231sd	%xmm9, %xmm12, %xmm6
	vfmadd231sd	%xmm10, %xmm12, %xmm7
	vfmadd231sd	%xmm12, %xmm11, %xmm8
	cmpq	%r12, %rdi
	jne	.LBB0_13
	jmp	.LBB0_14
.LBB0_15:
	popq	%rbx
	popq	%r12
	popq	%r14
	popq	%r15
.LBB0_16:
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_nbody, .Lfunc_end0-k_nbody

	.section	".note.GNU-stack","",@progbits
