	.att_syntax
	.file	"expert.cpp"
	.section	.rodata.cst8,"aM",@progbits,8
	.p2align	3, 0x0                          # -- Begin function k_dot
.LCPI0_0:
	.quad	0x8000000000000000              # double -0
	.section	.rodata,"a",@progbits
	.p2align	6, 0x0
.LCPI0_1:
	.quad	0x0000000000000000              # double 0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.section	.rodata.cst32,"aM",@progbits,32
	.p2align	5, 0x0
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
	movabsq	$9223372036854775776, %rcx      # imm = 0x7FFFFFFFFFFFFFE0
	cmpq	$32, %rdi
	jae	.LBB0_7
# %bb.6:
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%eax, %eax
	jmp	.LBB0_11
.LBB0_7:
	vbroadcastsd	.LCPI0_0(%rip), %zmm0   # zmm0 = [-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	vmovapd	.LCPI0_1(%rip), %zmm1           # zmm1 = [0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	movq	%rdi, %rax
	andq	%rcx, %rax
	xorl	%r8d, %r8d
	vmovapd	%zmm0, %zmm2
	vmovapd	%zmm0, %zmm3
	.p2align	4
.LBB0_8:                                # =>This Inner Loop Header: Depth=1
	vmovupd	(%rsi,%r8,8), %zmm4
	vmovupd	64(%rsi,%r8,8), %zmm5
	vmovupd	128(%rsi,%r8,8), %zmm6
	vmovupd	192(%rsi,%r8,8), %zmm7
	vfmadd231pd	(%rdx,%r8,8), %zmm4, %zmm1 # zmm1 = (zmm4 * mem) + zmm1
	vfmadd231pd	64(%rdx,%r8,8), %zmm5, %zmm0 # zmm0 = (zmm5 * mem) + zmm0
	vfmadd231pd	128(%rdx,%r8,8), %zmm6, %zmm2 # zmm2 = (zmm6 * mem) + zmm2
	vfmadd231pd	192(%rdx,%r8,8), %zmm7, %zmm3 # zmm3 = (zmm7 * mem) + zmm3
	addq	$32, %r8
	cmpq	%r8, %rax
	jne	.LBB0_8
# %bb.9:
	vaddpd	%zmm1, %zmm0, %zmm0
	vaddpd	%zmm0, %zmm2, %zmm0
	vaddpd	%zmm0, %zmm3, %zmm0
	vshufpd	$1, %xmm0, %xmm0, %xmm1         # xmm1 = xmm0[1,0]
	vextractf128	$1, %ymm0, %xmm2
	vaddsd	%xmm1, %xmm0, %xmm1
	vaddsd	%xmm2, %xmm1, %xmm1
	vshufpd	$1, %xmm2, %xmm2, %xmm2         # xmm2 = xmm2[1,0]
	vaddsd	%xmm2, %xmm1, %xmm1
	vextractf32x4	$2, %zmm0, %xmm2
	vextractf32x4	$3, %zmm0, %xmm0
	vaddsd	%xmm2, %xmm1, %xmm1
	vshufpd	$1, %xmm2, %xmm2, %xmm2         # xmm2 = xmm2[1,0]
	vaddsd	%xmm2, %xmm1, %xmm1
	vaddsd	%xmm0, %xmm1, %xmm1
	vshufpd	$1, %xmm0, %xmm0, %xmm0         # xmm0 = xmm0[1,0]
	vaddsd	%xmm0, %xmm1, %xmm0
	cmpq	%rax, %rdi
	je	.LBB0_15
# %bb.10:
	testb	$28, %dil
	je	.LBB0_4
.LBB0_11:
	vblendpd	$14, .LCPI0_2(%rip), %ymm0, %ymm0 # ymm0 = ymm0[0],mem[1,2,3]
	addq	$28, %rcx
	movq	%rax, %r8
	movq	%rcx, %rax
	andq	%rdi, %rax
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
