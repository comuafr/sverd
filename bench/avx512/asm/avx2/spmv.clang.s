	.att_syntax
	.file	"expert.cpp"
	.section	.rodata.cst8,"aM",@progbits,8
	.p2align	3, 0x0                          # -- Begin function k_spmv
.LCPI0_0:
	.quad	0x8000000000000000              # double -0
	.section	.rodata.cst32,"aM",@progbits,32
	.p2align	5, 0x0
.LCPI0_1:
	.quad	0x0000000000000000              # double 0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
.LCPI0_2:
	.zero	8
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.text
	.globl	k_spmv
	.p2align	4
	.type	k_spmv,@function
k_spmv:                                 # @k_spmv
# %bb.0:
	testq	%rdi, %rdi
	jle	.LBB0_19
# %bb.1:
	pushq	%rbp
	pushq	%r15
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%rbx
	movl	(%rsi), %eax
	xorl	%r11d, %r11d
	vxorpd	%xmm0, %xmm0, %xmm0
	vbroadcastsd	.LCPI0_0(%rip), %ymm1   # ymm1 = [-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	vbroadcastsd	.LCPI0_0(%rip), %ymm2   # ymm2 = [-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	vmovapd	.LCPI0_1(%rip), %ymm3           # ymm3 = [0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	movq	%r9, -8(%rsp)                   # 8-byte Spill
	movq	%rsi, -16(%rsp)                 # 8-byte Spill
	movq	%rdi, -24(%rsp)                 # 8-byte Spill
	jmp	.LBB0_2
	.p2align	4
.LBB0_16:                               #   in Loop: Header=BB0_2 Depth=1
	vaddsd	%xmm0, %xmm4, %xmm4
.LBB0_17:                               #   in Loop: Header=BB0_2 Depth=1
	vmovsd	%xmm4, (%r9,%r11,8)
	incq	%r11
	movl	%ebx, %eax
	cmpq	%rdi, %r11
	je	.LBB0_18
.LBB0_2:                                # =>This Loop Header: Depth=1
                                        #     Child Loop BB0_8 Depth 2
                                        #     Child Loop BB0_12 Depth 2
                                        #     Child Loop BB0_15 Depth 2
	movl	4(%rsi,%r11,4), %ebx
	vxorpd	%xmm4, %xmm4, %xmm4
	cmpl	%ebx, %eax
	jge	.LBB0_17
# %bb.3:                                #   in Loop: Header=BB0_2 Depth=1
	movslq	%eax, %r15
	movslq	%ebx, %r14
	movq	%r14, %r13
	subq	%r15, %r13
	cmpq	$4, %r13
	jae	.LBB0_5
# %bb.4:                                #   in Loop: Header=BB0_2 Depth=1
	vxorpd	%xmm4, %xmm4, %xmm4
	xorl	%r12d, %r12d
	jmp	.LBB0_14
	.p2align	4
.LBB0_5:                                #   in Loop: Header=BB0_2 Depth=1
	cmpq	$16, %r13
	movq	%r15, -32(%rsp)                 # 8-byte Spill
	jae	.LBB0_7
# %bb.6:                                #   in Loop: Header=BB0_2 Depth=1
	vxorpd	%xmm4, %xmm4, %xmm4
	xorl	%r12d, %r12d
	jmp	.LBB0_11
.LBB0_7:                                #   in Loop: Header=BB0_2 Depth=1
	movq	%r13, %r12
	andq	$-16, %r12
	leaq	60(%rdx), %rax
	leaq	(%rax,%r15,4), %rbp
	leaq	96(%rcx), %rax
	leaq	(%rax,%r15,8), %rax
	xorl	%r10d, %r10d
	vmovapd	%ymm3, %ymm4
	vmovapd	%ymm2, %ymm5
	vmovapd	%ymm2, %ymm6
	vmovapd	%ymm2, %ymm7
	.p2align	4
.LBB0_8:                                #   Parent Loop BB0_2 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	movslq	-52(%rbp,%r10,4), %r15
	vmovsd	(%r8,%r15,8), %xmm8             # xmm8 = mem[0],zero
	movslq	-48(%rbp,%r10,4), %r15
	vmovhpd	(%r8,%r15,8), %xmm8, %xmm8      # xmm8 = xmm8[0],mem[0]
	movslq	-60(%rbp,%r10,4), %r15
	vmovsd	(%r8,%r15,8), %xmm9             # xmm9 = mem[0],zero
	movslq	-56(%rbp,%r10,4), %r15
	vmovhpd	(%r8,%r15,8), %xmm9, %xmm9      # xmm9 = xmm9[0],mem[0]
	movslq	-36(%rbp,%r10,4), %r15
	vmovsd	(%r8,%r15,8), %xmm10            # xmm10 = mem[0],zero
	movslq	-32(%rbp,%r10,4), %r15
	vmovhpd	(%r8,%r15,8), %xmm10, %xmm10    # xmm10 = xmm10[0],mem[0]
	movslq	-44(%rbp,%r10,4), %r15
	vmovsd	(%r8,%r15,8), %xmm11            # xmm11 = mem[0],zero
	movslq	-40(%rbp,%r10,4), %r15
	vmovhpd	(%r8,%r15,8), %xmm11, %xmm11    # xmm11 = xmm11[0],mem[0]
	movslq	-20(%rbp,%r10,4), %r15
	vmovsd	(%r8,%r15,8), %xmm12            # xmm12 = mem[0],zero
	movslq	-16(%rbp,%r10,4), %r15
	vmovhpd	(%r8,%r15,8), %xmm12, %xmm12    # xmm12 = xmm12[0],mem[0]
	movslq	-28(%rbp,%r10,4), %r15
	vmovsd	(%r8,%r15,8), %xmm13            # xmm13 = mem[0],zero
	movslq	-24(%rbp,%r10,4), %r15
	vmovhpd	(%r8,%r15,8), %xmm13, %xmm13    # xmm13 = xmm13[0],mem[0]
	movslq	-4(%rbp,%r10,4), %r15
	vmovsd	(%r8,%r15,8), %xmm14            # xmm14 = mem[0],zero
	movslq	(%rbp,%r10,4), %r15
	vmovhpd	(%r8,%r15,8), %xmm14, %xmm14    # xmm14 = xmm14[0],mem[0]
	movslq	-12(%rbp,%r10,4), %r15
	vmovsd	(%r8,%r15,8), %xmm15            # xmm15 = mem[0],zero
	movslq	-8(%rbp,%r10,4), %r15
	vmovhpd	(%r8,%r15,8), %xmm15, %xmm15    # xmm15 = xmm15[0],mem[0]
	vinsertf128	$1, %xmm8, %ymm9, %ymm8
	vinsertf128	$1, %xmm10, %ymm11, %ymm9
	vinsertf128	$1, %xmm12, %ymm13, %ymm10
	vinsertf128	$1, %xmm14, %ymm15, %ymm11
	vfmadd231pd	-96(%rax,%r10,8), %ymm8, %ymm4 # ymm4 = (ymm8 * mem) + ymm4
	vfmadd231pd	-64(%rax,%r10,8), %ymm9, %ymm5 # ymm5 = (ymm9 * mem) + ymm5
	vfmadd231pd	-32(%rax,%r10,8), %ymm10, %ymm6 # ymm6 = (ymm10 * mem) + ymm6
	vfmadd231pd	(%rax,%r10,8), %ymm11, %ymm7 # ymm7 = (ymm11 * mem) + ymm7
	addq	$16, %r10
	cmpq	%r10, %r12
	jne	.LBB0_8
# %bb.9:                                #   in Loop: Header=BB0_2 Depth=1
	vaddpd	%ymm4, %ymm5, %ymm4
	vaddpd	%ymm4, %ymm6, %ymm4
	vaddpd	%ymm4, %ymm7, %ymm4
	vshufpd	$1, %xmm4, %xmm4, %xmm5         # xmm5 = xmm4[1,0]
	vaddsd	%xmm5, %xmm4, %xmm5
	vextractf128	$1, %ymm4, %xmm4
	vaddsd	%xmm4, %xmm5, %xmm5
	vshufpd	$1, %xmm4, %xmm4, %xmm4         # xmm4 = xmm4[1,0]
	vaddsd	%xmm4, %xmm5, %xmm4
	cmpq	%r12, %r13
	je	.LBB0_16
# %bb.10:                               #   in Loop: Header=BB0_2 Depth=1
	testb	$12, %r13b
	movq	-32(%rsp), %r15                 # 8-byte Reload
	je	.LBB0_14
.LBB0_11:                               #   in Loop: Header=BB0_2 Depth=1
	movq	%r12, %rax
	movq	%r13, %r12
	andq	$-4, %r12
	vblendpd	$14, %ymm1, %ymm4, %ymm4        # ymm4 = ymm4[0],ymm1[1,2,3]
	leaq	(%rdx,%r15,4), %r10
	leaq	(%rcx,%r15,8), %rbp
	.p2align	4
.LBB0_12:                               #   Parent Loop BB0_2 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	movslq	(%r10,%rax,4), %r15
	movslq	4(%r10,%rax,4), %r9
	movslq	8(%r10,%rax,4), %rsi
	movslq	12(%r10,%rax,4), %rdi
	vmovsd	(%r8,%rsi,8), %xmm5             # xmm5 = mem[0],zero
	vmovhpd	(%r8,%rdi,8), %xmm5, %xmm5      # xmm5 = xmm5[0],mem[0]
	vmovsd	(%r8,%r15,8), %xmm6             # xmm6 = mem[0],zero
	vmovhpd	(%r8,%r9,8), %xmm6, %xmm6       # xmm6 = xmm6[0],mem[0]
	vinsertf128	$1, %xmm5, %ymm6, %ymm5
	vfmadd231pd	(%rbp,%rax,8), %ymm5, %ymm4 # ymm4 = (ymm5 * mem) + ymm4
	addq	$4, %rax
	cmpq	%rax, %r12
	jne	.LBB0_12
# %bb.13:                               #   in Loop: Header=BB0_2 Depth=1
	vshufpd	$1, %xmm4, %xmm4, %xmm5         # xmm5 = xmm4[1,0]
	vaddsd	%xmm5, %xmm4, %xmm5
	vextractf128	$1, %ymm4, %xmm4
	vaddsd	%xmm4, %xmm5, %xmm5
	vshufpd	$1, %xmm4, %xmm4, %xmm4         # xmm4 = xmm4[1,0]
	vaddsd	%xmm4, %xmm5, %xmm4
	cmpq	%r12, %r13
	movq	-8(%rsp), %r9                   # 8-byte Reload
	movq	-16(%rsp), %rsi                 # 8-byte Reload
	movq	-24(%rsp), %rdi                 # 8-byte Reload
	movq	-32(%rsp), %r15                 # 8-byte Reload
	je	.LBB0_16
.LBB0_14:                               #   in Loop: Header=BB0_2 Depth=1
	addq	%r15, %r12
	.p2align	4
.LBB0_15:                               #   Parent Loop BB0_2 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	vmovsd	(%rcx,%r12,8), %xmm5            # xmm5 = mem[0],zero
	movslq	(%rdx,%r12,4), %rax
	vfmadd231sd	(%r8,%rax,8), %xmm5, %xmm4 # xmm4 = (xmm5 * mem) + xmm4
	incq	%r12
	cmpq	%r12, %r14
	jne	.LBB0_15
	jmp	.LBB0_16
.LBB0_18:
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%r15
	popq	%rbp
.LBB0_19:
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_spmv, .Lfunc_end0-k_spmv
                                        # -- End function
	.section	".note.GNU-stack","",@progbits
