	.att_syntax
	.file	"expert.cpp"
	.text
	.globl	k_daxpy                         # -- Begin function k_daxpy
	.p2align	4
	.type	k_daxpy,@function
k_daxpy:                                # @k_daxpy
# %bb.0:
	testq	%rdi, %rdi
	jle	.LBB0_13
# %bb.1:
	cmpq	$4, %rdi
	jae	.LBB0_4
# %bb.2:
	xorl	%eax, %eax
	jmp	.LBB0_3
.LBB0_4:
	movabsq	$9223372036854775776, %rcx      # imm = 0x7FFFFFFFFFFFFFE0
	cmpq	$32, %rdi
	jae	.LBB0_6
# %bb.5:
	xorl	%eax, %eax
	jmp	.LBB0_10
.LBB0_6:
	vbroadcastsd	%xmm0, %zmm1
	movq	%rdi, %rax
	andq	%rcx, %rax
	xorl	%r8d, %r8d
	.p2align	4
.LBB0_7:                                # =>This Inner Loop Header: Depth=1
	vmovupd	(%rsi,%r8,8), %zmm2
	vmovupd	64(%rsi,%r8,8), %zmm3
	vmovupd	128(%rsi,%r8,8), %zmm4
	vmovupd	192(%rsi,%r8,8), %zmm5
	vfmadd213pd	(%rdx,%r8,8), %zmm1, %zmm2 # zmm2 = (zmm1 * zmm2) + mem
	vfmadd213pd	64(%rdx,%r8,8), %zmm1, %zmm3 # zmm3 = (zmm1 * zmm3) + mem
	vfmadd213pd	128(%rdx,%r8,8), %zmm1, %zmm4 # zmm4 = (zmm1 * zmm4) + mem
	vfmadd213pd	192(%rdx,%r8,8), %zmm1, %zmm5 # zmm5 = (zmm1 * zmm5) + mem
	vmovupd	%zmm2, (%rdx,%r8,8)
	vmovupd	%zmm3, 64(%rdx,%r8,8)
	vmovupd	%zmm4, 128(%rdx,%r8,8)
	vmovupd	%zmm5, 192(%rdx,%r8,8)
	addq	$32, %r8
	cmpq	%r8, %rax
	jne	.LBB0_7
# %bb.8:
	cmpq	%rax, %rdi
	je	.LBB0_13
# %bb.9:
	testb	$28, %dil
	je	.LBB0_3
.LBB0_10:
	addq	$28, %rcx
	vbroadcastsd	%xmm0, %ymm1
	movq	%rax, %r8
	movq	%rcx, %rax
	andq	%rdi, %rax
	.p2align	4
.LBB0_11:                               # =>This Inner Loop Header: Depth=1
	vmovupd	(%rsi,%r8,8), %ymm2
	vfmadd213pd	(%rdx,%r8,8), %ymm1, %ymm2 # ymm2 = (ymm1 * ymm2) + mem
	vmovupd	%ymm2, (%rdx,%r8,8)
	addq	$4, %r8
	cmpq	%r8, %rax
	jne	.LBB0_11
	jmp	.LBB0_12
.LBB0_3:
	vmovsd	(%rsi,%rax,8), %xmm1            # xmm1 = mem[0],zero
	vfmadd213sd	(%rdx,%rax,8), %xmm0, %xmm1 # xmm1 = (xmm0 * xmm1) + mem
	vmovsd	%xmm1, (%rdx,%rax,8)
	incq	%rax
.LBB0_12:
	cmpq	%rax, %rdi
	jne	.LBB0_3
.LBB0_13:
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_daxpy, .Lfunc_end0-k_daxpy
                                        # -- End function
	.section	".note.GNU-stack","",@progbits
