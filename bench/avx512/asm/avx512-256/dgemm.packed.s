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
	subq	$312, %rsp                      # imm = 0x138
	movq	%rcx, 32(%rsp)                  # 8-byte Spill
	movq	%rdx, 40(%rsp)                  # 8-byte Spill
	movq	%rsi, %rbx
	movq	%rdi, %r13
	movl	$64, %edi
	movl	$262144, %esi                   # imm = 0x40000
	callq	aligned_alloc@PLT
	movq	%rax, 80(%rsp)                  # 8-byte Spill
	testq	%r13, %r13
	jle	.LBB0_57
# %bb.1:
	movabsq	$9223372036854775806, %rax      # imm = 0x7FFFFFFFFFFFFFFE
	andq	%r13, %rax
	movq	%rax, 256(%rsp)                 # 8-byte Spill
	leaq	-2(%r13), %rax
	movq	%rax, 248(%rsp)                 # 8-byte Spill
	shrq	%rax
	incq	%rax
	movl	%eax, %ecx
	andl	$7, %ecx
	andq	$-8, %rax
	movq	%r13, %rdx
	shlq	$10, %rdx
	movq	%rdx, 176(%rsp)                 # 8-byte Spill
	leaq	(,%r13,8), %r14
	movq	%rax, 240(%rsp)                 # 8-byte Spill
	addq	%rax, %rax
	movq	%rax, 136(%rsp)                 # 8-byte Spill
	movq	%rcx, 224(%rsp)                 # 8-byte Spill
	leal	(%rcx,%rcx), %eax
	movq	%rax, 232(%rsp)                 # 8-byte Spill
	movq	40(%rsp), %rax                  # 8-byte Reload
	leaq	8(%rax), %rcx
	movq	%rcx, 152(%rsp)                 # 8-byte Spill
	movq	%r13, %rcx
	shlq	$4, %rcx
	movq	%rcx, 280(%rsp)                 # 8-byte Spill
	leaq	(%rax,%r13,8), %rax
	addq	$8, %rax
	movq	%rax, 144(%rsp)                 # 8-byte Spill
	leaq	96(%rbx), %rcx
	movl	$128, %r8d
	xorl	%edx, %edx
	xorl	%esi, %esi
	xorl	%eax, %eax
	movq	%r13, 112(%rsp)                 # 8-byte Spill
	movq	%r14, 24(%rsp)                  # 8-byte Spill
	jmp	.LBB0_3
	.p2align	4
.LBB0_2:                                #   in Loop: Header=BB0_3 Depth=1
	movq	200(%rsp), %rdx                 # 8-byte Reload
	incq	%rdx
	movq	104(%rsp), %rbx                 # 8-byte Reload
	movq	176(%rsp), %rax                 # 8-byte Reload
	addq	%rax, %rbx
	addq	$1024, 152(%rsp)                # 8-byte Folded Spill
                                        # imm = 0x400
	addq	$1024, 144(%rsp)                # 8-byte Folded Spill
                                        # imm = 0x400
	movq	192(%rsp), %rsi                 # 8-byte Reload
	addq	$-128, %rsi
	movq	208(%rsp), %r8                  # 8-byte Reload
	subq	$-128, %r8
	movq	216(%rsp), %rcx                 # 8-byte Reload
	addq	%rax, %rcx
	movq	184(%rsp), %rax                 # 8-byte Reload
	cmpq	%r13, %rax
	jge	.LBB0_57
.LBB0_3:                                # =>This Loop Header: Depth=1
                                        #     Child Loop BB0_5 Depth 2
                                        #       Child Loop BB0_34 Depth 3
                                        #         Child Loop BB0_35 Depth 4
                                        #       Child Loop BB0_21 Depth 3
                                        #       Child Loop BB0_25 Depth 3
                                        #       Child Loop BB0_11 Depth 3
                                        #         Child Loop BB0_12 Depth 4
                                        #           Child Loop BB0_15 Depth 5
                                        #       Child Loop BB0_29 Depth 3
                                        #         Child Loop BB0_30 Depth 4
                                        #           Child Loop BB0_32 Depth 5
                                        #           Child Loop BB0_42 Depth 5
                                        #           Child Loop BB0_46 Depth 5
                                        #       Child Loop BB0_38 Depth 3
                                        #         Child Loop BB0_39 Depth 4
                                        #           Child Loop BB0_48 Depth 5
                                        #           Child Loop BB0_52 Depth 5
                                        #           Child Loop BB0_56 Depth 5
	movq	%rax, %r9
	cmpq	%r8, %r13
	movq	%r8, 208(%rsp)                  # 8-byte Spill
	cmovlq	%r13, %r8
	andq	$-2, %r8
	movq	%rsi, 192(%rsp)                 # 8-byte Spill
	addq	%rsi, %r8
	leaq	128(%rax), %rdi
	cmpq	%rdi, %r13
	movq	%rdi, 184(%rsp)                 # 8-byte Spill
	cmovlq	%r13, %rdi
	movq	%rdx, 200(%rsp)                 # 8-byte Spill
	shlq	$7, %rdx
	movq	40(%rsp), %rax                  # 8-byte Reload
	movq	%r9, 48(%rsp)                   # 8-byte Spill
	leaq	(%rax,%r9,8), %rax
	movq	%rax, 288(%rsp)                 # 8-byte Spill
	incq	%rdx
	movq	%rdx, 304(%rsp)                 # 8-byte Spill
	movl	$256, %r10d                     # imm = 0x100
	movl	$1, %eax
	movq	%rax, 160(%rsp)                 # 8-byte Spill
	movq	32(%rsp), %rax                  # 8-byte Reload
	movq	%rax, 72(%rsp)                  # 8-byte Spill
	movq	%rcx, 216(%rsp)                 # 8-byte Spill
	movq	%rcx, 88(%rsp)                  # 8-byte Spill
	movq	$0, 64(%rsp)                    # 8-byte Folded Spill
	movq	%rbx, 104(%rsp)                 # 8-byte Spill
	movq	%rbx, %rcx
	movq	$0, 56(%rsp)                    # 8-byte Folded Spill
	xorl	%eax, %eax
	jmp	.LBB0_5
	.p2align	4
.LBB0_4:                                #   in Loop: Header=BB0_5 Depth=2
	movq	272(%rsp), %r10                 # 8-byte Reload
	addq	$256, %r10                      # imm = 0x100
	incq	56(%rsp)                        # 8-byte Folded Spill
	movq	168(%rsp), %rcx                 # 8-byte Reload
	addq	$2048, %rcx                     # imm = 0x800
	addq	$-256, 64(%rsp)                 # 8-byte Folded Spill
	addq	$256, 160(%rsp)                 # 8-byte Folded Spill
                                        # imm = 0x100
	addq	$2048, 88(%rsp)                 # 8-byte Folded Spill
                                        # imm = 0x800
	addq	$2048, 72(%rsp)                 # 8-byte Folded Spill
                                        # imm = 0x800
	movq	264(%rsp), %rax                 # 8-byte Reload
	cmpq	%r13, %rax
	movq	24(%rsp), %r14                  # 8-byte Reload
	jge	.LBB0_2
.LBB0_5:                                #   Parent Loop BB0_3 Depth=1
                                        # =>  This Loop Header: Depth=2
                                        #       Child Loop BB0_34 Depth 3
                                        #         Child Loop BB0_35 Depth 4
                                        #       Child Loop BB0_21 Depth 3
                                        #       Child Loop BB0_25 Depth 3
                                        #       Child Loop BB0_11 Depth 3
                                        #         Child Loop BB0_12 Depth 4
                                        #           Child Loop BB0_15 Depth 5
                                        #       Child Loop BB0_29 Depth 3
                                        #         Child Loop BB0_30 Depth 4
                                        #           Child Loop BB0_32 Depth 5
                                        #           Child Loop BB0_42 Depth 5
                                        #           Child Loop BB0_46 Depth 5
                                        #       Child Loop BB0_38 Depth 3
                                        #         Child Loop BB0_39 Depth 4
                                        #           Child Loop BB0_48 Depth 5
                                        #           Child Loop BB0_52 Depth 5
                                        #           Child Loop BB0_56 Depth 5
	movq	%rax, %rsi
	cmpq	%r10, %r13
	movq	%r10, 272(%rsp)                 # 8-byte Spill
	cmovlq	%r13, %r10
	addq	$256, %rax                      # imm = 0x100
	cmpq	%rax, %r13
	movq	%rax, 264(%rsp)                 # 8-byte Spill
	cmovlq	%r13, %rax
	movq	%rax, 120(%rsp)                 # 8-byte Spill
	movq	%rax, %r15
	subq	%rsi, %r15
	leaq	15(%r15), %rbx
	testq	%r15, %r15
	cmovnsq	%r15, %rbx
	movq	%rbx, %rax
	andq	$-16, %rax
	movq	%rax, 96(%rsp)                  # 8-byte Spill
	addq	%rsi, %rax
	movq	%rcx, 168(%rsp)                 # 8-byte Spill
	movq	80(%rsp), %rdx                  # 8-byte Reload
	movq	%rsi, 16(%rsp)                  # 8-byte Spill
	cmpq	$16, %r15
	jl	.LBB0_6
	.p2align	4
.LBB0_34:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        # =>    This Loop Header: Depth=3
                                        #         Child Loop BB0_35 Depth 4
	movq	%rcx, %r11
	movq	48(%rsp), %r9                   # 8-byte Reload
	.p2align	4
.LBB0_35:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_34 Depth=3
                                        # =>      This Inner Loop Header: Depth=4
	vmovupd	(%r11), %ymm0
	vmovupd	32(%r11), %ymm1
	vmovupd	64(%r11), %ymm2
	vmovupd	96(%r11), %ymm3
	vmovupd	%ymm3, 96(%rdx)
	vmovupd	%ymm2, 64(%rdx)
	vmovupd	%ymm1, 32(%rdx)
	vmovupd	%ymm0, (%rdx)
	incq	%r9
	subq	$-128, %rdx
	addq	%r14, %r11
	cmpq	%rdi, %r9
	jl	.LBB0_35
# %bb.33:                               #   in Loop: Header=BB0_34 Depth=3
	addq	$16, %rsi
	subq	$-128, %rcx
	cmpq	%rax, %rsi
	jl	.LBB0_34
.LBB0_6:                                #   in Loop: Header=BB0_5 Depth=2
	cmpq	$1, %r13
	movq	%r15, (%rsp)                    # 8-byte Spill
	jne	.LBB0_8
# %bb.7:                                #   in Loop: Header=BB0_5 Depth=2
	xorl	%r9d, %r9d
	jmp	.LBB0_27
	.p2align	4
.LBB0_8:                                #   in Loop: Header=BB0_5 Depth=2
	movq	256(%rsp), %r9                  # 8-byte Reload
	cmpq	$16, %r15
	jl	.LBB0_27
# %bb.9:                                #   in Loop: Header=BB0_5 Depth=2
	cmpq	48(%rsp), %r13                  # 8-byte Folded Reload
	jle	.LBB0_20
# %bb.10:                               #   in Loop: Header=BB0_5 Depth=2
	movl	$2, %edx
	movq	144(%rsp), %r11                 # 8-byte Reload
	movq	152(%rsp), %rcx                 # 8-byte Reload
	xorl	%r9d, %r9d
	jmp	.LBB0_11
	.p2align	4
.LBB0_19:                               #   in Loop: Header=BB0_11 Depth=3
	leaq	2(%r9), %rdx
	movq	280(%rsp), %rsi                 # 8-byte Reload
	addq	%rsi, %rcx
	addq	%rsi, %r11
	movq	112(%rsp), %r13                 # 8-byte Reload
	cmpq	%r13, %rdx
	jg	.LBB0_27
.LBB0_11:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        # =>    This Loop Header: Depth=3
                                        #         Child Loop BB0_12 Depth 4
                                        #           Child Loop BB0_15 Depth 5
	movq	%r9, %rsi
	imulq	%r13, %rsi
	movq	288(%rsp), %r14                 # 8-byte Reload
	leaq	(%r14,%rsi,8), %r14
	movq	32(%rsp), %r9                   # 8-byte Reload
	leaq	(%r9,%rsi,8), %r15
	movq	%rdx, %r9
	leaq	(%r14,%r13,8), %rdx
	movq	%rdx, 8(%rsp)                   # 8-byte Spill
	leaq	(%r15,%r13,8), %r12
	movq	80(%rsp), %rdx                  # 8-byte Reload
	movq	16(%rsp), %rbp                  # 8-byte Reload
	jmp	.LBB0_12
	.p2align	4
.LBB0_13:                               #   in Loop: Header=BB0_12 Depth=4
	xorl	%r13d, %r13d
.LBB0_17:                               #   in Loop: Header=BB0_12 Depth=4
	vmovupd	(%rdx), %ymm8
	vmovupd	32(%rdx), %ymm9
	vmovupd	64(%rdx), %ymm10
	vmovupd	96(%rdx), %ymm11
	vbroadcastsd	(%r14,%r13,8), %ymm12
	vfmadd231pd	%ymm12, %ymm8, %ymm7    # ymm7 = (ymm8 * ymm12) + ymm7
	vfmadd231pd	%ymm12, %ymm9, %ymm6    # ymm6 = (ymm9 * ymm12) + ymm6
	vfmadd231pd	%ymm12, %ymm10, %ymm5   # ymm5 = (ymm10 * ymm12) + ymm5
	movq	8(%rsp), %rsi                   # 8-byte Reload
	vbroadcastsd	(%rsi,%r13,8), %ymm13
	vfmadd231pd	%ymm12, %ymm11, %ymm4   # ymm4 = (ymm11 * ymm12) + ymm4
	vfmadd231pd	%ymm8, %ymm13, %ymm3    # ymm3 = (ymm13 * ymm8) + ymm3
	vfmadd231pd	%ymm9, %ymm13, %ymm2    # ymm2 = (ymm13 * ymm9) + ymm2
	vfmadd231pd	%ymm10, %ymm13, %ymm1   # ymm1 = (ymm13 * ymm10) + ymm1
	vfmadd231pd	%ymm13, %ymm11, %ymm0   # ymm0 = (ymm11 * ymm13) + ymm0
	subq	$-128, %rdx
.LBB0_18:                               #   in Loop: Header=BB0_12 Depth=4
	vmovupd	%ymm7, (%r15,%rbp,8)
	vmovupd	%ymm6, 32(%r15,%rbp,8)
	vmovupd	%ymm5, 64(%r15,%rbp,8)
	vmovupd	%ymm4, 96(%r15,%rbp,8)
	vmovupd	%ymm3, (%r12,%rbp,8)
	vmovupd	%ymm2, 32(%r12,%rbp,8)
	vmovupd	%ymm1, 64(%r12,%rbp,8)
	vmovupd	%ymm0, 96(%r12,%rbp,8)
	addq	$16, %rbp
	cmpq	%rax, %rbp
	jge	.LBB0_19
.LBB0_12:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_11 Depth=3
                                        # =>      This Loop Header: Depth=4
                                        #           Child Loop BB0_15 Depth 5
	vmovupd	(%r15,%rbp,8), %ymm7
	vmovupd	32(%r15,%rbp,8), %ymm6
	vmovupd	64(%r15,%rbp,8), %ymm5
	vmovupd	96(%r15,%rbp,8), %ymm4
	vmovupd	(%r12,%rbp,8), %ymm3
	vmovupd	32(%r12,%rbp,8), %ymm2
	vmovupd	64(%r12,%rbp,8), %ymm1
	vmovupd	96(%r12,%rbp,8), %ymm0
	cmpq	304(%rsp), %rdi                 # 8-byte Folded Reload
	je	.LBB0_13
# %bb.14:                               #   in Loop: Header=BB0_12 Depth=4
	movq	%rcx, %rsi
	xorl	%r13d, %r13d
	.p2align	4
.LBB0_15:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_11 Depth=3
                                        #         Parent Loop BB0_12 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vmovupd	(%rdx), %ymm8
	vmovupd	32(%rdx), %ymm9
	vmovupd	64(%rdx), %ymm10
	vmovupd	96(%rdx), %ymm11
	vbroadcastsd	-8(%rsi), %ymm12
	vfmadd231pd	%ymm12, %ymm8, %ymm7    # ymm7 = (ymm8 * ymm12) + ymm7
	vfmadd231pd	%ymm12, %ymm9, %ymm6    # ymm6 = (ymm9 * ymm12) + ymm6
	vfmadd231pd	%ymm12, %ymm10, %ymm5   # ymm5 = (ymm10 * ymm12) + ymm5
	vfmadd231pd	%ymm12, %ymm11, %ymm4   # ymm4 = (ymm11 * ymm12) + ymm4
	vbroadcastsd	-8(%r11,%r13,8), %ymm12
	vfmadd231pd	%ymm8, %ymm12, %ymm3    # ymm3 = (ymm12 * ymm8) + ymm3
	vfmadd231pd	%ymm9, %ymm12, %ymm2    # ymm2 = (ymm12 * ymm9) + ymm2
	vfmadd231pd	%ymm10, %ymm12, %ymm1   # ymm1 = (ymm12 * ymm10) + ymm1
	vfmadd231pd	%ymm12, %ymm11, %ymm0   # ymm0 = (ymm11 * ymm12) + ymm0
	vmovupd	128(%rdx), %ymm8
	vmovupd	160(%rdx), %ymm9
	vmovupd	192(%rdx), %ymm10
	vmovupd	224(%rdx), %ymm11
	vbroadcastsd	(%rsi), %ymm12
	vfmadd231pd	%ymm12, %ymm8, %ymm7    # ymm7 = (ymm8 * ymm12) + ymm7
	vfmadd231pd	%ymm12, %ymm9, %ymm6    # ymm6 = (ymm9 * ymm12) + ymm6
	vfmadd231pd	%ymm12, %ymm10, %ymm5   # ymm5 = (ymm10 * ymm12) + ymm5
	vfmadd231pd	%ymm12, %ymm11, %ymm4   # ymm4 = (ymm11 * ymm12) + ymm4
	vbroadcastsd	(%r11,%r13,8), %ymm12
	vfmadd231pd	%ymm8, %ymm12, %ymm3    # ymm3 = (ymm12 * ymm8) + ymm3
	vfmadd231pd	%ymm9, %ymm12, %ymm2    # ymm2 = (ymm12 * ymm9) + ymm2
	vfmadd231pd	%ymm10, %ymm12, %ymm1   # ymm1 = (ymm12 * ymm10) + ymm1
	vfmadd231pd	%ymm12, %ymm11, %ymm0   # ymm0 = (ymm11 * ymm12) + ymm0
	addq	$2, %r13
	addq	$256, %rdx                      # imm = 0x100
	addq	$16, %rsi
	cmpq	%r13, %r8
	jne	.LBB0_15
# %bb.16:                               #   in Loop: Header=BB0_12 Depth=4
	testb	$1, %dil
	jne	.LBB0_17
	jmp	.LBB0_18
.LBB0_20:                               #   in Loop: Header=BB0_5 Depth=2
	movl	$2, %r9d
	movq	240(%rsp), %rcx                 # 8-byte Reload
	cmpq	$14, 248(%rsp)                  # 8-byte Folded Reload
	jb	.LBB0_24
	.p2align	4
.LBB0_21:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        # =>    This Inner Loop Header: Depth=3
	addq	$-8, %rcx
	jne	.LBB0_21
# %bb.22:                               #   in Loop: Header=BB0_5 Depth=2
	movq	136(%rsp), %r9                  # 8-byte Reload
	cmpq	$0, 224(%rsp)                   # 8-byte Folded Reload
	je	.LBB0_27
# %bb.23:                               #   in Loop: Header=BB0_5 Depth=2
	movq	136(%rsp), %rcx                 # 8-byte Reload
	leaq	2(%rcx), %r9
.LBB0_24:                               #   in Loop: Header=BB0_5 Depth=2
	xorl	%ecx, %ecx
	movq	232(%rsp), %rsi                 # 8-byte Reload
	.p2align	4
.LBB0_25:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        # =>    This Inner Loop Header: Depth=3
	addq	$-2, %rcx
	movq	%rsi, %rdx
	addq	%rcx, %rdx
	jne	.LBB0_25
# %bb.26:                               #   in Loop: Header=BB0_5 Depth=2
	subq	%rcx, %r9
	addq	$-2, %r9
	.p2align	4
.LBB0_27:                               #   in Loop: Header=BB0_5 Depth=2
	cmpq	$16, (%rsp)                     # 8-byte Folded Reload
	setl	%cl
	cmpq	%r13, %r9
	setge	%dl
	orb	%cl, %dl
	je	.LBB0_28
.LBB0_36:                               #   in Loop: Header=BB0_5 Depth=2
	cmpq	120(%rsp), %rax                 # 8-byte Folded Reload
	jge	.LBB0_4
# %bb.37:                               #   in Loop: Header=BB0_5 Depth=2
	movq	%r10, %rcx
	andq	$-4, %rcx
	movq	%r10, %rdx
	andq	$-16, %rdx
	sarq	$4, %rbx
	movq	56(%rsp), %r9                   # 8-byte Reload
	shlq	$8, %r9
	movq	96(%rsp), %r11                  # 8-byte Reload
	addq	%r11, %r9
	movq	%r10, %rsi
	subq	%r9, %rsi
	movl	%r10d, %r9d
	andl	$15, %r9d
	movq	%rsi, %r14
	movq	%r9, 16(%rsp)                   # 8-byte Spill
	subq	%r9, %r14
	movq	%r14, 128(%rsp)                 # 8-byte Spill
	leaq	(%rax,%r14), %r9
	movq	%r9, 120(%rsp)                  # 8-byte Spill
	movl	%r10d, %r9d
	andl	$3, %r9d
	movq	%rsi, %r14
	movq	%r9, 8(%rsp)                    # 8-byte Spill
	subq	%r9, %r14
	addq	%rax, %r14
	movq	%r14, (%rsp)                    # 8-byte Spill
	addq	64(%rsp), %rdx                  # 8-byte Folded Reload
	subq	%r11, %rdx
	shlq	$7, %rbx
	movq	88(%rsp), %r9                   # 8-byte Reload
	addq	%rbx, %r9
	movq	%r9, 296(%rsp)                  # 8-byte Spill
	addq	72(%rsp), %rbx                  # 8-byte Folded Reload
	movq	32(%rsp), %rbp                  # 8-byte Reload
	xorl	%r11d, %r11d
	jmp	.LBB0_38
	.p2align	4
.LBB0_55:                               #   in Loop: Header=BB0_38 Depth=3
	movq	96(%rsp), %r11                  # 8-byte Reload
	incq	%r11
	movq	24(%rsp), %r9                   # 8-byte Reload
	addq	%r9, %rbx
	addq	%r9, %rbp
	movq	112(%rsp), %r13                 # 8-byte Reload
	cmpq	%r13, %r11
	je	.LBB0_4
.LBB0_38:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        # =>    This Loop Header: Depth=3
                                        #         Child Loop BB0_39 Depth 4
                                        #           Child Loop BB0_48 Depth 5
                                        #           Child Loop BB0_52 Depth 5
                                        #           Child Loop BB0_56 Depth 5
	movq	%r11, 96(%rsp)                  # 8-byte Spill
	movq	%r11, %r9
	imulq	%r13, %r9
	movq	40(%rsp), %r11                  # 8-byte Reload
	leaq	(%r11,%r9,8), %r14
	movq	104(%rsp), %r15                 # 8-byte Reload
	movq	296(%rsp), %r12                 # 8-byte Reload
	movq	48(%rsp), %r13                  # 8-byte Reload
	jmp	.LBB0_39
	.p2align	4
.LBB0_54:                               #   in Loop: Header=BB0_39 Depth=4
	incq	%r13
	movq	24(%rsp), %r9                   # 8-byte Reload
	addq	%r9, %r12
	addq	%r9, %r15
	cmpq	%rdi, %r13
	jge	.LBB0_55
.LBB0_39:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_38 Depth=3
                                        # =>      This Loop Header: Depth=4
                                        #           Child Loop BB0_48 Depth 5
                                        #           Child Loop BB0_52 Depth 5
                                        #           Child Loop BB0_56 Depth 5
	vmovsd	(%r14,%r13,8), %xmm0            # xmm0 = mem[0],zero
	movq	%rax, %r9
	cmpq	$4, %rsi
	jb	.LBB0_56
# %bb.40:                               #   in Loop: Header=BB0_39 Depth=4
	cmpq	$16, %rsi
	jae	.LBB0_47
# %bb.41:                               #   in Loop: Header=BB0_39 Depth=4
	xorl	%r11d, %r11d
	jmp	.LBB0_51
	.p2align	4
.LBB0_47:                               #   in Loop: Header=BB0_39 Depth=4
	vbroadcastsd	%xmm0, %ymm1
	xorl	%r9d, %r9d
	.p2align	4
.LBB0_48:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_38 Depth=3
                                        #         Parent Loop BB0_39 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vmovupd	-96(%r12,%r9,8), %ymm2
	vmovupd	-64(%r12,%r9,8), %ymm3
	vmovupd	-32(%r12,%r9,8), %ymm4
	vmovupd	(%r12,%r9,8), %ymm5
	vfmadd213pd	(%rbx,%r9,8), %ymm1, %ymm2 # ymm2 = (ymm1 * ymm2) + mem
	vfmadd213pd	32(%rbx,%r9,8), %ymm1, %ymm3 # ymm3 = (ymm1 * ymm3) + mem
	vfmadd213pd	64(%rbx,%r9,8), %ymm1, %ymm4 # ymm4 = (ymm1 * ymm4) + mem
	vfmadd213pd	96(%rbx,%r9,8), %ymm1, %ymm5 # ymm5 = (ymm1 * ymm5) + mem
	vmovupd	%ymm2, (%rbx,%r9,8)
	vmovupd	%ymm3, 32(%rbx,%r9,8)
	vmovupd	%ymm4, 64(%rbx,%r9,8)
	vmovupd	%ymm5, 96(%rbx,%r9,8)
	addq	$16, %r9
	cmpq	%r9, %rdx
	jne	.LBB0_48
# %bb.49:                               #   in Loop: Header=BB0_39 Depth=4
	cmpq	$0, 16(%rsp)                    # 8-byte Folded Reload
	je	.LBB0_54
# %bb.50:                               #   in Loop: Header=BB0_39 Depth=4
	movq	128(%rsp), %r11                 # 8-byte Reload
	movq	120(%rsp), %r9                  # 8-byte Reload
	cmpl	$4, 16(%rsp)                    # 4-byte Folded Reload
	jb	.LBB0_56
.LBB0_51:                               #   in Loop: Header=BB0_39 Depth=4
	vbroadcastsd	%xmm0, %ymm1
	addq	%rax, %r11
	.p2align	4
.LBB0_52:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_38 Depth=3
                                        #         Parent Loop BB0_39 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vmovupd	(%r15,%r11,8), %ymm2
	vfmadd213pd	(%rbp,%r11,8), %ymm1, %ymm2 # ymm2 = (ymm1 * ymm2) + mem
	vmovupd	%ymm2, (%rbp,%r11,8)
	addq	$4, %r11
	cmpq	%r11, %rcx
	jne	.LBB0_52
# %bb.53:                               #   in Loop: Header=BB0_39 Depth=4
	movq	(%rsp), %r9                     # 8-byte Reload
	cmpq	$0, 8(%rsp)                     # 8-byte Folded Reload
	je	.LBB0_54
	.p2align	4
.LBB0_56:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_38 Depth=3
                                        #         Parent Loop BB0_39 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vmovsd	(%r15,%r9,8), %xmm1             # xmm1 = mem[0],zero
	vfmadd213sd	(%rbp,%r9,8), %xmm0, %xmm1 # xmm1 = (xmm0 * xmm1) + mem
	vmovsd	%xmm1, (%rbp,%r9,8)
	incq	%r9
	cmpq	%r9, %r10
	jne	.LBB0_56
	jmp	.LBB0_54
	.p2align	4
.LBB0_28:                               #   in Loop: Header=BB0_5 Depth=2
	movq	16(%rsp), %rsi                  # 8-byte Reload
	leaq	1(%rsi), %r11
	cmpq	%rax, %r11
	cmovleq	%rax, %r11
	movq	56(%rsp), %rcx                  # 8-byte Reload
	shlq	$8, %rcx
	movq	%r11, %rdx
	subq	%rcx, %rdx
	andl	$1, %r11d
	movq	%rdx, %rcx
	movq	%r11, 8(%rsp)                   # 8-byte Spill
	subq	%r11, %rcx
	addq	%rsi, %rcx
	movq	%rcx, (%rsp)                    # 8-byte Spill
	movq	160(%rsp), %rcx                 # 8-byte Reload
	cmpq	%rax, %rcx
	movq	%rax, %r14
	cmovgq	%rcx, %r14
	andq	$-2, %r14
	addq	64(%rsp), %r14                  # 8-byte Folded Reload
	movq	24(%rsp), %r15                  # 8-byte Reload
	imulq	%r9, %r15
	movq	72(%rsp), %rcx                  # 8-byte Reload
	leaq	(%rcx,%r15), %r12
	addq	32(%rsp), %r15                  # 8-byte Folded Reload
	jmp	.LBB0_29
	.p2align	4
.LBB0_45:                               #   in Loop: Header=BB0_29 Depth=3
	movq	128(%rsp), %r9                  # 8-byte Reload
	incq	%r9
	movq	24(%rsp), %rcx                  # 8-byte Reload
	addq	%rcx, %r12
	addq	%rcx, %r15
	movq	112(%rsp), %r13                 # 8-byte Reload
	cmpq	%r13, %r9
	je	.LBB0_36
.LBB0_29:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        # =>    This Loop Header: Depth=3
                                        #         Child Loop BB0_30 Depth 4
                                        #           Child Loop BB0_32 Depth 5
                                        #           Child Loop BB0_42 Depth 5
                                        #           Child Loop BB0_46 Depth 5
	movq	%r9, 128(%rsp)                  # 8-byte Spill
	imulq	%r13, %r9
	movq	40(%rsp), %rsi                  # 8-byte Reload
	leaq	(%rsi,%r9,8), %r13
	movq	104(%rsp), %rbp                 # 8-byte Reload
	movq	168(%rsp), %rsi                 # 8-byte Reload
	movq	88(%rsp), %rcx                  # 8-byte Reload
	movq	48(%rsp), %r11                  # 8-byte Reload
	jmp	.LBB0_30
	.p2align	4
.LBB0_44:                               #   in Loop: Header=BB0_30 Depth=4
	incq	%r11
	movq	24(%rsp), %r9                   # 8-byte Reload
	addq	%r9, %rcx
	addq	%r9, %rsi
	addq	%r9, %rbp
	cmpq	%rdi, %r11
	jge	.LBB0_45
.LBB0_30:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_29 Depth=3
                                        # =>      This Loop Header: Depth=4
                                        #           Child Loop BB0_32 Depth 5
                                        #           Child Loop BB0_42 Depth 5
                                        #           Child Loop BB0_46 Depth 5
	vmovsd	(%r13,%r11,8), %xmm0            # xmm0 = mem[0],zero
	movq	16(%rsp), %r9                   # 8-byte Reload
	cmpq	$4, %rdx
	jb	.LBB0_46
# %bb.31:                               #   in Loop: Header=BB0_30 Depth=4
	vbroadcastsd	%xmm0, %ymm1
	xorl	%r9d, %r9d
	cmpq	$16, %rdx
	jae	.LBB0_32
	.p2align	4
.LBB0_42:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_29 Depth=3
                                        #         Parent Loop BB0_30 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vmovupd	(%rsi,%r9,8), %ymm2
	vfmadd213pd	(%r12,%r9,8), %ymm1, %ymm2 # ymm2 = (ymm1 * ymm2) + mem
	vmovupd	%ymm2, (%r12,%r9,8)
	addq	$4, %r9
	cmpq	%r9, %r14
	jne	.LBB0_42
	jmp	.LBB0_43
	.p2align	4
.LBB0_32:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_29 Depth=3
                                        #         Parent Loop BB0_30 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vmovupd	-96(%rcx,%r9,8), %ymm2
	vmovupd	-64(%rcx,%r9,8), %ymm3
	vmovupd	-32(%rcx,%r9,8), %ymm4
	vmovupd	(%rcx,%r9,8), %ymm5
	vfmadd213pd	(%r12,%r9,8), %ymm1, %ymm2 # ymm2 = (ymm1 * ymm2) + mem
	vfmadd213pd	32(%r12,%r9,8), %ymm1, %ymm3 # ymm3 = (ymm1 * ymm3) + mem
	vfmadd213pd	64(%r12,%r9,8), %ymm1, %ymm4 # ymm4 = (ymm1 * ymm4) + mem
	vfmadd213pd	96(%r12,%r9,8), %ymm1, %ymm5 # ymm5 = (ymm1 * ymm5) + mem
	vmovupd	%ymm2, (%r12,%r9,8)
	vmovupd	%ymm3, 32(%r12,%r9,8)
	vmovupd	%ymm4, 64(%r12,%r9,8)
	vmovupd	%ymm5, 96(%r12,%r9,8)
	addq	$16, %r9
	cmpq	%r9, %r14
	jne	.LBB0_32
.LBB0_43:                               #   in Loop: Header=BB0_30 Depth=4
	movq	(%rsp), %r9                     # 8-byte Reload
	cmpq	$0, 8(%rsp)                     # 8-byte Folded Reload
	je	.LBB0_44
	.p2align	4
.LBB0_46:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_29 Depth=3
                                        #         Parent Loop BB0_30 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vmovsd	(%rbp,%r9,8), %xmm1             # xmm1 = mem[0],zero
	vfmadd213sd	(%r15,%r9,8), %xmm0, %xmm1 # xmm1 = (xmm0 * xmm1) + mem
	vmovsd	%xmm1, (%r15,%r9,8)
	incq	%r9
	cmpq	%rax, %r9
	jl	.LBB0_46
	jmp	.LBB0_44
.LBB0_57:
	movq	80(%rsp), %rdi                  # 8-byte Reload
	addq	$312, %rsp                      # imm = 0x138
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
