	.att_syntax
	.file	"expert.cpp"
	.section	.rodata.cst8,"aM",@progbits,8
	.p2align	3, 0x0                          # -- Begin function k_expsum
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
	.globl	k_expsum
	.p2align	4
	.type	k_expsum,@function
k_expsum:                               # @k_expsum
# %bb.0:
	testq	%rdi, %rdi
	jle	.LBB0_1
# %bb.3:
	pushq	%r15
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%rbx
	subq	$256, %rsp                      # imm = 0x100
	movq	%rsi, %rbx
	movq	%rdi, %r14
	cmpq	$4, %rdi
	jae	.LBB0_6
# %bb.4:
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%r15d, %r15d
	jmp	.LBB0_5
.LBB0_1:
	vxorps	%xmm0, %xmm0, %xmm0
                                        # kill: def $xmm0 killed $xmm0 killed $ymm0
	vzeroupper
	retq
.LBB0_6:
	movabsq	$9223372036854775792, %r12      # imm = 0x7FFFFFFFFFFFFFF0
	cmpq	$16, %r14
	jae	.LBB0_8
# %bb.7:
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%r15d, %r15d
	jmp	.LBB0_12
.LBB0_8:
	movq	%r14, %r15
	andq	%r12, %r15
	vbroadcastsd	.LCPI0_0(%rip), %ymm1   # ymm1 = [-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	vmovapd	.LCPI0_1(%rip), %ymm2           # ymm2 = [0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	xorl	%r13d, %r13d
	vmovapd	%ymm1, %ymm3
	vmovapd	%ymm1, %ymm4
	.p2align	4
.LBB0_9:                                # =>This Inner Loop Header: Depth=1
	vmovupd	%ymm4, 160(%rsp)                # 32-byte Spill
	vmovupd	%ymm3, 192(%rsp)                # 32-byte Spill
	vmovupd	%ymm2, 224(%rsp)                # 32-byte Spill
	vmovupd	%ymm1, (%rsp)                   # 32-byte Spill
	vmovups	(%rbx,%r13,8), %ymm0
	vmovups	32(%rbx,%r13,8), %ymm1
	vmovups	%ymm1, 32(%rsp)                 # 32-byte Spill
	vmovups	64(%rbx,%r13,8), %ymm1
	vmovups	%ymm1, 64(%rsp)                 # 32-byte Spill
	vmovups	96(%rbx,%r13,8), %ymm1
	vmovups	%ymm1, 128(%rsp)                # 32-byte Spill
	callq	_ZGVdN4v_exp@PLT
	vmovups	%ymm0, 96(%rsp)                 # 32-byte Spill
	vmovups	32(%rsp), %ymm0                 # 32-byte Reload
	callq	_ZGVdN4v_exp@PLT
	vmovups	%ymm0, 32(%rsp)                 # 32-byte Spill
	vmovups	64(%rsp), %ymm0                 # 32-byte Reload
	callq	_ZGVdN4v_exp@PLT
	vmovups	%ymm0, 64(%rsp)                 # 32-byte Spill
	vmovupd	128(%rsp), %ymm0                # 32-byte Reload
	callq	_ZGVdN4v_exp@PLT
	vmovupd	160(%rsp), %ymm4                # 32-byte Reload
	vmovupd	192(%rsp), %ymm3                # 32-byte Reload
	vmovupd	224(%rsp), %ymm2                # 32-byte Reload
	vmovupd	(%rsp), %ymm1                   # 32-byte Reload
	vaddpd	96(%rsp), %ymm2, %ymm2          # 32-byte Folded Reload
	vaddpd	32(%rsp), %ymm1, %ymm1          # 32-byte Folded Reload
	vaddpd	64(%rsp), %ymm3, %ymm3          # 32-byte Folded Reload
	vaddpd	%ymm0, %ymm4, %ymm4
	addq	$16, %r13
	cmpq	%r13, %r15
	jne	.LBB0_9
# %bb.10:
	vaddpd	%ymm2, %ymm1, %ymm0
	vaddpd	%ymm0, %ymm3, %ymm0
	vaddpd	%ymm0, %ymm4, %ymm0
	vshufpd	$1, %xmm0, %xmm0, %xmm1         # xmm1 = xmm0[1,0]
	vaddsd	%xmm1, %xmm0, %xmm1
	vextractf128	$1, %ymm0, %xmm0
	vaddsd	%xmm0, %xmm1, %xmm1
	vshufpd	$1, %xmm0, %xmm0, %xmm0         # xmm0 = xmm0[1,0]
	vaddsd	%xmm0, %xmm1, %xmm0
	cmpq	%r15, %r14
	je	.LBB0_16
# %bb.11:
	testb	$12, %r14b
	je	.LBB0_5
.LBB0_12:
	movq	%r15, %r13
	addq	$12, %r12
	movq	%r12, %r15
	andq	%r14, %r15
	vblendpd	$14, .LCPI0_2(%rip), %ymm0, %ymm1 # ymm1 = ymm0[0],mem[1,2,3]
	.p2align	4
.LBB0_13:                               # =>This Inner Loop Header: Depth=1
	vmovupd	%ymm1, (%rsp)                   # 32-byte Spill
	vmovupd	(%rbx,%r13,8), %ymm0
	callq	_ZGVdN4v_exp@PLT
	vmovupd	(%rsp), %ymm1                   # 32-byte Reload
	vaddpd	%ymm0, %ymm1, %ymm1
	addq	$4, %r13
	cmpq	%r13, %r15
	jne	.LBB0_13
# %bb.14:
	vshufpd	$1, %xmm1, %xmm1, %xmm0         # xmm0 = xmm1[1,0]
	vaddsd	%xmm0, %xmm1, %xmm0
	vextractf128	$1, %ymm1, %xmm1
	vaddsd	%xmm1, %xmm0, %xmm0
	vshufpd	$1, %xmm1, %xmm1, %xmm1         # xmm1 = xmm1[1,0]
	vaddsd	%xmm1, %xmm0, %xmm0
	jmp	.LBB0_15
.LBB0_5:
	vmovupd	%ymm0, (%rsp)                   # 32-byte Spill
	vmovsd	(%rbx,%r15,8), %xmm0            # xmm0 = mem[0],zero
	vzeroupper
	callq	exp@PLT
	vmovupd	(%rsp), %ymm1                   # 32-byte Reload
	vaddsd	%xmm0, %xmm1, %xmm1
	vmovupd	%ymm1, (%rsp)                   # 32-byte Spill
	vmovupd	(%rsp), %ymm0                   # 32-byte Reload
	incq	%r15
.LBB0_15:
	cmpq	%r15, %r14
	jne	.LBB0_5
.LBB0_16:
	addq	$256, %rsp                      # imm = 0x100
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%r15
                                        # kill: def $xmm0 killed $xmm0 killed $ymm0
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_expsum, .Lfunc_end0-k_expsum
                                        # -- End function
	.section	".note.GNU-stack","",@progbits
