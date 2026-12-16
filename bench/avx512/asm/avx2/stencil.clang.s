	.att_syntax
	.file	"expert.cpp"
	.section	.rodata.cst8,"aM",@progbits,8
	.p2align	3, 0x0                          # -- Begin function k_stencil
.LCPI0_0:
	.quad	0x3fd0000000000000              # double 0.25
	.text
	.globl	k_stencil
	.p2align	4
	.type	k_stencil,@function
k_stencil:                              # @k_stencil
# %bb.0:
	pushq	%rbp
	pushq	%r15
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%rbx
	subq	$32, %rsp
	movq	%rcx, -88(%rsp)                 # 8-byte Spill
	movq	%rdx, -96(%rsp)                 # 8-byte Spill
	movq	%rsi, -112(%rsp)                # 8-byte Spill
	movq	%r8, 16(%rsp)                   # 8-byte Spill
	testq	%r8, %r8
	jle	.LBB0_34
# %bb.1:
	cmpq	$3, -112(%rsp)                  # 8-byte Folded Reload
	setl	%al
	cmpq	$3, %rdi
	setl	%cl
	orb	%al, %cl
	je	.LBB0_2
.LBB0_34:
	addq	$32, %rsp
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%r15
	popq	%rbp
	vzeroupper
	retq
.LBB0_2:
	addq	$-2, -112(%rsp)                 # 8-byte Folded Spill
	leaq	-2(%rdi), %rsi
	movq	%rsi, %r9
	andq	$-16, %r9
	movq	%rsi, %rax
	andq	$-4, %rax
	movq	%rax, -120(%rsp)                # 8-byte Spill
	leaq	(,%rdi,8), %r11
	movq	%rdi, %rax
	shlq	$4, %rax
	movq	-96(%rsp), %rdx                 # 8-byte Reload
	leaq	(%rdx,%rax), %rcx
	addq	$104, %rcx
	movq	%rcx, 8(%rsp)                   # 8-byte Spill
	movq	-88(%rsp), %rcx                 # 8-byte Reload
	leaq	104(%rcx,%rdi,8), %r8
	movq	%r8, (%rsp)                     # 8-byte Spill
	leaq	112(%rdx,%rdi,8), %r8
	movq	%r8, -8(%rsp)                   # 8-byte Spill
	leaq	8(%rdx,%rax), %r8
	movq	%r8, -16(%rsp)                  # 8-byte Spill
	leaq	8(%rcx,%rdi,8), %r8
	movq	%r8, -24(%rsp)                  # 8-byte Spill
	leaq	(%rdx,%rdi,8), %r8
	movq	%r8, -32(%rsp)                  # 8-byte Spill
	leaq	104(%rcx,%rax), %r8
	movq	%r8, -40(%rsp)                  # 8-byte Spill
	leaq	104(%rdx,%rdi,8), %r8
	movq	%r8, -48(%rsp)                  # 8-byte Spill
	leaq	112(%rcx,%rdi,8), %r8
	movq	%r8, -56(%rsp)                  # 8-byte Spill
	leaq	8(%rcx,%rax), %rax
	movq	%rax, -64(%rsp)                 # 8-byte Spill
	leaq	8(%rdx,%rdi,8), %rax
	movq	%rax, -72(%rsp)                 # 8-byte Spill
	leaq	(%rcx,%rdi,8), %rax
	movq	%rax, -80(%rsp)                 # 8-byte Spill
	vmovsd	.LCPI0_0(%rip), %xmm0           # xmm0 = [2.5E-1,0.0E+0]
	vbroadcastsd	.LCPI0_0(%rip), %ymm1   # ymm1 = [2.5E-1,2.5E-1,2.5E-1,2.5E-1]
	xorl	%ecx, %ecx
	movq	%rsi, -128(%rsp)                # 8-byte Spill
	jmp	.LBB0_3
	.p2align	4
.LBB0_33:                               #   in Loop: Header=BB0_3 Depth=1
	movq	24(%rsp), %rcx                  # 8-byte Reload
	incq	%rcx
	cmpq	16(%rsp), %rcx                  # 8-byte Folded Reload
	je	.LBB0_34
.LBB0_3:                                # =>This Loop Header: Depth=1
                                        #     Child Loop BB0_4 Depth 2
                                        #       Child Loop BB0_9 Depth 3
                                        #       Child Loop BB0_13 Depth 3
                                        #       Child Loop BB0_16 Depth 3
                                        #     Child Loop BB0_19 Depth 2
                                        #       Child Loop BB0_24 Depth 3
                                        #       Child Loop BB0_28 Depth 3
                                        #       Child Loop BB0_31 Depth 3
	movq	%rcx, 24(%rsp)                  # 8-byte Spill
	movl	$1, %eax
	movq	-32(%rsp), %rbx                 # 8-byte Reload
	movq	-24(%rsp), %r14                 # 8-byte Reload
	movq	-16(%rsp), %r15                 # 8-byte Reload
	movq	-8(%rsp), %r12                  # 8-byte Reload
	movq	(%rsp), %r13                    # 8-byte Reload
	movq	8(%rsp), %rdi                   # 8-byte Reload
	movq	-96(%rsp), %rdx                 # 8-byte Reload
	jmp	.LBB0_4
	.p2align	4
.LBB0_17:                               #   in Loop: Header=BB0_4 Depth=2
	addq	%r11, %rdx
	addq	%r11, %rdi
	addq	%r11, %r13
	addq	%r11, %r12
	addq	%r11, %r15
	addq	%r11, %r14
	addq	%r11, %rbx
	movq	-104(%rsp), %rax                # 8-byte Reload
	cmpq	-112(%rsp), %rax                # 8-byte Folded Reload
	leaq	1(%rax), %rax
	movq	-128(%rsp), %rsi                # 8-byte Reload
	je	.LBB0_18
.LBB0_4:                                #   Parent Loop BB0_3 Depth=1
                                        # =>  This Loop Header: Depth=2
                                        #       Child Loop BB0_9 Depth 3
                                        #       Child Loop BB0_13 Depth 3
                                        #       Child Loop BB0_16 Depth 3
	movq	%rax, -104(%rsp)                # 8-byte Spill
	cmpq	$4, %rsi
	jae	.LBB0_6
# %bb.5:                                #   in Loop: Header=BB0_4 Depth=2
	xorl	%eax, %eax
	jmp	.LBB0_15
	.p2align	4
.LBB0_6:                                #   in Loop: Header=BB0_4 Depth=2
	cmpq	$16, %rsi
	jae	.LBB0_8
# %bb.7:                                #   in Loop: Header=BB0_4 Depth=2
	xorl	%r8d, %r8d
	jmp	.LBB0_12
	.p2align	4
.LBB0_8:                                #   in Loop: Header=BB0_4 Depth=2
	xorl	%ecx, %ecx
	.p2align	4
.LBB0_9:                                #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_4 Depth=2
                                        # =>    This Inner Loop Header: Depth=3
	vmovupd	-112(%r12,%rcx,8), %ymm2
	vmovupd	-80(%r12,%rcx,8), %ymm3
	vmovupd	-48(%r12,%rcx,8), %ymm4
	vmovupd	-16(%r12,%rcx,8), %ymm5
	vaddpd	-96(%r12,%rcx,8), %ymm2, %ymm2
	vaddpd	-64(%r12,%rcx,8), %ymm3, %ymm3
	vaddpd	-32(%r12,%rcx,8), %ymm4, %ymm4
	vaddpd	(%r12,%rcx,8), %ymm5, %ymm5
	vaddpd	8(%rdx,%rcx,8), %ymm2, %ymm2
	vaddpd	40(%rdx,%rcx,8), %ymm3, %ymm3
	vaddpd	72(%rdx,%rcx,8), %ymm4, %ymm4
	vaddpd	104(%rdx,%rcx,8), %ymm5, %ymm5
	vaddpd	-96(%rdi,%rcx,8), %ymm2, %ymm2
	vaddpd	-64(%rdi,%rcx,8), %ymm3, %ymm3
	vaddpd	-32(%rdi,%rcx,8), %ymm4, %ymm4
	vaddpd	(%rdi,%rcx,8), %ymm5, %ymm5
	vmulpd	%ymm1, %ymm2, %ymm2
	vmulpd	%ymm1, %ymm3, %ymm3
	vmulpd	%ymm1, %ymm4, %ymm4
	vmulpd	%ymm1, %ymm5, %ymm5
	vmovupd	%ymm2, -96(%r13,%rcx,8)
	vmovupd	%ymm3, -64(%r13,%rcx,8)
	vmovupd	%ymm4, -32(%r13,%rcx,8)
	vmovupd	%ymm5, (%r13,%rcx,8)
	addq	$16, %rcx
	cmpq	%rcx, %r9
	jne	.LBB0_9
# %bb.10:                               #   in Loop: Header=BB0_4 Depth=2
	cmpq	%r9, %rsi
	je	.LBB0_17
# %bb.11:                               #   in Loop: Header=BB0_4 Depth=2
	movq	%r9, %r8
	movq	%r9, %rax
	testb	$12, -128(%rsp)                 # 1-byte Folded Reload
	je	.LBB0_15
.LBB0_12:                               #   in Loop: Header=BB0_4 Depth=2
	leaq	(%rdx,%r8,8), %rcx
	leaq	(%r15,%r8,8), %rbp
	leaq	(%r14,%r8,8), %r10
	movq	-120(%rsp), %rsi                # 8-byte Reload
	subq	%r8, %rsi
	leaq	(%rbx,%r8,8), %rax
	xorl	%r8d, %r8d
	.p2align	4
.LBB0_13:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_4 Depth=2
                                        # =>    This Inner Loop Header: Depth=3
	vmovupd	(%rax,%r8,8), %ymm2
	vaddpd	16(%rax,%r8,8), %ymm2, %ymm2
	vaddpd	8(%rcx,%r8,8), %ymm2, %ymm2
	vaddpd	(%rbp,%r8,8), %ymm2, %ymm2
	vmulpd	%ymm1, %ymm2, %ymm2
	vmovupd	%ymm2, (%r10,%r8,8)
	addq	$4, %r8
	cmpq	%r8, %rsi
	jne	.LBB0_13
# %bb.14:                               #   in Loop: Header=BB0_4 Depth=2
	movq	-120(%rsp), %rcx                # 8-byte Reload
	movq	%rcx, %rax
	cmpq	%rcx, -128(%rsp)                # 8-byte Folded Reload
	je	.LBB0_17
.LBB0_15:                               #   in Loop: Header=BB0_4 Depth=2
	movq	-128(%rsp), %rcx                # 8-byte Reload
	subq	%rax, %rcx
	leaq	(%rdx,%rax,8), %r10
	leaq	(%rbx,%rax,8), %rsi
	leaq	(%r14,%rax,8), %rbp
	leaq	(%r15,%rax,8), %rax
	xorl	%r8d, %r8d
	.p2align	4
.LBB0_16:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_4 Depth=2
                                        # =>    This Inner Loop Header: Depth=3
	vmovsd	(%rsi,%r8,8), %xmm2             # xmm2 = mem[0],zero
	vaddsd	16(%rsi,%r8,8), %xmm2, %xmm2
	vaddsd	8(%r10,%r8,8), %xmm2, %xmm2
	vaddsd	(%rax,%r8,8), %xmm2, %xmm2
	vmulsd	%xmm0, %xmm2, %xmm2
	vmovsd	%xmm2, (%rbp,%r8,8)
	incq	%r8
	cmpq	%r8, %rcx
	jne	.LBB0_16
	jmp	.LBB0_17
	.p2align	4
.LBB0_18:                               #   in Loop: Header=BB0_3 Depth=1
	movl	$1, %eax
	movq	-80(%rsp), %rbx                 # 8-byte Reload
	movq	-72(%rsp), %r14                 # 8-byte Reload
	movq	-64(%rsp), %r15                 # 8-byte Reload
	movq	-56(%rsp), %r12                 # 8-byte Reload
	movq	-48(%rsp), %r13                 # 8-byte Reload
	movq	-40(%rsp), %rdi                 # 8-byte Reload
	movq	-88(%rsp), %rdx                 # 8-byte Reload
	jmp	.LBB0_19
	.p2align	4
.LBB0_32:                               #   in Loop: Header=BB0_19 Depth=2
	addq	%r11, %rdx
	addq	%r11, %rdi
	addq	%r11, %r13
	addq	%r11, %r12
	addq	%r11, %r15
	addq	%r11, %r14
	addq	%r11, %rbx
	movq	-104(%rsp), %rax                # 8-byte Reload
	cmpq	-112(%rsp), %rax                # 8-byte Folded Reload
	leaq	1(%rax), %rax
	movq	-128(%rsp), %rsi                # 8-byte Reload
	je	.LBB0_33
.LBB0_19:                               #   Parent Loop BB0_3 Depth=1
                                        # =>  This Loop Header: Depth=2
                                        #       Child Loop BB0_24 Depth 3
                                        #       Child Loop BB0_28 Depth 3
                                        #       Child Loop BB0_31 Depth 3
	movq	%rax, -104(%rsp)                # 8-byte Spill
	cmpq	$4, %rsi
	jae	.LBB0_21
# %bb.20:                               #   in Loop: Header=BB0_19 Depth=2
	xorl	%eax, %eax
	jmp	.LBB0_30
	.p2align	4
.LBB0_21:                               #   in Loop: Header=BB0_19 Depth=2
	cmpq	$16, %rsi
	jae	.LBB0_23
# %bb.22:                               #   in Loop: Header=BB0_19 Depth=2
	xorl	%r8d, %r8d
	jmp	.LBB0_27
	.p2align	4
.LBB0_23:                               #   in Loop: Header=BB0_19 Depth=2
	xorl	%ecx, %ecx
	.p2align	4
.LBB0_24:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_19 Depth=2
                                        # =>    This Inner Loop Header: Depth=3
	vmovupd	-112(%r12,%rcx,8), %ymm2
	vmovupd	-80(%r12,%rcx,8), %ymm3
	vmovupd	-48(%r12,%rcx,8), %ymm4
	vmovupd	-16(%r12,%rcx,8), %ymm5
	vaddpd	-96(%r12,%rcx,8), %ymm2, %ymm2
	vaddpd	-64(%r12,%rcx,8), %ymm3, %ymm3
	vaddpd	-32(%r12,%rcx,8), %ymm4, %ymm4
	vaddpd	(%r12,%rcx,8), %ymm5, %ymm5
	vaddpd	8(%rdx,%rcx,8), %ymm2, %ymm2
	vaddpd	40(%rdx,%rcx,8), %ymm3, %ymm3
	vaddpd	72(%rdx,%rcx,8), %ymm4, %ymm4
	vaddpd	104(%rdx,%rcx,8), %ymm5, %ymm5
	vaddpd	-96(%rdi,%rcx,8), %ymm2, %ymm2
	vaddpd	-64(%rdi,%rcx,8), %ymm3, %ymm3
	vaddpd	-32(%rdi,%rcx,8), %ymm4, %ymm4
	vaddpd	(%rdi,%rcx,8), %ymm5, %ymm5
	vmulpd	%ymm1, %ymm2, %ymm2
	vmulpd	%ymm1, %ymm3, %ymm3
	vmulpd	%ymm1, %ymm4, %ymm4
	vmulpd	%ymm1, %ymm5, %ymm5
	vmovupd	%ymm2, -96(%r13,%rcx,8)
	vmovupd	%ymm3, -64(%r13,%rcx,8)
	vmovupd	%ymm4, -32(%r13,%rcx,8)
	vmovupd	%ymm5, (%r13,%rcx,8)
	addq	$16, %rcx
	cmpq	%rcx, %r9
	jne	.LBB0_24
# %bb.25:                               #   in Loop: Header=BB0_19 Depth=2
	cmpq	%r9, %rsi
	je	.LBB0_32
# %bb.26:                               #   in Loop: Header=BB0_19 Depth=2
	movq	%r9, %r8
	movq	%r9, %rax
	testb	$12, -128(%rsp)                 # 1-byte Folded Reload
	je	.LBB0_30
.LBB0_27:                               #   in Loop: Header=BB0_19 Depth=2
	leaq	(%rdx,%r8,8), %rcx
	leaq	(%r15,%r8,8), %rbp
	leaq	(%r14,%r8,8), %r10
	movq	-120(%rsp), %rsi                # 8-byte Reload
	subq	%r8, %rsi
	leaq	(%rbx,%r8,8), %rax
	xorl	%r8d, %r8d
	.p2align	4
.LBB0_28:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_19 Depth=2
                                        # =>    This Inner Loop Header: Depth=3
	vmovupd	(%rax,%r8,8), %ymm2
	vaddpd	16(%rax,%r8,8), %ymm2, %ymm2
	vaddpd	8(%rcx,%r8,8), %ymm2, %ymm2
	vaddpd	(%rbp,%r8,8), %ymm2, %ymm2
	vmulpd	%ymm1, %ymm2, %ymm2
	vmovupd	%ymm2, (%r10,%r8,8)
	addq	$4, %r8
	cmpq	%r8, %rsi
	jne	.LBB0_28
# %bb.29:                               #   in Loop: Header=BB0_19 Depth=2
	movq	-120(%rsp), %rcx                # 8-byte Reload
	movq	%rcx, %rax
	cmpq	%rcx, -128(%rsp)                # 8-byte Folded Reload
	je	.LBB0_32
.LBB0_30:                               #   in Loop: Header=BB0_19 Depth=2
	movq	-128(%rsp), %rcx                # 8-byte Reload
	subq	%rax, %rcx
	leaq	(%rdx,%rax,8), %r10
	leaq	(%rbx,%rax,8), %rsi
	leaq	(%r14,%rax,8), %rbp
	leaq	(%r15,%rax,8), %rax
	xorl	%r8d, %r8d
	.p2align	4
.LBB0_31:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_19 Depth=2
                                        # =>    This Inner Loop Header: Depth=3
	vmovsd	(%rsi,%r8,8), %xmm2             # xmm2 = mem[0],zero
	vaddsd	16(%rsi,%r8,8), %xmm2, %xmm2
	vaddsd	8(%r10,%r8,8), %xmm2, %xmm2
	vaddsd	(%rax,%r8,8), %xmm2, %xmm2
	vmulsd	%xmm0, %xmm2, %xmm2
	vmovsd	%xmm2, (%rbp,%r8,8)
	incq	%r8
	cmpq	%r8, %rcx
	jne	.LBB0_31
	jmp	.LBB0_32
.Lfunc_end0:
	.size	k_stencil, .Lfunc_end0-k_stencil
                                        # -- End function
	.section	".note.GNU-stack","",@progbits
