	.att_syntax
	.file	"expert.cpp"
	.section	.rodata.cst8,"aM",@progbits,8
	.p2align	3, 0x0                          # -- Begin function k_dot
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
	.globl	k_dot
	.p2align	4
	.type	k_dot,@function
k_dot:                                  # @k_dot
# %bb.0:
	testq	%rdi, %rdi
	jle	.LBB0_1
# %bb.2:
	cmpq	$4, %rdi
	jae	.LBB0_5
# %bb.3:
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%eax, %eax
	jmp	.LBB0_4
.LBB0_1:
	vxorps	%xmm0, %xmm0, %xmm0
	retq
.LBB0_5:
	movabsq	$9223372036854775792, %rcx      # imm = 0x7FFFFFFFFFFFFFF0
	cmpq	$16, %rdi
	jae	.LBB0_7
# %bb.6:
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%eax, %eax
	jmp	.LBB0_11
.LBB0_7:
	movq	%rdi, %rax
	andq	%rcx, %rax
	vbroadcastsd	.LCPI0_0(%rip), %ymm0   # ymm0 = [-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	vmovapd	.LCPI0_1(%rip), %ymm1           # ymm1 = [0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	xorl	%r8d, %r8d
	vmovapd	%ymm0, %ymm2
	vmovapd	%ymm0, %ymm3
	.p2align	4
.LBB0_8:                                # =>This Inner Loop Header: Depth=1
	vmovupd	(%rsi,%r8,8), %ymm4
	vmovupd	32(%rsi,%r8,8), %ymm5
	vmovupd	64(%rsi,%r8,8), %ymm6
	vmovupd	96(%rsi,%r8,8), %ymm7
	vfmadd231pd	(%rdx,%r8,8), %ymm4, %ymm1 # ymm1 = (ymm4 * mem) + ymm1
	vfmadd231pd	32(%rdx,%r8,8), %ymm5, %ymm0 # ymm0 = (ymm5 * mem) + ymm0
	vfmadd231pd	64(%rdx,%r8,8), %ymm6, %ymm2 # ymm2 = (ymm6 * mem) + ymm2
	vfmadd231pd	96(%rdx,%r8,8), %ymm7, %ymm3 # ymm3 = (ymm7 * mem) + ymm3
	addq	$16, %r8
	cmpq	%r8, %rax
	jne	.LBB0_8
# %bb.9:
	vaddpd	%ymm1, %ymm0, %ymm0
	vaddpd	%ymm0, %ymm2, %ymm0
	vaddpd	%ymm0, %ymm3, %ymm0
	vshufpd	$1, %xmm0, %xmm0, %xmm1         # xmm1 = xmm0[1,0]
	vaddsd	%xmm1, %xmm0, %xmm1
	vextractf128	$1, %ymm0, %xmm0
	vaddsd	%xmm0, %xmm1, %xmm1
	vshufpd	$1, %xmm0, %xmm0, %xmm0         # xmm0 = xmm0[1,0]
	vaddsd	%xmm0, %xmm1, %xmm0
	cmpq	%rax, %rdi
	je	.LBB0_15
# %bb.10:
	testb	$12, %dil
	je	.LBB0_4
.LBB0_11:
	movq	%rax, %r8
	addq	$12, %rcx
	movq	%rcx, %rax
	andq	%rdi, %rax
	vblendpd	$14, .LCPI0_2(%rip), %ymm0, %ymm0 # ymm0 = ymm0[0],mem[1,2,3]
	.p2align	4
.LBB0_12:                               # =>This Inner Loop Header: Depth=1
	vmovupd	(%rsi,%r8,8), %ymm1
	vfmadd231pd	(%rdx,%r8,8), %ymm1, %ymm0 # ymm0 = (ymm1 * mem) + ymm0
	addq	$4, %r8
	cmpq	%r8, %rax
	jne	.LBB0_12
# %bb.13:
	vshufpd	$1, %xmm0, %xmm0, %xmm1         # xmm1 = xmm0[1,0]
	vaddsd	%xmm1, %xmm0, %xmm1
	vextractf128	$1, %ymm0, %xmm0
	vaddsd	%xmm0, %xmm1, %xmm1
	vshufpd	$1, %xmm0, %xmm0, %xmm0         # xmm0 = xmm0[1,0]
	vaddsd	%xmm0, %xmm1, %xmm0
	jmp	.LBB0_14
.LBB0_4:
	vmovsd	(%rsi,%rax,8), %xmm1            # xmm1 = mem[0],zero
	vfmadd231sd	(%rdx,%rax,8), %xmm1, %xmm0 # xmm0 = (xmm1 * mem) + xmm0
	incq	%rax
.LBB0_14:
	cmpq	%rax, %rdi
	jne	.LBB0_4
.LBB0_15:
	vxorpd	%xmm1, %xmm1, %xmm1
	vaddsd	%xmm1, %xmm0, %xmm0
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_dot, .Lfunc_end0-k_dot
                                        # -- End function
	.section	".note.GNU-stack","",@progbits
