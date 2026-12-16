	.att_syntax
	.file	"expert.cpp"
	.text
	.globl	k_dgemm                         # -- Begin function k_dgemm
	.p2align	4
	.type	k_dgemm,@function
k_dgemm:                                # @k_dgemm
# %bb.0:
	testq	%rdi, %rdi
	jle	.LBB0_18
# %bb.1:
	pushq	%rbp
	pushq	%r15
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%rbx
	movabsq	$9223372036854775792, %rax      # imm = 0x7FFFFFFFFFFFFFF0
	movq	%rdi, %r11
	andq	%rax, %r11
	orq	$12, %rax
	andq	%rdi, %rax
	leaq	96(%rcx), %r9
	leaq	(,%rdi,8), %r10
	xorl	%ebx, %ebx
	jmp	.LBB0_2
	.p2align	4
.LBB0_16:                               #   in Loop: Header=BB0_2 Depth=1
	incq	%rbx
	addq	%r10, %r9
	addq	%r10, %rcx
	cmpq	%rdi, %rbx
	je	.LBB0_17
.LBB0_2:                                # =>This Loop Header: Depth=1
                                        #     Child Loop BB0_3 Depth 2
                                        #       Child Loop BB0_8 Depth 3
                                        #       Child Loop BB0_12 Depth 3
                                        #       Child Loop BB0_14 Depth 3
	movq	%rbx, %r8
	imulq	%rdi, %r8
	leaq	(%rdx,%r8,8), %r14
	movq	%rsi, %r15
	leaq	96(%rsi), %r12
	xorl	%r13d, %r13d
	jmp	.LBB0_3
	.p2align	4
.LBB0_15:                               #   in Loop: Header=BB0_3 Depth=2
	incq	%r13
	addq	%r10, %r12
	addq	%r10, %r15
	cmpq	%rdi, %r13
	je	.LBB0_16
.LBB0_3:                                #   Parent Loop BB0_2 Depth=1
                                        # =>  This Loop Header: Depth=2
                                        #       Child Loop BB0_8 Depth 3
                                        #       Child Loop BB0_12 Depth 3
                                        #       Child Loop BB0_14 Depth 3
	vmovsd	(%r14,%r13,8), %xmm0            # xmm0 = mem[0],zero
	cmpq	$4, %rdi
	jae	.LBB0_5
# %bb.4:                                #   in Loop: Header=BB0_3 Depth=2
	xorl	%ebp, %ebp
	jmp	.LBB0_14
	.p2align	4
.LBB0_5:                                #   in Loop: Header=BB0_3 Depth=2
	cmpq	$16, %rdi
	jae	.LBB0_7
# %bb.6:                                #   in Loop: Header=BB0_3 Depth=2
	xorl	%r8d, %r8d
	jmp	.LBB0_11
	.p2align	4
.LBB0_7:                                #   in Loop: Header=BB0_3 Depth=2
	vbroadcastsd	%xmm0, %ymm1
	xorl	%ebp, %ebp
	.p2align	4
.LBB0_8:                                #   Parent Loop BB0_2 Depth=1
                                        #     Parent Loop BB0_3 Depth=2
                                        # =>    This Inner Loop Header: Depth=3
	vmovupd	-96(%r12,%rbp,8), %ymm2
	vmovupd	-64(%r12,%rbp,8), %ymm3
	vmovupd	-32(%r12,%rbp,8), %ymm4
	vmovupd	(%r12,%rbp,8), %ymm5
	vfmadd213pd	-96(%r9,%rbp,8), %ymm1, %ymm2 # ymm2 = (ymm1 * ymm2) + mem
	vfmadd213pd	-64(%r9,%rbp,8), %ymm1, %ymm3 # ymm3 = (ymm1 * ymm3) + mem
	vfmadd213pd	-32(%r9,%rbp,8), %ymm1, %ymm4 # ymm4 = (ymm1 * ymm4) + mem
	vfmadd213pd	(%r9,%rbp,8), %ymm1, %ymm5 # ymm5 = (ymm1 * ymm5) + mem
	vmovupd	%ymm2, -96(%r9,%rbp,8)
	vmovupd	%ymm3, -64(%r9,%rbp,8)
	vmovupd	%ymm4, -32(%r9,%rbp,8)
	vmovupd	%ymm5, (%r9,%rbp,8)
	addq	$16, %rbp
	cmpq	%rbp, %r11
	jne	.LBB0_8
# %bb.9:                                #   in Loop: Header=BB0_3 Depth=2
	cmpq	%r11, %rdi
	je	.LBB0_15
# %bb.10:                               #   in Loop: Header=BB0_3 Depth=2
	movq	%r11, %r8
	movq	%r11, %rbp
	testb	$12, %dil
	je	.LBB0_14
.LBB0_11:                               #   in Loop: Header=BB0_3 Depth=2
	vbroadcastsd	%xmm0, %ymm1
	.p2align	4
.LBB0_12:                               #   Parent Loop BB0_2 Depth=1
                                        #     Parent Loop BB0_3 Depth=2
                                        # =>    This Inner Loop Header: Depth=3
	vmovupd	(%r15,%r8,8), %ymm2
	vfmadd213pd	(%rcx,%r8,8), %ymm1, %ymm2 # ymm2 = (ymm1 * ymm2) + mem
	vmovupd	%ymm2, (%rcx,%r8,8)
	addq	$4, %r8
	cmpq	%r8, %rax
	jne	.LBB0_12
# %bb.13:                               #   in Loop: Header=BB0_3 Depth=2
	movq	%rax, %rbp
	cmpq	%rax, %rdi
	je	.LBB0_15
	.p2align	4
.LBB0_14:                               #   Parent Loop BB0_2 Depth=1
                                        #     Parent Loop BB0_3 Depth=2
                                        # =>    This Inner Loop Header: Depth=3
	vmovsd	(%r15,%rbp,8), %xmm1            # xmm1 = mem[0],zero
	vfmadd213sd	(%rcx,%rbp,8), %xmm0, %xmm1 # xmm1 = (xmm0 * xmm1) + mem
	vmovsd	%xmm1, (%rcx,%rbp,8)
	incq	%rbp
	cmpq	%rbp, %rdi
	jne	.LBB0_14
	jmp	.LBB0_15
.LBB0_17:
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%r15
	popq	%rbp
.LBB0_18:
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_dgemm, .Lfunc_end0-k_dgemm
                                        # -- End function
	.section	".note.GNU-stack","",@progbits
