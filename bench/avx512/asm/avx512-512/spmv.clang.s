	.att_syntax
	.file	"expert.cpp"
	.section	.rodata.cst8,"aM",@progbits,8
	.p2align	3, 0x0                          # -- Begin function k_spmv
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
.LCPI0_2:
	.zero	8
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.quad	0x8000000000000000              # double -0
	.section	.rodata.cst16,"aM",@progbits,16
	.p2align	4, 0x0
.LCPI0_3:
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
	vbroadcastsd	.LCPI0_0(%rip), %zmm2   # zmm2 = [-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	vbroadcastf32x4	.LCPI0_3(%rip), %zmm1   # zmm1 = [-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
                                        # zmm1 = mem[0,1,2,3,0,1,2,3,0,1,2,3,0,1,2,3]
	vmovapd	.LCPI0_1(%rip), %zmm3           # zmm3 = [0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0,-0.0E+0]
	movl	(%rsi), %eax
	xorl	%r11d, %r11d
	vxorpd	%xmm0, %xmm0, %xmm0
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
	movslq	%ebx, %r14
	movslq	%eax, %r15
	movq	%r14, %r13
	subq	%r15, %r13
	cmpq	$8, %r13
	jae	.LBB0_5
# %bb.4:                                #   in Loop: Header=BB0_2 Depth=1
	xorl	%r12d, %r12d
	jmp	.LBB0_14
	.p2align	4
.LBB0_5:                                #   in Loop: Header=BB0_2 Depth=1
	cmpq	$32, %r13
	jae	.LBB0_7
# %bb.6:                                #   in Loop: Header=BB0_2 Depth=1
	xorl	%r12d, %r12d
	jmp	.LBB0_11
.LBB0_7:                                #   in Loop: Header=BB0_2 Depth=1
	leaq	96(%rdx), %rax
	movq	%r13, %r12
	andq	$-32, %r12
	xorl	%r10d, %r10d
	vmovapd	%zmm3, %zmm4
	vmovapd	%zmm2, %zmm5
	vmovapd	%zmm2, %zmm6
	vmovapd	%zmm2, %zmm7
	leaq	(%rax,%r15,4), %rbp
	leaq	192(%rcx), %rax
	leaq	(%rax,%r15,8), %rax
	.p2align	4
.LBB0_8:                                #   Parent Loop BB0_2 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	vmovupd	-96(%rbp,%r10,4), %ymm8
	vmovupd	-64(%rbp,%r10,4), %ymm9
	vmovupd	-32(%rbp,%r10,4), %ymm10
	vmovupd	(%rbp,%r10,4), %ymm11
	kxnorb	%k0, %k0, %k1
	vxorpd	%xmm12, %xmm12, %xmm12
	vgatherdpd	(%r8,%ymm8,8), %zmm12 {%k1}
	kxnorb	%k0, %k0, %k1
	vxorpd	%xmm8, %xmm8, %xmm8
	vfmadd231pd	-192(%rax,%r10,8), %zmm12, %zmm4 # zmm4 = (zmm12 * mem) + zmm4
	vgatherdpd	(%r8,%ymm9,8), %zmm8 {%k1}
	kxnorb	%k0, %k0, %k1
	vxorpd	%xmm9, %xmm9, %xmm9
	vfmadd231pd	-128(%rax,%r10,8), %zmm8, %zmm5 # zmm5 = (zmm8 * mem) + zmm5
	vgatherdpd	(%r8,%ymm10,8), %zmm9 {%k1}
	kxnorb	%k0, %k0, %k1
	vxorpd	%xmm10, %xmm10, %xmm10
	vfmadd231pd	-64(%rax,%r10,8), %zmm9, %zmm6 # zmm6 = (zmm9 * mem) + zmm6
	vgatherdpd	(%r8,%ymm11,8), %zmm10 {%k1}
	vfmadd231pd	(%rax,%r10,8), %zmm10, %zmm7 # zmm7 = (zmm10 * mem) + zmm7
	addq	$32, %r10
	cmpq	%r10, %r12
	jne	.LBB0_8
# %bb.9:                                #   in Loop: Header=BB0_2 Depth=1
	vaddpd	%zmm4, %zmm5, %zmm4
	vaddpd	%zmm4, %zmm6, %zmm4
	vaddpd	%zmm4, %zmm7, %zmm4
	vshufpd	$1, %xmm4, %xmm4, %xmm5         # xmm5 = xmm4[1,0]
	vextractf128	$1, %ymm4, %xmm6
	vaddsd	%xmm5, %xmm4, %xmm5
	vaddsd	%xmm6, %xmm5, %xmm5
	vshufpd	$1, %xmm6, %xmm6, %xmm6         # xmm6 = xmm6[1,0]
	vaddsd	%xmm6, %xmm5, %xmm5
	vextractf32x4	$2, %zmm4, %xmm6
	vextractf32x4	$3, %zmm4, %xmm4
	vaddsd	%xmm6, %xmm5, %xmm5
	vshufpd	$1, %xmm6, %xmm6, %xmm6         # xmm6 = xmm6[1,0]
	vaddsd	%xmm6, %xmm5, %xmm5
	vaddsd	%xmm4, %xmm5, %xmm5
	vshufpd	$1, %xmm4, %xmm4, %xmm4         # xmm4 = xmm4[1,0]
	vaddsd	%xmm4, %xmm5, %xmm4
	cmpq	%r12, %r13
	je	.LBB0_16
# %bb.10:                               #   in Loop: Header=BB0_2 Depth=1
	testb	$24, %r13b
	je	.LBB0_14
.LBB0_11:                               #   in Loop: Header=BB0_2 Depth=1
	vmovsd	%xmm4, %xmm1, %xmm4             # xmm4 = xmm4[0],xmm1[1]
	leaq	(%rdx,%r15,4), %r10
	leaq	(%rcx,%r15,8), %rbp
	movq	%r12, %rax
	movq	%r13, %r12
	andq	$-8, %r12
	vinsertf32x4	$0, %xmm4, %zmm1, %zmm4
	.p2align	4
.LBB0_12:                               #   Parent Loop BB0_2 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	vmovupd	(%r10,%rax,4), %ymm5
	kxnorb	%k0, %k0, %k1
	vxorpd	%xmm6, %xmm6, %xmm6
	vgatherdpd	(%r8,%ymm5,8), %zmm6 {%k1}
	vfmadd231pd	(%rbp,%rax,8), %zmm6, %zmm4 # zmm4 = (zmm6 * mem) + zmm4
	addq	$8, %rax
	cmpq	%rax, %r12
	jne	.LBB0_12
# %bb.13:                               #   in Loop: Header=BB0_2 Depth=1
	vshufpd	$1, %xmm4, %xmm4, %xmm5         # xmm5 = xmm4[1,0]
	vextractf128	$1, %ymm4, %xmm6
	vaddsd	%xmm5, %xmm4, %xmm5
	vaddsd	%xmm6, %xmm5, %xmm5
	vshufpd	$1, %xmm6, %xmm6, %xmm6         # xmm6 = xmm6[1,0]
	vaddsd	%xmm6, %xmm5, %xmm5
	vextractf32x4	$2, %zmm4, %xmm6
	vextractf32x4	$3, %zmm4, %xmm4
	vaddsd	%xmm6, %xmm5, %xmm5
	vshufpd	$1, %xmm6, %xmm6, %xmm6         # xmm6 = xmm6[1,0]
	vaddsd	%xmm6, %xmm5, %xmm5
	vaddsd	%xmm4, %xmm5, %xmm5
	vshufpd	$1, %xmm4, %xmm4, %xmm4         # xmm4 = xmm4[1,0]
	vaddsd	%xmm4, %xmm5, %xmm4
	cmpq	%r12, %r13
	je	.LBB0_16
.LBB0_14:                               #   in Loop: Header=BB0_2 Depth=1
	addq	%r15, %r12
	.p2align	4
.LBB0_15:                               #   Parent Loop BB0_2 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	movslq	(%rdx,%r12,4), %rax
	vmovsd	(%rcx,%r12,8), %xmm5            # xmm5 = mem[0],zero
	incq	%r12
	vfmadd231sd	(%r8,%rax,8), %xmm5, %xmm4 # xmm4 = (xmm5 * mem) + xmm4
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
