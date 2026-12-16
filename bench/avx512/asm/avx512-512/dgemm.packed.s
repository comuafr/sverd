	.att_syntax
	.file	"packed.cpp"
	.text
	.globl	k_dgemm                         # -- Begin function k_dgemm
	.p2align	4
	.type	k_dgemm,@function
k_dgemm:                                # @k_dgemm
# %bb.0:
	pushq	%rbp
	pushq	%r15
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%rbx
	subq	$344, %rsp                      # imm = 0x158
	movq	%rsi, %rbx
	movq	%rdi, %rbp
	movl	$64, %edi
	movl	$262144, %esi                   # imm = 0x40000
	movq	%rcx, 48(%rsp)                  # 8-byte Spill
	movq	%rdx, 136(%rsp)                 # 8-byte Spill
	callq	aligned_alloc@PLT
	movq	%rax, 104(%rsp)                 # 8-byte Spill
	testq	%rbp, %rbp
	jle	.LBB0_58
# %bb.1:
	movabsq	$9223372036854775806, %rax      # imm = 0x7FFFFFFFFFFFFFFE
	movq	%rbp, %rdx
	shlq	$10, %rdx
	movq	%rbp, %rdi
	shlq	$4, %rdi
	leaq	(,%rbp,8), %r11
	movl	$128, %r13d
	xorl	%esi, %esi
	andq	%rbp, %rax
	movq	%rax, 296(%rsp)                 # 8-byte Spill
	leaq	-2(%rbp), %rax
	movq	%rax, 288(%rsp)                 # 8-byte Spill
	shrq	%rax
	movq	%rdx, 216(%rsp)                 # 8-byte Spill
	xorl	%edx, %edx
	incq	%rax
	movl	%eax, %ecx
	andq	$-8, %rax
	andl	$7, %ecx
	movq	%rax, 280(%rsp)                 # 8-byte Spill
	addq	$-8, %rax
	shrq	$3, %rax
	shlq	$4, %rax
	addq	$16, %rax
	movq	%rax, 160(%rsp)                 # 8-byte Spill
	leal	(%rcx,%rcx), %eax
	movq	%rcx, 264(%rsp)                 # 8-byte Spill
	movq	%rax, 272(%rsp)                 # 8-byte Spill
	movq	136(%rsp), %rax                 # 8-byte Reload
	leaq	24(%rax), %rcx
	leaq	24(%rax,%rbp,8), %r8
	movq	%rcx, 192(%rsp)                 # 8-byte Spill
	movq	%rdi, 328(%rsp)                 # 8-byte Spill
	leaq	(%rax,%rbp,8), %rdi
	leaq	192(%rbx), %rcx
	movq	%r8, 184(%rsp)                  # 8-byte Spill
	movq	%rdi, 176(%rsp)                 # 8-byte Spill
	movq	%rax, 168(%rsp)                 # 8-byte Spill
	movq	%rbp, 152(%rsp)                 # 8-byte Spill
	xorl	%eax, %eax
	movq	%r11, 32(%rsp)                  # 8-byte Spill
	jmp	.LBB0_3
	.p2align	4
.LBB0_2:                                #   in Loop: Header=BB0_3 Depth=1
	movq	240(%rsp), %rdx                 # 8-byte Reload
	movq	144(%rsp), %rbx                 # 8-byte Reload
	movq	216(%rsp), %rax                 # 8-byte Reload
	addq	$1024, 192(%rsp)                # 8-byte Folded Spill
                                        # imm = 0x400
	addq	$1024, 184(%rsp)                # 8-byte Folded Spill
                                        # imm = 0x400
	movq	232(%rsp), %rsi                 # 8-byte Reload
	movq	248(%rsp), %r13                 # 8-byte Reload
	addq	$1024, 176(%rsp)                # 8-byte Folded Spill
                                        # imm = 0x400
	addq	$1024, 168(%rsp)                # 8-byte Folded Spill
                                        # imm = 0x400
	movq	256(%rsp), %rcx                 # 8-byte Reload
	addq	%rax, %rbx
	incq	%rdx
	addq	$-128, %rsi
	subq	$-128, %r13
	addq	%rax, %rcx
	movq	224(%rsp), %rax                 # 8-byte Reload
	cmpq	%rbp, %rax
	jge	.LBB0_58
.LBB0_3:                                # =>This Loop Header: Depth=1
                                        #     Child Loop BB0_5 Depth 2
                                        #       Child Loop BB0_35 Depth 3
                                        #         Child Loop BB0_36 Depth 4
                                        #       Child Loop BB0_22 Depth 3
                                        #       Child Loop BB0_26 Depth 3
                                        #       Child Loop BB0_11 Depth 3
                                        #         Child Loop BB0_12 Depth 4
                                        #           Child Loop BB0_15 Depth 5
                                        #           Child Loop BB0_18 Depth 5
                                        #       Child Loop BB0_30 Depth 3
                                        #         Child Loop BB0_31 Depth 4
                                        #           Child Loop BB0_33 Depth 5
                                        #           Child Loop BB0_43 Depth 5
                                        #           Child Loop BB0_47 Depth 5
                                        #       Child Loop BB0_39 Depth 3
                                        #         Child Loop BB0_40 Depth 4
                                        #           Child Loop BB0_49 Depth 5
                                        #           Child Loop BB0_53 Depth 5
                                        #           Child Loop BB0_57 Depth 5
	cmpq	%r13, %rbp
	movq	%r13, 248(%rsp)                 # 8-byte Spill
	leaq	128(%rax), %r14
	movq	%rsi, 232(%rsp)                 # 8-byte Spill
	movq	%rax, 56(%rsp)                  # 8-byte Spill
	movl	$1, %eax
	movl	$256, %edi                      # imm = 0x100
	cmovlq	%rbp, %r13
	movq	%r14, 224(%rsp)                 # 8-byte Spill
	movq	%rdx, 240(%rsp)                 # 8-byte Spill
	movl	%r13d, %r10d
	andq	$-4, %r13
	andl	$3, %r10d
	addq	%rsi, %r13
	cmpq	%r14, %rbp
	cmovlq	%rbp, %r14
	shlq	$7, %rdx
	notq	%rdx
	addq	%r14, %rdx
	movq	%rdx, 336(%rsp)                 # 8-byte Spill
	movq	%rax, 200(%rsp)                 # 8-byte Spill
	movq	48(%rsp), %rax                  # 8-byte Reload
	movq	%rax, 96(%rsp)                  # 8-byte Spill
	movq	%rcx, 256(%rsp)                 # 8-byte Spill
	movq	%rcx, 120(%rsp)                 # 8-byte Spill
	movq	$0, 88(%rsp)                    # 8-byte Folded Spill
	movq	%rbx, 144(%rsp)                 # 8-byte Spill
	movq	$0, 80(%rsp)                    # 8-byte Folded Spill
	movq	%rbx, %rax
	xorl	%ecx, %ecx
	movq	%r14, 72(%rsp)                  # 8-byte Spill
	jmp	.LBB0_5
	.p2align	4
.LBB0_4:                                #   in Loop: Header=BB0_5 Depth=2
	movq	320(%rsp), %rdi                 # 8-byte Reload
	incq	80(%rsp)                        # 8-byte Folded Spill
	movq	208(%rsp), %rax                 # 8-byte Reload
	addq	$-256, 88(%rsp)                 # 8-byte Folded Spill
	addq	$256, 200(%rsp)                 # 8-byte Folded Spill
                                        # imm = 0x100
	addq	$2048, 120(%rsp)                # 8-byte Folded Spill
                                        # imm = 0x800
	addq	$2048, 96(%rsp)                 # 8-byte Folded Spill
                                        # imm = 0x800
	movq	312(%rsp), %rcx                 # 8-byte Reload
	movq	32(%rsp), %r11                  # 8-byte Reload
	movq	72(%rsp), %r14                  # 8-byte Reload
	addq	$256, %rdi                      # imm = 0x100
	addq	$2048, %rax                     # imm = 0x800
	cmpq	%rbp, %rcx
	jge	.LBB0_2
.LBB0_5:                                #   Parent Loop BB0_3 Depth=1
                                        # =>  This Loop Header: Depth=2
                                        #       Child Loop BB0_35 Depth 3
                                        #         Child Loop BB0_36 Depth 4
                                        #       Child Loop BB0_22 Depth 3
                                        #       Child Loop BB0_26 Depth 3
                                        #       Child Loop BB0_11 Depth 3
                                        #         Child Loop BB0_12 Depth 4
                                        #           Child Loop BB0_15 Depth 5
                                        #           Child Loop BB0_18 Depth 5
                                        #       Child Loop BB0_30 Depth 3
                                        #         Child Loop BB0_31 Depth 4
                                        #           Child Loop BB0_33 Depth 5
                                        #           Child Loop BB0_43 Depth 5
                                        #           Child Loop BB0_47 Depth 5
                                        #       Child Loop BB0_39 Depth 3
                                        #         Child Loop BB0_40 Depth 4
                                        #           Child Loop BB0_49 Depth 5
                                        #           Child Loop BB0_53 Depth 5
                                        #           Child Loop BB0_57 Depth 5
	movq	%rcx, %r8
	cmpq	%rdi, %rbp
	leaq	256(%rcx), %rcx
	movq	%rdi, 320(%rsp)                 # 8-byte Spill
	cmovlq	%rbp, %rdi
	cmpq	%rcx, %rbp
	movq	%rcx, 312(%rsp)                 # 8-byte Spill
	cmovlq	%rbp, %rcx
	movq	%rcx, %r15
	subq	%r8, %r15
	movq	%rcx, 128(%rsp)                 # 8-byte Spill
	leaq	31(%r15), %rcx
	testq	%r15, %r15
	cmovnsq	%r15, %rcx
	movq	%rcx, %rdx
	andq	$-32, %rdx
	movq	%rdx, 304(%rsp)                 # 8-byte Spill
	movq	%rax, 208(%rsp)                 # 8-byte Spill
	leaq	(%rdx,%r8), %rbx
	movq	104(%rsp), %rsi                 # 8-byte Reload
	movq	%r8, 24(%rsp)                   # 8-byte Spill
	cmpq	$32, %r15
	jl	.LBB0_6
	.p2align	4
.LBB0_35:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        # =>    This Loop Header: Depth=3
                                        #         Child Loop BB0_36 Depth 4
	movq	56(%rsp), %rdx                  # 8-byte Reload
	movq	%rax, %r9
	.p2align	4
.LBB0_36:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_35 Depth=3
                                        # =>      This Inner Loop Header: Depth=4
	vmovupd	(%r9), %zmm0
	vmovupd	64(%r9), %zmm1
	vmovupd	128(%r9), %zmm2
	vmovupd	192(%r9), %zmm3
	incq	%rdx
	addq	%r11, %r9
	vmovupd	%zmm3, 192(%rsi)
	vmovupd	%zmm2, 128(%rsi)
	vmovupd	%zmm1, 64(%rsi)
	vmovupd	%zmm0, (%rsi)
	addq	$256, %rsi                      # imm = 0x100
	cmpq	%r14, %rdx
	jl	.LBB0_36
# %bb.34:                               #   in Loop: Header=BB0_35 Depth=3
	addq	$32, %r8
	addq	$256, %rax                      # imm = 0x100
	cmpq	%rbx, %r8
	jl	.LBB0_35
.LBB0_6:                                #   in Loop: Header=BB0_5 Depth=2
	movq	%r15, 112(%rsp)                 # 8-byte Spill
	cmpq	$1, %rbp
	jne	.LBB0_8
# %bb.7:                                #   in Loop: Header=BB0_5 Depth=2
	xorl	%r8d, %r8d
	jmp	.LBB0_28
	.p2align	4
.LBB0_8:                                #   in Loop: Header=BB0_5 Depth=2
	movq	296(%rsp), %r8                  # 8-byte Reload
	cmpq	$32, %r15
	jl	.LBB0_28
# %bb.9:                                #   in Loop: Header=BB0_5 Depth=2
	cmpq	56(%rsp), %rbp                  # 8-byte Folded Reload
	jle	.LBB0_21
# %bb.10:                               #   in Loop: Header=BB0_5 Depth=2
	movq	168(%rsp), %rdx                 # 8-byte Reload
	movl	$2, %eax
	xorl	%r8d, %r8d
	movq	%rdx, 16(%rsp)                  # 8-byte Spill
	movq	176(%rsp), %rdx                 # 8-byte Reload
	movq	%rdx, 8(%rsp)                   # 8-byte Spill
	movq	184(%rsp), %r15                 # 8-byte Reload
	movq	192(%rsp), %rdx                 # 8-byte Reload
	movq	%rdx, 64(%rsp)                  # 8-byte Spill
	jmp	.LBB0_11
	.p2align	4
.LBB0_20:                               #   in Loop: Header=BB0_11 Depth=3
	movq	328(%rsp), %rdx                 # 8-byte Reload
	movq	40(%rsp), %r8                   # 8-byte Reload
	addq	%rdx, 64(%rsp)                  # 8-byte Folded Spill
	addq	%rdx, 8(%rsp)                   # 8-byte Folded Spill
	addq	%rdx, 16(%rsp)                  # 8-byte Folded Spill
	leaq	2(%r8), %rax
	addq	%rdx, %r15
	movq	152(%rsp), %rbp                 # 8-byte Reload
	cmpq	%rbp, %rax
	jg	.LBB0_28
.LBB0_11:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        # =>    This Loop Header: Depth=3
                                        #         Child Loop BB0_12 Depth 4
                                        #           Child Loop BB0_15 Depth 5
                                        #           Child Loop BB0_18 Depth 5
	movq	48(%rsp), %rsi                  # 8-byte Reload
	movq	%r8, %rdx
	imulq	%rbp, %rdx
	movq	%rax, 40(%rsp)                  # 8-byte Spill
	leaq	(%rsi,%rdx,8), %r12
	movq	104(%rsp), %rsi                 # 8-byte Reload
	movq	336(%rsp), %rdx                 # 8-byte Reload
	leaq	(%r12,%rbp,8), %r8
	movq	24(%rsp), %rbp                  # 8-byte Reload
	jmp	.LBB0_12
	.p2align	4
.LBB0_19:                               #   in Loop: Header=BB0_12 Depth=4
	vmovupd	%zmm7, (%r12,%rbp,8)
	vmovupd	%zmm6, 64(%r12,%rbp,8)
	vmovupd	%zmm5, 128(%r12,%rbp,8)
	vmovupd	%zmm4, 192(%r12,%rbp,8)
	vmovupd	%zmm3, (%r8,%rbp,8)
	vmovupd	%zmm2, 64(%r8,%rbp,8)
	vmovupd	%zmm1, 128(%r8,%rbp,8)
	vmovupd	%zmm0, 192(%r8,%rbp,8)
	addq	$32, %rbp
	cmpq	%rbx, %rbp
	jge	.LBB0_20
.LBB0_12:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_11 Depth=3
                                        # =>      This Loop Header: Depth=4
                                        #           Child Loop BB0_15 Depth 5
                                        #           Child Loop BB0_18 Depth 5
	vmovupd	(%r12,%rbp,8), %zmm7
	vmovupd	64(%r12,%rbp,8), %zmm6
	vmovupd	128(%r12,%rbp,8), %zmm5
	vmovupd	192(%r12,%rbp,8), %zmm4
	vmovupd	(%r8,%rbp,8), %zmm3
	vmovupd	64(%r8,%rbp,8), %zmm2
	vmovupd	128(%r8,%rbp,8), %zmm1
	vmovupd	192(%r8,%rbp,8), %zmm0
	cmpq	$3, %rdx
	jae	.LBB0_14
# %bb.13:                               #   in Loop: Header=BB0_12 Depth=4
	xorl	%eax, %eax
	jmp	.LBB0_17
	.p2align	4
.LBB0_14:                               #   in Loop: Header=BB0_12 Depth=4
	movq	64(%rsp), %r14                  # 8-byte Reload
	xorl	%eax, %eax
	.p2align	4
.LBB0_15:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_11 Depth=3
                                        #         Parent Loop BB0_12 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vbroadcastsd	-24(%r15,%rax,8), %zmm13
	vmovupd	(%rsi), %zmm8
	vmovupd	64(%rsi), %zmm9
	vbroadcastsd	-24(%r14), %zmm12
	vmovupd	128(%rsi), %zmm10
	vmovupd	192(%rsi), %zmm11
	vbroadcastsd	-16(%r14), %zmm14
	vfmadd231pd	%zmm8, %zmm13, %zmm3    # zmm3 = (zmm13 * zmm8) + zmm3
	vfmadd231pd	%zmm9, %zmm13, %zmm2    # zmm2 = (zmm13 * zmm9) + zmm2
	vfmadd231pd	%zmm10, %zmm13, %zmm1   # zmm1 = (zmm13 * zmm10) + zmm1
	vfmadd231pd	%zmm13, %zmm11, %zmm0   # zmm0 = (zmm11 * zmm13) + zmm0
	vbroadcastsd	-16(%r15,%rax,8), %zmm13
	vfmadd231pd	%zmm12, %zmm8, %zmm7    # zmm7 = (zmm8 * zmm12) + zmm7
	vmovupd	256(%rsi), %zmm8
	vfmadd231pd	%zmm12, %zmm9, %zmm6    # zmm6 = (zmm9 * zmm12) + zmm6
	vmovupd	320(%rsi), %zmm9
	vfmadd231pd	%zmm12, %zmm10, %zmm5   # zmm5 = (zmm10 * zmm12) + zmm5
	vmovupd	384(%rsi), %zmm10
	vfmadd231pd	%zmm12, %zmm11, %zmm4   # zmm4 = (zmm11 * zmm12) + zmm4
	vmovupd	448(%rsi), %zmm11
	vfmadd231pd	%zmm14, %zmm8, %zmm7    # zmm7 = (zmm8 * zmm14) + zmm7
	vfmadd231pd	%zmm14, %zmm9, %zmm6    # zmm6 = (zmm9 * zmm14) + zmm6
	vfmadd231pd	%zmm14, %zmm10, %zmm5   # zmm5 = (zmm10 * zmm14) + zmm5
	vfmadd231pd	%zmm14, %zmm11, %zmm4   # zmm4 = (zmm11 * zmm14) + zmm4
	vbroadcastsd	-8(%r14), %zmm14
	vfmadd231pd	%zmm8, %zmm13, %zmm3    # zmm3 = (zmm13 * zmm8) + zmm3
	vfmadd231pd	%zmm9, %zmm13, %zmm2    # zmm2 = (zmm13 * zmm9) + zmm2
	vfmadd231pd	%zmm10, %zmm13, %zmm1   # zmm1 = (zmm13 * zmm10) + zmm1
	vfmadd231pd	%zmm13, %zmm11, %zmm0   # zmm0 = (zmm11 * zmm13) + zmm0
	vbroadcastsd	-8(%r15,%rax,8), %zmm13
	vmovupd	512(%rsi), %zmm8
	vmovupd	576(%rsi), %zmm9
	vmovupd	640(%rsi), %zmm10
	vmovupd	704(%rsi), %zmm11
	vfmadd231pd	%zmm14, %zmm8, %zmm7    # zmm7 = (zmm8 * zmm14) + zmm7
	vfmadd231pd	%zmm14, %zmm9, %zmm6    # zmm6 = (zmm9 * zmm14) + zmm6
	vfmadd231pd	%zmm14, %zmm10, %zmm5   # zmm5 = (zmm10 * zmm14) + zmm5
	vfmadd231pd	%zmm14, %zmm11, %zmm4   # zmm4 = (zmm11 * zmm14) + zmm4
	vbroadcastsd	(%r14), %zmm14
	addq	$32, %r14
	vfmadd231pd	%zmm8, %zmm13, %zmm3    # zmm3 = (zmm13 * zmm8) + zmm3
	vfmadd231pd	%zmm9, %zmm13, %zmm2    # zmm2 = (zmm13 * zmm9) + zmm2
	vfmadd231pd	%zmm10, %zmm13, %zmm1   # zmm1 = (zmm13 * zmm10) + zmm1
	vfmadd231pd	%zmm13, %zmm11, %zmm0   # zmm0 = (zmm11 * zmm13) + zmm0
	vbroadcastsd	(%r15,%rax,8), %zmm13
	vmovupd	768(%rsi), %zmm8
	vmovupd	832(%rsi), %zmm9
	vmovupd	896(%rsi), %zmm10
	vmovupd	960(%rsi), %zmm11
	addq	$4, %rax
	addq	$1024, %rsi                     # imm = 0x400
	vfmadd231pd	%zmm14, %zmm8, %zmm7    # zmm7 = (zmm8 * zmm14) + zmm7
	vfmadd231pd	%zmm14, %zmm9, %zmm6    # zmm6 = (zmm9 * zmm14) + zmm6
	vfmadd231pd	%zmm14, %zmm10, %zmm5   # zmm5 = (zmm10 * zmm14) + zmm5
	vfmadd231pd	%zmm14, %zmm11, %zmm4   # zmm4 = (zmm11 * zmm14) + zmm4
	vfmadd231pd	%zmm8, %zmm13, %zmm3    # zmm3 = (zmm13 * zmm8) + zmm3
	vfmadd231pd	%zmm9, %zmm13, %zmm2    # zmm2 = (zmm13 * zmm9) + zmm2
	vfmadd231pd	%zmm10, %zmm13, %zmm1   # zmm1 = (zmm13 * zmm10) + zmm1
	vfmadd231pd	%zmm13, %zmm11, %zmm0   # zmm0 = (zmm11 * zmm13) + zmm0
	cmpq	%rax, %r13
	jne	.LBB0_15
# %bb.16:                               #   in Loop: Header=BB0_12 Depth=4
	testb	$3, 72(%rsp)                    # 1-byte Folded Reload
	je	.LBB0_19
.LBB0_17:                               #   in Loop: Header=BB0_12 Depth=4
	movq	8(%rsp), %r9                    # 8-byte Reload
	movq	16(%rsp), %r11                  # 8-byte Reload
	leaq	(%r9,%rax,8), %r9
	leaq	(%r11,%rax,8), %rax
	xorl	%r11d, %r11d
	.p2align	4
.LBB0_18:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_11 Depth=3
                                        #         Parent Loop BB0_12 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vbroadcastsd	(%rax,%r11,8), %zmm12
	vbroadcastsd	(%r9,%r11,8), %zmm13
	vmovupd	(%rsi), %zmm8
	vmovupd	64(%rsi), %zmm9
	vmovupd	128(%rsi), %zmm10
	vmovupd	192(%rsi), %zmm11
	addq	$256, %rsi                      # imm = 0x100
	incq	%r11
	vfmadd231pd	%zmm12, %zmm8, %zmm7    # zmm7 = (zmm8 * zmm12) + zmm7
	vfmadd231pd	%zmm12, %zmm9, %zmm6    # zmm6 = (zmm9 * zmm12) + zmm6
	vfmadd231pd	%zmm12, %zmm10, %zmm5   # zmm5 = (zmm10 * zmm12) + zmm5
	vfmadd231pd	%zmm12, %zmm11, %zmm4   # zmm4 = (zmm11 * zmm12) + zmm4
	vfmadd231pd	%zmm8, %zmm13, %zmm3    # zmm3 = (zmm13 * zmm8) + zmm3
	vfmadd231pd	%zmm9, %zmm13, %zmm2    # zmm2 = (zmm13 * zmm9) + zmm2
	vfmadd231pd	%zmm10, %zmm13, %zmm1   # zmm1 = (zmm13 * zmm10) + zmm1
	vfmadd231pd	%zmm13, %zmm11, %zmm0   # zmm0 = (zmm11 * zmm13) + zmm0
	cmpq	%r11, %r10
	jne	.LBB0_18
	jmp	.LBB0_19
.LBB0_21:                               #   in Loop: Header=BB0_5 Depth=2
	movq	280(%rsp), %rax                 # 8-byte Reload
	cmpq	$14, 288(%rsp)                  # 8-byte Folded Reload
	movl	$2, %r8d
	jb	.LBB0_25
	.p2align	4
.LBB0_22:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        # =>    This Inner Loop Header: Depth=3
	addq	$-8, %rax
	jne	.LBB0_22
# %bb.23:                               #   in Loop: Header=BB0_5 Depth=2
	movq	160(%rsp), %r8                  # 8-byte Reload
	cmpq	$0, 264(%rsp)                   # 8-byte Folded Reload
	je	.LBB0_28
# %bb.24:                               #   in Loop: Header=BB0_5 Depth=2
	movq	160(%rsp), %rax                 # 8-byte Reload
	leaq	2(%rax), %r8
.LBB0_25:                               #   in Loop: Header=BB0_5 Depth=2
	movq	272(%rsp), %rsi                 # 8-byte Reload
	xorl	%eax, %eax
	.p2align	4
.LBB0_26:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        # =>    This Inner Loop Header: Depth=3
	addq	$-2, %rax
	movq	%rsi, %rdx
	addq	%rax, %rdx
	jne	.LBB0_26
# %bb.27:                               #   in Loop: Header=BB0_5 Depth=2
	subq	%rax, %r8
	addq	$-2, %r8
	.p2align	4
.LBB0_28:                               #   in Loop: Header=BB0_5 Depth=2
	cmpq	$32, 112(%rsp)                  # 8-byte Folded Reload
	setl	%al
	cmpq	%rbp, %r8
	setge	%dl
	orb	%al, %dl
	je	.LBB0_29
.LBB0_37:                               #   in Loop: Header=BB0_5 Depth=2
	cmpq	128(%rsp), %rbx                 # 8-byte Folded Reload
	jge	.LBB0_4
# %bb.38:                               #   in Loop: Header=BB0_5 Depth=2
	movq	80(%rsp), %rdx                  # 8-byte Reload
	movq	304(%rsp), %r9                  # 8-byte Reload
	movq	%rdi, %r8
	sarq	$5, %rcx
	movq	%rdi, %rsi
	andq	$-32, %rsi
	movq	%rdi, %rax
	andq	$-8, %rax
	shlq	$8, %rcx
	shlq	$8, %rdx
	addq	%r9, %rdx
	subq	%rdx, %r8
	movl	%edi, %edx
	andl	$31, %edx
	movq	%r8, %r11
	subq	%rdx, %r11
	movq	%rdx, 24(%rsp)                  # 8-byte Spill
	leaq	(%rbx,%r11), %rdx
	movq	%r11, 64(%rsp)                  # 8-byte Spill
	movq	%r8, %r11
	movq	%rdx, 40(%rsp)                  # 8-byte Spill
	movl	%edi, %edx
	andl	$7, %edx
	subq	%rdx, %r11
	movq	%rdx, 16(%rsp)                  # 8-byte Spill
	addq	%rbx, %r11
	movq	%r11, 8(%rsp)                   # 8-byte Spill
	movq	120(%rsp), %rdx                 # 8-byte Reload
	addq	88(%rsp), %rsi                  # 8-byte Folded Reload
	addq	%rcx, %rdx
	subq	%r9, %rsi
	xorl	%r9d, %r9d
	movq	%rdx, 112(%rsp)                 # 8-byte Spill
	addq	96(%rsp), %rcx                  # 8-byte Folded Reload
	movq	48(%rsp), %r15                  # 8-byte Reload
	jmp	.LBB0_39
	.p2align	4
.LBB0_56:                               #   in Loop: Header=BB0_39 Depth=3
	movq	128(%rsp), %r9                  # 8-byte Reload
	movq	32(%rsp), %rdx                  # 8-byte Reload
	movq	152(%rsp), %rbp                 # 8-byte Reload
	incq	%r9
	addq	%rdx, %rcx
	addq	%rdx, %r15
	cmpq	%rbp, %r9
	je	.LBB0_4
.LBB0_39:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        # =>    This Loop Header: Depth=3
                                        #         Child Loop BB0_40 Depth 4
                                        #           Child Loop BB0_49 Depth 5
                                        #           Child Loop BB0_53 Depth 5
                                        #           Child Loop BB0_57 Depth 5
	movq	%r9, 128(%rsp)                  # 8-byte Spill
	movq	%r9, %rdx
	imulq	%rbp, %rdx
	movq	136(%rsp), %r9                  # 8-byte Reload
	movq	144(%rsp), %r12                 # 8-byte Reload
	movq	112(%rsp), %rbp                 # 8-byte Reload
	movq	56(%rsp), %r11                  # 8-byte Reload
	leaq	(%r9,%rdx,8), %r14
	jmp	.LBB0_40
	.p2align	4
.LBB0_55:                               #   in Loop: Header=BB0_40 Depth=4
	movq	32(%rsp), %rdx                  # 8-byte Reload
	incq	%r11
	addq	%rdx, %rbp
	addq	%rdx, %r12
	cmpq	72(%rsp), %r11                  # 8-byte Folded Reload
	jge	.LBB0_56
.LBB0_40:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_39 Depth=3
                                        # =>      This Loop Header: Depth=4
                                        #           Child Loop BB0_49 Depth 5
                                        #           Child Loop BB0_53 Depth 5
                                        #           Child Loop BB0_57 Depth 5
	vmovsd	(%r14,%r11,8), %xmm0            # xmm0 = mem[0],zero
	movq	%rbx, %rdx
	cmpq	$8, %r8
	jb	.LBB0_57
# %bb.41:                               #   in Loop: Header=BB0_40 Depth=4
	cmpq	$32, %r8
	jae	.LBB0_48
# %bb.42:                               #   in Loop: Header=BB0_40 Depth=4
	xorl	%r9d, %r9d
	jmp	.LBB0_52
	.p2align	4
.LBB0_48:                               #   in Loop: Header=BB0_40 Depth=4
	vbroadcastsd	%xmm0, %zmm1
	xorl	%edx, %edx
	.p2align	4
.LBB0_49:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_39 Depth=3
                                        #         Parent Loop BB0_40 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vmovupd	-192(%rbp,%rdx,8), %zmm2
	vmovupd	-128(%rbp,%rdx,8), %zmm3
	vmovupd	-64(%rbp,%rdx,8), %zmm4
	vmovupd	(%rbp,%rdx,8), %zmm5
	vfmadd213pd	(%rcx,%rdx,8), %zmm1, %zmm2 # zmm2 = (zmm1 * zmm2) + mem
	vfmadd213pd	64(%rcx,%rdx,8), %zmm1, %zmm3 # zmm3 = (zmm1 * zmm3) + mem
	vfmadd213pd	128(%rcx,%rdx,8), %zmm1, %zmm4 # zmm4 = (zmm1 * zmm4) + mem
	vfmadd213pd	192(%rcx,%rdx,8), %zmm1, %zmm5 # zmm5 = (zmm1 * zmm5) + mem
	vmovupd	%zmm2, (%rcx,%rdx,8)
	vmovupd	%zmm3, 64(%rcx,%rdx,8)
	vmovupd	%zmm4, 128(%rcx,%rdx,8)
	vmovupd	%zmm5, 192(%rcx,%rdx,8)
	addq	$32, %rdx
	cmpq	%rdx, %rsi
	jne	.LBB0_49
# %bb.50:                               #   in Loop: Header=BB0_40 Depth=4
	cmpq	$0, 24(%rsp)                    # 8-byte Folded Reload
	je	.LBB0_55
# %bb.51:                               #   in Loop: Header=BB0_40 Depth=4
	movq	64(%rsp), %r9                   # 8-byte Reload
	movq	40(%rsp), %rdx                  # 8-byte Reload
	cmpl	$8, 24(%rsp)                    # 4-byte Folded Reload
	jb	.LBB0_57
.LBB0_52:                               #   in Loop: Header=BB0_40 Depth=4
	vbroadcastsd	%xmm0, %zmm1
	addq	%rbx, %r9
	.p2align	4
.LBB0_53:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_39 Depth=3
                                        #         Parent Loop BB0_40 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vmovupd	(%r12,%r9,8), %zmm2
	vfmadd213pd	(%r15,%r9,8), %zmm1, %zmm2 # zmm2 = (zmm1 * zmm2) + mem
	vmovupd	%zmm2, (%r15,%r9,8)
	addq	$8, %r9
	cmpq	%r9, %rax
	jne	.LBB0_53
# %bb.54:                               #   in Loop: Header=BB0_40 Depth=4
	movq	8(%rsp), %rdx                   # 8-byte Reload
	cmpq	$0, 16(%rsp)                    # 8-byte Folded Reload
	je	.LBB0_55
	.p2align	4
.LBB0_57:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_39 Depth=3
                                        #         Parent Loop BB0_40 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vmovsd	(%r12,%rdx,8), %xmm1            # xmm1 = mem[0],zero
	vfmadd213sd	(%r15,%rdx,8), %xmm0, %xmm1 # xmm1 = (xmm0 * xmm1) + mem
	vmovsd	%xmm1, (%r15,%rdx,8)
	incq	%rdx
	cmpq	%rdx, %rdi
	jne	.LBB0_57
	jmp	.LBB0_55
	.p2align	4
.LBB0_29:                               #   in Loop: Header=BB0_5 Depth=2
	movq	24(%rsp), %rdx                  # 8-byte Reload
	movq	80(%rsp), %rax                  # 8-byte Reload
	movq	%rbx, %r14
	leaq	1(%rdx), %r9
	cmpq	%rbx, %r9
	cmovleq	%rbx, %r9
	shlq	$8, %rax
	movq	%r9, %rsi
	subq	%rax, %rsi
	andl	$1, %r9d
	movq	%rsi, %rax
	subq	%r9, %rax
	movq	%r9, 16(%rsp)                   # 8-byte Spill
	addq	%rdx, %rax
	movq	%rax, 8(%rsp)                   # 8-byte Spill
	movq	200(%rsp), %rax                 # 8-byte Reload
	movq	32(%rsp), %r15                  # 8-byte Reload
	movq	96(%rsp), %rdx                  # 8-byte Reload
	cmpq	%rbx, %rax
	cmovgq	%rax, %r14
	imulq	%r8, %r15
	andq	$-2, %r14
	addq	88(%rsp), %r14                  # 8-byte Folded Reload
	leaq	(%rdx,%r15), %r12
	addq	48(%rsp), %r15                  # 8-byte Folded Reload
	jmp	.LBB0_30
	.p2align	4
.LBB0_46:                               #   in Loop: Header=BB0_30 Depth=3
	movq	40(%rsp), %r8                   # 8-byte Reload
	movq	32(%rsp), %rax                  # 8-byte Reload
	movq	152(%rsp), %rbp                 # 8-byte Reload
	incq	%r8
	addq	%rax, %r12
	addq	%rax, %r15
	cmpq	%rbp, %r8
	je	.LBB0_37
.LBB0_30:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        # =>    This Loop Header: Depth=3
                                        #         Child Loop BB0_31 Depth 4
                                        #           Child Loop BB0_33 Depth 5
                                        #           Child Loop BB0_43 Depth 5
                                        #           Child Loop BB0_47 Depth 5
	movq	%r8, 40(%rsp)                   # 8-byte Spill
	movq	%r8, %rax
	imulq	%rbp, %rax
	movq	136(%rsp), %rdx                 # 8-byte Reload
	movq	144(%rsp), %r11                 # 8-byte Reload
	movq	120(%rsp), %r8                  # 8-byte Reload
	movq	56(%rsp), %r9                   # 8-byte Reload
	leaq	(%rdx,%rax,8), %rbp
	movq	208(%rsp), %rax                 # 8-byte Reload
	jmp	.LBB0_31
	.p2align	4
.LBB0_45:                               #   in Loop: Header=BB0_31 Depth=4
	movq	32(%rsp), %rdx                  # 8-byte Reload
	incq	%r9
	addq	%rdx, %r8
	addq	%rdx, %rax
	addq	%rdx, %r11
	cmpq	72(%rsp), %r9                   # 8-byte Folded Reload
	jge	.LBB0_46
.LBB0_31:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_30 Depth=3
                                        # =>      This Loop Header: Depth=4
                                        #           Child Loop BB0_33 Depth 5
                                        #           Child Loop BB0_43 Depth 5
                                        #           Child Loop BB0_47 Depth 5
	vmovsd	(%rbp,%r9,8), %xmm0             # xmm0 = mem[0],zero
	movq	24(%rsp), %rdx                  # 8-byte Reload
	cmpq	$8, %rsi
	jb	.LBB0_47
# %bb.32:                               #   in Loop: Header=BB0_31 Depth=4
	vbroadcastsd	%xmm0, %zmm1
	xorl	%edx, %edx
	cmpq	$32, %rsi
	jae	.LBB0_33
	.p2align	4
.LBB0_43:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_30 Depth=3
                                        #         Parent Loop BB0_31 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vmovupd	(%rax,%rdx,8), %zmm2
	vfmadd213pd	(%r12,%rdx,8), %zmm1, %zmm2 # zmm2 = (zmm1 * zmm2) + mem
	vmovupd	%zmm2, (%r12,%rdx,8)
	addq	$8, %rdx
	cmpq	%rdx, %r14
	jne	.LBB0_43
	jmp	.LBB0_44
	.p2align	4
.LBB0_33:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_30 Depth=3
                                        #         Parent Loop BB0_31 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vmovupd	-192(%r8,%rdx,8), %zmm2
	vmovupd	-128(%r8,%rdx,8), %zmm3
	vmovupd	-64(%r8,%rdx,8), %zmm4
	vmovupd	(%r8,%rdx,8), %zmm5
	vfmadd213pd	(%r12,%rdx,8), %zmm1, %zmm2 # zmm2 = (zmm1 * zmm2) + mem
	vfmadd213pd	64(%r12,%rdx,8), %zmm1, %zmm3 # zmm3 = (zmm1 * zmm3) + mem
	vfmadd213pd	128(%r12,%rdx,8), %zmm1, %zmm4 # zmm4 = (zmm1 * zmm4) + mem
	vfmadd213pd	192(%r12,%rdx,8), %zmm1, %zmm5 # zmm5 = (zmm1 * zmm5) + mem
	vmovupd	%zmm2, (%r12,%rdx,8)
	vmovupd	%zmm3, 64(%r12,%rdx,8)
	vmovupd	%zmm4, 128(%r12,%rdx,8)
	vmovupd	%zmm5, 192(%r12,%rdx,8)
	addq	$32, %rdx
	cmpq	%rdx, %r14
	jne	.LBB0_33
.LBB0_44:                               #   in Loop: Header=BB0_31 Depth=4
	movq	8(%rsp), %rdx                   # 8-byte Reload
	cmpq	$0, 16(%rsp)                    # 8-byte Folded Reload
	je	.LBB0_45
	.p2align	4
.LBB0_47:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_30 Depth=3
                                        #         Parent Loop BB0_31 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vmovsd	(%r11,%rdx,8), %xmm1            # xmm1 = mem[0],zero
	vfmadd213sd	(%r15,%rdx,8), %xmm0, %xmm1 # xmm1 = (xmm0 * xmm1) + mem
	vmovsd	%xmm1, (%r15,%rdx,8)
	incq	%rdx
	cmpq	%rbx, %rdx
	jl	.LBB0_47
	jmp	.LBB0_45
.LBB0_58:
	movq	104(%rsp), %rdi                 # 8-byte Reload
	addq	$344, %rsp                      # imm = 0x158
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%r15
	popq	%rbp
	vzeroupper
	jmp	free@PLT                        # TAILCALL
.Lfunc_end0:
	.size	k_dgemm, .Lfunc_end0-k_dgemm
                                        # -- End function
	.section	".note.GNU-stack","",@progbits
