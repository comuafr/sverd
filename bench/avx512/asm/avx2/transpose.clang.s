	.att_syntax
	.file	"expert.cpp"
	.text
	.globl	k_transpose                     # -- Begin function k_transpose
	.p2align	4
	.type	k_transpose,@function
k_transpose:                            # @k_transpose
# %bb.0:
	testq	%rdi, %rdi
	jle	.LBB0_17
# %bb.1:
	pushq	%rbp
	pushq	%r15
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%rbx
	movabsq	$9223372036854775792, %rax      # imm = 0x7FFFFFFFFFFFFFF0
	movq	%rdi, %rcx
	andq	%rax, %rcx
	orq	$12, %rax
	andq	%rdi, %rax
	leaq	96(%rdx), %r8
	leaq	(,%rdi,8), %r9
	movq	%rdi, %r10
	shlq	$7, %r10
	movq	%rdi, %r11
	shlq	$5, %r11
	xorl	%ebx, %ebx
	jmp	.LBB0_2
	.p2align	4
.LBB0_15:                               #   in Loop: Header=BB0_2 Depth=1
	incq	%rbx
	addq	%r9, %r8
	addq	$8, %rsi
	addq	%r9, %rdx
	cmpq	%rdi, %rbx
	je	.LBB0_16
.LBB0_2:                                # =>This Loop Header: Depth=1
                                        #     Child Loop BB0_7 Depth 2
                                        #     Child Loop BB0_11 Depth 2
                                        #     Child Loop BB0_14 Depth 2
	cmpq	$4, %rdi
	jae	.LBB0_4
# %bb.3:                                #   in Loop: Header=BB0_2 Depth=1
	xorl	%r15d, %r15d
	jmp	.LBB0_13
	.p2align	4
.LBB0_4:                                #   in Loop: Header=BB0_2 Depth=1
	cmpq	$16, %rdi
	movq	%rsi, -8(%rsp)                  # 8-byte Spill
	jae	.LBB0_6
# %bb.5:                                #   in Loop: Header=BB0_2 Depth=1
	xorl	%r14d, %r14d
	jmp	.LBB0_10
	.p2align	4
.LBB0_6:                                #   in Loop: Header=BB0_2 Depth=1
	movq	%rsi, %r14
	xorl	%r15d, %r15d
	.p2align	4
.LBB0_7:                                #   Parent Loop BB0_2 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	leaq	(%r14,%r9), %rsi
	leaq	(%rsi,%r9), %r12
	vmovsd	(%r14), %xmm0                   # xmm0 = mem[0],zero
	vmovhps	(%r14,%r9), %xmm0, %xmm0        # xmm0 = xmm0[0,1],mem[0,1]
	vmovsd	(%r9,%rsi), %xmm1               # xmm1 = mem[0],zero
	vmovhps	(%r9,%r12), %xmm1, %xmm1        # xmm1 = xmm1[0,1],mem[0,1]
	addq	%r9, %r12
	leaq	(%r12,%r9), %rsi
	leaq	(%rsi,%r9), %r13
	vmovsd	(%r9,%r12), %xmm2               # xmm2 = mem[0],zero
	vmovhps	(%r9,%rsi), %xmm2, %xmm2        # xmm2 = xmm2[0,1],mem[0,1]
	leaq	(%r9,%r13), %rsi
	vmovsd	(%r9,%r13), %xmm3               # xmm3 = mem[0],zero
	vmovhps	(%r9,%rsi), %xmm3, %xmm3        # xmm3 = xmm3[0,1],mem[0,1]
	addq	%r9, %rsi
	leaq	(%rsi,%r9), %r12
	leaq	(%r12,%r9), %r13
	leaq	(%r9,%r13), %rbp
	vmovsd	(%r9,%rsi), %xmm4               # xmm4 = mem[0],zero
	vmovhps	(%r9,%r12), %xmm4, %xmm4        # xmm4 = xmm4[0,1],mem[0,1]
	vmovsd	(%r9,%r13), %xmm5               # xmm5 = mem[0],zero
	vmovhps	(%r9,%rbp), %xmm5, %xmm5        # xmm5 = xmm5[0,1],mem[0,1]
	addq	%r9, %rbp
	leaq	(%r9,%rbp), %rsi
	leaq	(%rsi,%r9), %r12
	vmovsd	(%r9,%rbp), %xmm6               # xmm6 = mem[0],zero
	vmovhps	(%r9,%rsi), %xmm6, %xmm6        # xmm6 = xmm6[0,1],mem[0,1]
	vmovsd	(%r9,%r12), %xmm7               # xmm7 = mem[0],zero
	addq	%r9, %r12
	vmovhps	(%r9,%r12), %xmm7, %xmm7        # xmm7 = xmm7[0,1],mem[0,1]
	vmovups	%xmm1, -80(%r8,%r15,8)
	vmovups	%xmm0, -96(%r8,%r15,8)
	vmovups	%xmm3, -48(%r8,%r15,8)
	vmovups	%xmm2, -64(%r8,%r15,8)
	vmovups	%xmm5, -16(%r8,%r15,8)
	vmovups	%xmm4, -32(%r8,%r15,8)
	vmovups	%xmm7, 16(%r8,%r15,8)
	vmovups	%xmm6, (%r8,%r15,8)
	addq	$16, %r15
	addq	%r10, %r14
	cmpq	%r15, %rcx
	jne	.LBB0_7
# %bb.8:                                #   in Loop: Header=BB0_2 Depth=1
	cmpq	%rcx, %rdi
	movq	-8(%rsp), %rsi                  # 8-byte Reload
	je	.LBB0_15
# %bb.9:                                #   in Loop: Header=BB0_2 Depth=1
	movq	%rcx, %r14
	movq	%rcx, %r15
	testb	$12, %dil
	je	.LBB0_13
.LBB0_10:                               #   in Loop: Header=BB0_2 Depth=1
	leaq	3(%r14), %r15
	imulq	%r9, %r15
	leaq	2(%r14), %r12
	imulq	%r9, %r12
	leaq	1(%r14), %r13
	imulq	%r9, %r13
	movq	%r9, %rbp
	imulq	%r14, %rbp
	.p2align	4
.LBB0_11:                               #   Parent Loop BB0_2 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	vmovsd	(%rsi,%rbp), %xmm0              # xmm0 = mem[0],zero
	vmovhps	(%rsi,%r13), %xmm0, %xmm0       # xmm0 = xmm0[0,1],mem[0,1]
	vmovsd	(%rsi,%r12), %xmm1              # xmm1 = mem[0],zero
	vmovhps	(%rsi,%r15), %xmm1, %xmm1       # xmm1 = xmm1[0,1],mem[0,1]
	vmovups	%xmm1, 16(%rdx,%r14,8)
	vmovups	%xmm0, (%rdx,%r14,8)
	addq	$4, %r14
	addq	%r11, %rsi
	cmpq	%r14, %rax
	jne	.LBB0_11
# %bb.12:                               #   in Loop: Header=BB0_2 Depth=1
	movq	%rax, %r15
	cmpq	%rax, %rdi
	movq	-8(%rsp), %rsi                  # 8-byte Reload
	je	.LBB0_15
.LBB0_13:                               #   in Loop: Header=BB0_2 Depth=1
	movq	%r9, %r14
	imulq	%r15, %r14
	addq	%rsi, %r14
	.p2align	4
.LBB0_14:                               #   Parent Loop BB0_2 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	vmovsd	(%r14), %xmm0                   # xmm0 = mem[0],zero
	vmovsd	%xmm0, (%rdx,%r15,8)
	incq	%r15
	addq	%r9, %r14
	cmpq	%r15, %rdi
	jne	.LBB0_14
	jmp	.LBB0_15
.LBB0_16:
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%r15
	popq	%rbp
.LBB0_17:
	retq
.Lfunc_end0:
	.size	k_transpose, .Lfunc_end0-k_transpose
                                        # -- End function
	.section	".note.GNU-stack","",@progbits
