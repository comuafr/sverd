	.att_syntax
	.file	"expert.cpp"
	.section	.rodata.cst8,"aM",@progbits,8
	.p2align	3, 0x0                          # -- Begin function k_norm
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
	.globl	k_norm
	.p2align	4
	.type	k_norm,@function
k_norm:                                 # @k_norm
# %bb.0:
	testq	%rdi, %rdi
	jle	.LBB0_15
# %bb.1:
	cmpq	$4, %rdi
	jae	.LBB0_4
# %bb.2:
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%eax, %eax
	jmp	.LBB0_3
.LBB0_15:
	vxorps	%xmm0, %xmm0, %xmm0
	retq
.LBB0_4:
	movabsq	$9223372036854775776, %rcx      # imm = 0x7FFFFFFFFFFFFFE0
	cmpq	$32, %rdi
	jae	.LBB0_6
# %bb.5:
	vxorpd	%xmm0, %xmm0, %xmm0
	xorl	%eax, %eax
	jmp	.LBB0_10
.LBB0_6:
	vbroadcastsd	.LCPI0_0(%rip), %zmm0   # zmm0 = [-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	vmovapd	.LCPI0_1(%rip), %zmm1           # zmm1 = [0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	movq	%rdi, %rax
	andq	%rcx, %rax
	xorl	%edx, %edx
	vmovapd	%zmm0, %zmm2
	vmovapd	%zmm0, %zmm3
	.p2align	4
.LBB0_7:                                # =>This Inner Loop Header: Depth=1
	vmovupd	(%rsi,%rdx,8), %zmm4
	vmovupd	64(%rsi,%rdx,8), %zmm5
	vmovupd	128(%rsi,%rdx,8), %zmm6
	vmovupd	192(%rsi,%rdx,8), %zmm7
	addq	$32, %rdx
	vfmadd231pd	%zmm4, %zmm4, %zmm1     # zmm1 = (zmm4 * zmm4) + zmm1
	vfmadd231pd	%zmm5, %zmm5, %zmm0     # zmm0 = (zmm5 * zmm5) + zmm0
	vfmadd231pd	%zmm6, %zmm6, %zmm2     # zmm2 = (zmm6 * zmm6) + zmm2
	vfmadd231pd	%zmm7, %zmm7, %zmm3     # zmm3 = (zmm7 * zmm7) + zmm3
	cmpq	%rdx, %rax
	jne	.LBB0_7
# %bb.8:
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
	je	.LBB0_14
# %bb.9:
	testb	$28, %dil
	je	.LBB0_3
.LBB0_10:
	vblendpd	$14, .LCPI0_2(%rip), %ymm0, %ymm0 # ymm0 = ymm0[0],mem[1,2,3]
	addq	$28, %rcx
	movq	%rax, %rdx
	movq	%rcx, %rax
	andq	%rdi, %rax
	.p2align	4
.LBB0_11:                               # =>This Inner Loop Header: Depth=1
	vmovupd	(%rsi,%rdx,8), %ymm1
	addq	$4, %rdx
	vfmadd231pd	%ymm1, %ymm1, %ymm0     # ymm0 = (ymm1 * ymm1) + ymm0
	cmpq	%rdx, %rax
	jne	.LBB0_11
# %bb.12:
	vshufpd	$1, %xmm0, %xmm0, %xmm1         # xmm1 = xmm0[1,0]
	vaddsd	%xmm1, %xmm0, %xmm1
	vextractf128	$1, %ymm0, %xmm0
	vaddsd	%xmm0, %xmm1, %xmm1
	vshufpd	$1, %xmm0, %xmm0, %xmm0         # xmm0 = xmm0[1,0]
	vaddsd	%xmm0, %xmm1, %xmm0
	jmp	.LBB0_13
.LBB0_3:
	vmovsd	(%rsi,%rax,8), %xmm1            # xmm1 = mem[0],zero
	incq	%rax
	vfmadd231sd	%xmm1, %xmm1, %xmm0     # xmm0 = (xmm1 * xmm1) + xmm0
.LBB0_13:
	cmpq	%rax, %rdi
	jne	.LBB0_3
.LBB0_14:
	vxorpd	%xmm1, %xmm1, %xmm1
	vaddsd	%xmm1, %xmm0, %xmm0
	vsqrtsd	%xmm0, %xmm0, %xmm0
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_norm, .Lfunc_end0-k_norm
                                        # -- End function
	.section	".note.GNU-stack","",@progbits
