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
	movq	-96(%rsp), %rsi                 # 8-byte Reload
	movq	%rdi, %rcx
	shlq	$4, %rcx
	vbroadcastsd	.LCPI0_0(%rip), %ymm0   # ymm0 = [2.5E-1,2.5E-1,2.5E-1,2.5E-1]
	vbroadcastsd	.LCPI0_0(%rip), %zmm2   # zmm2 = [2.5E-1,2.5E-1,2.5E-1,2.5E-1,2.5E-1,2.5E-1,2.5E-1,2.5E-1]
	vmovsd	.LCPI0_0(%rip), %xmm1           # xmm1 = [2.5E-1,0.0E+0]
	addq	$-2, -112(%rsp)                 # 8-byte Folded Spill
	leaq	-2(%rdi), %r8
	leaq	(,%rdi,8), %r10
	movq	%r8, %rax
	andq	$-32, %rax
	movq	%r8, -128(%rsp)                 # 8-byte Spill
	leaq	200(%rsi,%rcx), %rdx
	leaq	208(%rsi,%rdi,8), %r11
	leaq	8(%rsi,%rcx), %rbx
	movq	%rdx, 8(%rsp)                   # 8-byte Spill
	movq	-88(%rsp), %rdx                 # 8-byte Reload
	movq	%r11, -8(%rsp)                  # 8-byte Spill
	movq	%rbx, -16(%rsp)                 # 8-byte Spill
	leaq	(%rsi,%rdi,8), %rbx
	movq	%rbx, -32(%rsp)                 # 8-byte Spill
	leaq	200(%rdx,%rdi,8), %r9
	leaq	8(%rdx,%rdi,8), %r11
	movq	%r9, (%rsp)                     # 8-byte Spill
	leaq	200(%rsi,%rdi,8), %r9
	leaq	8(%rsi,%rdi,8), %rsi
	movq	%r11, -24(%rsp)                 # 8-byte Spill
	leaq	200(%rdx,%rcx), %r11
	leaq	8(%rdx,%rcx), %rcx
	movq	%r9, -48(%rsp)                  # 8-byte Spill
	leaq	208(%rdx,%rdi,8), %r9
	leaq	(%rdx,%rdi,8), %rdi
	movq	%rsi, -72(%rsp)                 # 8-byte Spill
	movq	%r8, %rsi
	andq	$-4, %rsi
	xorl	%edx, %edx
	movq	%r11, -40(%rsp)                 # 8-byte Spill
	movq	%rcx, -64(%rsp)                 # 8-byte Spill
	movq	%rsi, -120(%rsp)                # 8-byte Spill
	movq	%r9, -56(%rsp)                  # 8-byte Spill
	movq	%rdi, -80(%rsp)                 # 8-byte Spill
	jmp	.LBB0_3
	.p2align	4
.LBB0_33:                               #   in Loop: Header=BB0_3 Depth=1
	movq	24(%rsp), %rdx                  # 8-byte Reload
	incq	%rdx
	cmpq	16(%rsp), %rdx                  # 8-byte Folded Reload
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
	movq	%rdx, 24(%rsp)                  # 8-byte Spill
	movq	-32(%rsp), %rbp                 # 8-byte Reload
	movq	-24(%rsp), %r11                 # 8-byte Reload
	movq	-16(%rsp), %rbx                 # 8-byte Reload
	movq	-8(%rsp), %r14                  # 8-byte Reload
	movq	(%rsp), %r15                    # 8-byte Reload
	movq	8(%rsp), %rdi                   # 8-byte Reload
	movq	-96(%rsp), %rdx                 # 8-byte Reload
	movl	$1, %ecx
	jmp	.LBB0_4
	.p2align	4
.LBB0_17:                               #   in Loop: Header=BB0_4 Depth=2
	movq	-104(%rsp), %rcx                # 8-byte Reload
	movq	-128(%rsp), %r8                 # 8-byte Reload
	addq	%r10, %rdx
	addq	%r10, %rdi
	addq	%r10, %r15
	addq	%r10, %r14
	addq	%r10, %rbx
	addq	%r10, %r11
	addq	%r10, %rbp
	cmpq	-112(%rsp), %rcx                # 8-byte Folded Reload
	leaq	1(%rcx), %rcx
	je	.LBB0_18
.LBB0_4:                                #   Parent Loop BB0_3 Depth=1
                                        # =>  This Loop Header: Depth=2
                                        #       Child Loop BB0_9 Depth 3
                                        #       Child Loop BB0_13 Depth 3
                                        #       Child Loop BB0_16 Depth 3
	movq	%rcx, -104(%rsp)                # 8-byte Spill
	cmpq	$4, %r8
	jae	.LBB0_6
# %bb.5:                                #   in Loop: Header=BB0_4 Depth=2
	xorl	%r9d, %r9d
	jmp	.LBB0_15
	.p2align	4
.LBB0_6:                                #   in Loop: Header=BB0_4 Depth=2
	cmpq	$32, %r8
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
	vmovupd	-208(%r14,%rcx,8), %zmm3
	vmovupd	-144(%r14,%rcx,8), %zmm4
	vmovupd	-80(%r14,%rcx,8), %zmm5
	vmovupd	-16(%r14,%rcx,8), %zmm6
	vaddpd	-192(%r14,%rcx,8), %zmm3, %zmm3
	vaddpd	-128(%r14,%rcx,8), %zmm4, %zmm4
	vaddpd	-64(%r14,%rcx,8), %zmm5, %zmm5
	vaddpd	(%r14,%rcx,8), %zmm6, %zmm6
	vaddpd	8(%rdx,%rcx,8), %zmm3, %zmm3
	vaddpd	72(%rdx,%rcx,8), %zmm4, %zmm4
	vaddpd	136(%rdx,%rcx,8), %zmm5, %zmm5
	vaddpd	200(%rdx,%rcx,8), %zmm6, %zmm6
	vaddpd	-192(%rdi,%rcx,8), %zmm3, %zmm3
	vaddpd	-128(%rdi,%rcx,8), %zmm4, %zmm4
	vaddpd	-64(%rdi,%rcx,8), %zmm5, %zmm5
	vaddpd	(%rdi,%rcx,8), %zmm6, %zmm6
	vmulpd	%zmm2, %zmm3, %zmm3
	vmulpd	%zmm2, %zmm4, %zmm4
	vmulpd	%zmm2, %zmm5, %zmm5
	vmulpd	%zmm2, %zmm6, %zmm6
	vmovupd	%zmm3, -192(%r15,%rcx,8)
	vmovupd	%zmm4, -128(%r15,%rcx,8)
	vmovupd	%zmm5, -64(%r15,%rcx,8)
	vmovupd	%zmm6, (%r15,%rcx,8)
	addq	$32, %rcx
	cmpq	%rcx, %rax
	jne	.LBB0_9
# %bb.10:                               #   in Loop: Header=BB0_4 Depth=2
	cmpq	%rax, %r8
	je	.LBB0_17
# %bb.11:                               #   in Loop: Header=BB0_4 Depth=2
	testb	$28, -128(%rsp)                 # 1-byte Folded Reload
	movq	%rax, %r8
	movq	%rax, %r9
	je	.LBB0_15
.LBB0_12:                               #   in Loop: Header=BB0_4 Depth=2
	movq	-120(%rsp), %rsi                # 8-byte Reload
	leaq	(%rdx,%r8,8), %rcx
	leaq	(%rbx,%r8,8), %r13
	leaq	(%r11,%r8,8), %r12
	leaq	(%rbp,%r8,8), %r9
	subq	%r8, %rsi
	xorl	%r8d, %r8d
	.p2align	4
.LBB0_13:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_4 Depth=2
                                        # =>    This Inner Loop Header: Depth=3
	vmovupd	(%r9,%r8,8), %ymm3
	vaddpd	16(%r9,%r8,8), %ymm3, %ymm3
	vaddpd	8(%rcx,%r8,8), %ymm3, %ymm3
	vaddpd	(%r13,%r8,8), %ymm3, %ymm3
	vmulpd	%ymm0, %ymm3, %ymm3
	vmovupd	%ymm3, (%r12,%r8,8)
	addq	$4, %r8
	cmpq	%r8, %rsi
	jne	.LBB0_13
# %bb.14:                               #   in Loop: Header=BB0_4 Depth=2
	movq	-120(%rsp), %rcx                # 8-byte Reload
	movq	%rcx, %r9
	cmpq	%rcx, -128(%rsp)                # 8-byte Folded Reload
	je	.LBB0_17
.LBB0_15:                               #   in Loop: Header=BB0_4 Depth=2
	movq	-128(%rsp), %rcx                # 8-byte Reload
	leaq	(%rdx,%r9,8), %r13
	leaq	(%rbp,%r9,8), %r12
	leaq	(%r11,%r9,8), %rsi
	xorl	%r8d, %r8d
	subq	%r9, %rcx
	leaq	(%rbx,%r9,8), %r9
	.p2align	4
.LBB0_16:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_4 Depth=2
                                        # =>    This Inner Loop Header: Depth=3
	vmovsd	(%r12,%r8,8), %xmm3             # xmm3 = mem[0],zero
	vaddsd	16(%r12,%r8,8), %xmm3, %xmm3
	vaddsd	8(%r13,%r8,8), %xmm3, %xmm3
	vaddsd	(%r9,%r8,8), %xmm3, %xmm3
	vmulsd	%xmm1, %xmm3, %xmm3
	vmovsd	%xmm3, (%rsi,%r8,8)
	incq	%r8
	cmpq	%r8, %rcx
	jne	.LBB0_16
	jmp	.LBB0_17
	.p2align	4
.LBB0_18:                               #   in Loop: Header=BB0_3 Depth=1
	movq	-80(%rsp), %rbp                 # 8-byte Reload
	movq	-72(%rsp), %r11                 # 8-byte Reload
	movq	-64(%rsp), %rbx                 # 8-byte Reload
	movq	-56(%rsp), %r14                 # 8-byte Reload
	movq	-48(%rsp), %r15                 # 8-byte Reload
	movq	-40(%rsp), %rdi                 # 8-byte Reload
	movq	-88(%rsp), %rdx                 # 8-byte Reload
	movl	$1, %ecx
	jmp	.LBB0_19
	.p2align	4
.LBB0_32:                               #   in Loop: Header=BB0_19 Depth=2
	movq	-104(%rsp), %rcx                # 8-byte Reload
	movq	-128(%rsp), %r8                 # 8-byte Reload
	addq	%r10, %rdx
	addq	%r10, %rdi
	addq	%r10, %r15
	addq	%r10, %r14
	addq	%r10, %rbx
	addq	%r10, %r11
	addq	%r10, %rbp
	cmpq	-112(%rsp), %rcx                # 8-byte Folded Reload
	leaq	1(%rcx), %rcx
	je	.LBB0_33
.LBB0_19:                               #   Parent Loop BB0_3 Depth=1
                                        # =>  This Loop Header: Depth=2
                                        #       Child Loop BB0_24 Depth 3
                                        #       Child Loop BB0_28 Depth 3
                                        #       Child Loop BB0_31 Depth 3
	movq	%rcx, -104(%rsp)                # 8-byte Spill
	cmpq	$4, %r8
	jae	.LBB0_21
# %bb.20:                               #   in Loop: Header=BB0_19 Depth=2
	xorl	%r9d, %r9d
	jmp	.LBB0_30
	.p2align	4
.LBB0_21:                               #   in Loop: Header=BB0_19 Depth=2
	cmpq	$32, %r8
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
	vmovupd	-208(%r14,%rcx,8), %zmm3
	vmovupd	-144(%r14,%rcx,8), %zmm4
	vmovupd	-80(%r14,%rcx,8), %zmm5
	vmovupd	-16(%r14,%rcx,8), %zmm6
	vaddpd	-192(%r14,%rcx,8), %zmm3, %zmm3
	vaddpd	-128(%r14,%rcx,8), %zmm4, %zmm4
	vaddpd	-64(%r14,%rcx,8), %zmm5, %zmm5
	vaddpd	(%r14,%rcx,8), %zmm6, %zmm6
	vaddpd	8(%rdx,%rcx,8), %zmm3, %zmm3
	vaddpd	72(%rdx,%rcx,8), %zmm4, %zmm4
	vaddpd	136(%rdx,%rcx,8), %zmm5, %zmm5
	vaddpd	200(%rdx,%rcx,8), %zmm6, %zmm6
	vaddpd	-192(%rdi,%rcx,8), %zmm3, %zmm3
	vaddpd	-128(%rdi,%rcx,8), %zmm4, %zmm4
	vaddpd	-64(%rdi,%rcx,8), %zmm5, %zmm5
	vaddpd	(%rdi,%rcx,8), %zmm6, %zmm6
	vmulpd	%zmm2, %zmm3, %zmm3
	vmulpd	%zmm2, %zmm4, %zmm4
	vmulpd	%zmm2, %zmm5, %zmm5
	vmulpd	%zmm2, %zmm6, %zmm6
	vmovupd	%zmm3, -192(%r15,%rcx,8)
	vmovupd	%zmm4, -128(%r15,%rcx,8)
	vmovupd	%zmm5, -64(%r15,%rcx,8)
	vmovupd	%zmm6, (%r15,%rcx,8)
	addq	$32, %rcx
	cmpq	%rcx, %rax
	jne	.LBB0_24
# %bb.25:                               #   in Loop: Header=BB0_19 Depth=2
	cmpq	%rax, %r8
	je	.LBB0_32
# %bb.26:                               #   in Loop: Header=BB0_19 Depth=2
	testb	$28, -128(%rsp)                 # 1-byte Folded Reload
	movq	%rax, %r8
	movq	%rax, %r9
	je	.LBB0_30
.LBB0_27:                               #   in Loop: Header=BB0_19 Depth=2
	movq	-120(%rsp), %rsi                # 8-byte Reload
	leaq	(%rdx,%r8,8), %rcx
	leaq	(%rbx,%r8,8), %r13
	leaq	(%r11,%r8,8), %r12
	leaq	(%rbp,%r8,8), %r9
	subq	%r8, %rsi
	xorl	%r8d, %r8d
	.p2align	4
.LBB0_28:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_19 Depth=2
                                        # =>    This Inner Loop Header: Depth=3
	vmovupd	(%r9,%r8,8), %ymm3
	vaddpd	16(%r9,%r8,8), %ymm3, %ymm3
	vaddpd	8(%rcx,%r8,8), %ymm3, %ymm3
	vaddpd	(%r13,%r8,8), %ymm3, %ymm3
	vmulpd	%ymm0, %ymm3, %ymm3
	vmovupd	%ymm3, (%r12,%r8,8)
	addq	$4, %r8
	cmpq	%r8, %rsi
	jne	.LBB0_28
# %bb.29:                               #   in Loop: Header=BB0_19 Depth=2
	movq	-120(%rsp), %rcx                # 8-byte Reload
	movq	%rcx, %r9
	cmpq	%rcx, -128(%rsp)                # 8-byte Folded Reload
	je	.LBB0_32
.LBB0_30:                               #   in Loop: Header=BB0_19 Depth=2
	movq	-128(%rsp), %rcx                # 8-byte Reload
	leaq	(%rdx,%r9,8), %r13
	leaq	(%rbp,%r9,8), %r12
	leaq	(%r11,%r9,8), %rsi
	xorl	%r8d, %r8d
	subq	%r9, %rcx
	leaq	(%rbx,%r9,8), %r9
	.p2align	4
.LBB0_31:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_19 Depth=2
                                        # =>    This Inner Loop Header: Depth=3
	vmovsd	(%r12,%r8,8), %xmm3             # xmm3 = mem[0],zero
	vaddsd	16(%r12,%r8,8), %xmm3, %xmm3
	vaddsd	8(%r13,%r8,8), %xmm3, %xmm3
	vaddsd	(%r9,%r8,8), %xmm3, %xmm3
	vmulsd	%xmm1, %xmm3, %xmm3
	vmovsd	%xmm3, (%rsi,%r8,8)
	incq	%r8
	cmpq	%r8, %rcx
	jne	.LBB0_31
	jmp	.LBB0_32
.Lfunc_end0:
	.size	k_stencil, .Lfunc_end0-k_stencil
                                        # -- End function
	.section	".note.GNU-stack","",@progbits
