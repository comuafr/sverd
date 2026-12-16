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
	movq	%rcx, 56(%rsp)                  # 8-byte Spill
	movq	%rdx, 64(%rsp)                  # 8-byte Spill
	movq	%rsi, %r14
	movq	%rdi, %r15
	movl	$64, %edi
	movl	$262144, %esi                   # imm = 0x40000
	callq	aligned_alloc@PLT
	movq	%rax, %rdi
	testq	%r15, %r15
	jle	.LBB0_58
# %bb.1:
	movabsq	$9223372036854775806, %rax      # imm = 0x7FFFFFFFFFFFFFFE
	andq	%r15, %rax
	movq	%rax, 256(%rsp)                 # 8-byte Spill
	leaq	-2(%r15), %rax
	movq	%rax, 248(%rsp)                 # 8-byte Spill
	shrq	%rax
	incq	%rax
	movl	%eax, %ecx
	andl	$7, %ecx
	andq	$-8, %rax
	movq	%r15, %rdx
	shlq	$10, %rdx
	movq	%rdx, 176(%rsp)                 # 8-byte Spill
	leaq	(,%r15,8), %r12
	movq	%rax, 240(%rsp)                 # 8-byte Spill
	addq	%rax, %rax
	movq	%rax, 128(%rsp)                 # 8-byte Spill
	movq	%rcx, 224(%rsp)                 # 8-byte Spill
	leal	(%rcx,%rcx), %eax
	movq	%rax, 232(%rsp)                 # 8-byte Spill
	movq	64(%rsp), %rax                  # 8-byte Reload
	leaq	8(%rax), %rcx
	movq	%rcx, 144(%rsp)                 # 8-byte Spill
	movq	%r15, %rcx
	shlq	$4, %rcx
	movq	%rcx, 280(%rsp)                 # 8-byte Spill
	leaq	(%rax,%r15,8), %rax
	addq	$8, %rax
	movq	%rax, 136(%rsp)                 # 8-byte Spill
	leaq	96(%r14), %rcx
	movl	$128, %r8d
	xorl	%edx, %edx
	xorl	%esi, %esi
	xorl	%eax, %eax
	movq	%r15, (%rsp)                    # 8-byte Spill
	movq	%rdi, 152(%rsp)                 # 8-byte Spill
	movq	%r12, 24(%rsp)                  # 8-byte Spill
	jmp	.LBB0_3
	.p2align	4
.LBB0_2:                                #   in Loop: Header=BB0_3 Depth=1
	movq	200(%rsp), %rdx                 # 8-byte Reload
	incq	%rdx
	movq	120(%rsp), %r14                 # 8-byte Reload
	movq	176(%rsp), %rax                 # 8-byte Reload
	addq	%rax, %r14
	addq	$1024, 144(%rsp)                # 8-byte Folded Spill
                                        # imm = 0x400
	addq	$1024, 136(%rsp)                # 8-byte Folded Spill
                                        # imm = 0x400
	movq	192(%rsp), %rsi                 # 8-byte Reload
	addq	$-128, %rsi
	movq	208(%rsp), %r8                  # 8-byte Reload
	subq	$-128, %r8
	movq	216(%rsp), %rcx                 # 8-byte Reload
	addq	%rax, %rcx
	movq	184(%rsp), %rax                 # 8-byte Reload
	cmpq	%r15, %rax
	jge	.LBB0_58
.LBB0_3:                                # =>This Loop Header: Depth=1
                                        #     Child Loop BB0_5 Depth 2
                                        #       Child Loop BB0_6 Depth 3
                                        #         Child Loop BB0_7 Depth 4
                                        #       Child Loop BB0_24 Depth 3
                                        #       Child Loop BB0_28 Depth 3
                                        #       Child Loop BB0_15 Depth 3
                                        #         Child Loop BB0_19 Depth 4
                                        #           Child Loop BB0_21 Depth 5
                                        #       Child Loop BB0_50 Depth 3
                                        #         Child Loop BB0_52 Depth 4
                                        #           Child Loop BB0_55 Depth 5
                                        #           Child Loop BB0_54 Depth 5
                                        #           Child Loop BB0_57 Depth 5
                                        #       Child Loop BB0_35 Depth 3
                                        #         Child Loop BB0_37 Depth 4
                                        #           Child Loop BB0_41 Depth 5
                                        #           Child Loop BB0_45 Depth 5
                                        #           Child Loop BB0_47 Depth 5
	movq	%rax, %r9
	cmpq	%r8, %r15
	movq	%r8, 208(%rsp)                  # 8-byte Spill
	cmovlq	%r15, %r8
	andq	$-2, %r8
	movq	%rsi, 192(%rsp)                 # 8-byte Spill
	addq	%rsi, %r8
	leaq	128(%rax), %r13
	cmpq	%r13, %r15
	movq	%r13, 184(%rsp)                 # 8-byte Spill
	cmovlq	%r15, %r13
	movq	%rdx, 200(%rsp)                 # 8-byte Spill
	shlq	$7, %rdx
	movq	64(%rsp), %rax                  # 8-byte Reload
	movq	%r9, 72(%rsp)                   # 8-byte Spill
	leaq	(%rax,%r9,8), %rax
	movq	%rax, 288(%rsp)                 # 8-byte Spill
	incq	%rdx
	movq	%rdx, 304(%rsp)                 # 8-byte Spill
	movl	$1, %eax
	movq	%rax, 160(%rsp)                 # 8-byte Spill
	movl	$256, %edx                      # imm = 0x100
	movq	56(%rsp), %rax                  # 8-byte Reload
	movq	%rax, 96(%rsp)                  # 8-byte Spill
	movq	%rcx, 216(%rsp)                 # 8-byte Spill
	movq	%rcx, 104(%rsp)                 # 8-byte Spill
	movq	$0, 88(%rsp)                    # 8-byte Folded Spill
	movq	%r14, 120(%rsp)                 # 8-byte Spill
	movq	$0, 80(%rsp)                    # 8-byte Folded Spill
	xorl	%ecx, %ecx
	movq	%r13, 48(%rsp)                  # 8-byte Spill
	jmp	.LBB0_5
	.p2align	4
.LBB0_4:                                #   in Loop: Header=BB0_5 Depth=2
	incq	80(%rsp)                        # 8-byte Folded Spill
	movq	168(%rsp), %r14                 # 8-byte Reload
	addq	$2048, %r14                     # imm = 0x800
	addq	$-256, 88(%rsp)                 # 8-byte Folded Spill
	addq	$256, 160(%rsp)                 # 8-byte Folded Spill
                                        # imm = 0x100
	addq	$2048, 104(%rsp)                # 8-byte Folded Spill
                                        # imm = 0x800
	addq	$2048, 96(%rsp)                 # 8-byte Folded Spill
                                        # imm = 0x800
	movq	272(%rsp), %rdx                 # 8-byte Reload
	addq	$256, %rdx                      # imm = 0x100
	movq	264(%rsp), %rcx                 # 8-byte Reload
	cmpq	%r9, %rcx
	movq	%r9, %r15
	movq	152(%rsp), %rdi                 # 8-byte Reload
	movq	24(%rsp), %r12                  # 8-byte Reload
	movq	48(%rsp), %r13                  # 8-byte Reload
	jge	.LBB0_2
.LBB0_5:                                #   Parent Loop BB0_3 Depth=1
                                        # =>  This Loop Header: Depth=2
                                        #       Child Loop BB0_6 Depth 3
                                        #         Child Loop BB0_7 Depth 4
                                        #       Child Loop BB0_24 Depth 3
                                        #       Child Loop BB0_28 Depth 3
                                        #       Child Loop BB0_15 Depth 3
                                        #         Child Loop BB0_19 Depth 4
                                        #           Child Loop BB0_21 Depth 5
                                        #       Child Loop BB0_50 Depth 3
                                        #         Child Loop BB0_52 Depth 4
                                        #           Child Loop BB0_55 Depth 5
                                        #           Child Loop BB0_54 Depth 5
                                        #           Child Loop BB0_57 Depth 5
                                        #       Child Loop BB0_35 Depth 3
                                        #         Child Loop BB0_37 Depth 4
                                        #           Child Loop BB0_41 Depth 5
                                        #           Child Loop BB0_45 Depth 5
                                        #           Child Loop BB0_47 Depth 5
	movq	%rcx, %r9
	cmpq	%rdx, %r15
	movq	%rdx, 272(%rsp)                 # 8-byte Spill
	movq	%rdx, %rcx
	cmovlq	%r15, %rcx
	leaq	256(%r9), %rbx
	cmpq	%rbx, %r15
	movq	%rbx, 264(%rsp)                 # 8-byte Spill
	cmovlq	%r15, %rbx
	movq	%rbx, %r15
	subq	%r9, %r15
	leaq	15(%r15), %rax
	testq	%r15, %r15
	cmovnsq	%r15, %rax
	movq	%rax, %rdx
	andq	$-16, %rdx
	movq	%rdx, 112(%rsp)                 # 8-byte Spill
	leaq	(%rdx,%r9), %rbp
	movq	%r14, 168(%rsp)                 # 8-byte Spill
	movq	%rdi, %rsi
	movq	%r9, 40(%rsp)                   # 8-byte Spill
	cmpq	$16, %r15
	jl	.LBB0_9
	.p2align	4
.LBB0_6:                                #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        # =>    This Loop Header: Depth=3
                                        #         Child Loop BB0_7 Depth 4
	movq	%r14, %r10
	movq	72(%rsp), %rdi                  # 8-byte Reload
	.p2align	4
.LBB0_7:                                #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_6 Depth=3
                                        # =>      This Inner Loop Header: Depth=4
	vmovupd	(%r10), %ymm0
	vmovupd	32(%r10), %ymm1
	vmovupd	64(%r10), %ymm2
	vmovupd	96(%r10), %ymm3
	vmovupd	%ymm3, 96(%rsi)
	vmovupd	%ymm2, 64(%rsi)
	vmovupd	%ymm1, 32(%rsi)
	vmovupd	%ymm0, (%rsi)
	incq	%rdi
	subq	$-128, %rsi
	addq	%r12, %r10
	cmpq	%r13, %rdi
	jl	.LBB0_7
# %bb.8:                                #   in Loop: Header=BB0_6 Depth=3
	addq	$16, %r9
	subq	$-128, %r14
	cmpq	%rbp, %r9
	jl	.LBB0_6
.LBB0_9:                                #   in Loop: Header=BB0_5 Depth=2
	cmpq	$1, (%rsp)                      # 8-byte Folded Reload
	movq	%r15, 32(%rsp)                  # 8-byte Spill
	jne	.LBB0_11
# %bb.10:                               #   in Loop: Header=BB0_5 Depth=2
	xorl	%r11d, %r11d
.LBB0_30:                               #   in Loop: Header=BB0_5 Depth=2
	movq	(%rsp), %r9                     # 8-byte Reload
	jmp	.LBB0_31
	.p2align	4
.LBB0_11:                               #   in Loop: Header=BB0_5 Depth=2
	movq	256(%rsp), %r11                 # 8-byte Reload
	cmpq	$16, %r15
	movq	(%rsp), %r9                     # 8-byte Reload
	movq	152(%rsp), %rdi                 # 8-byte Reload
	jl	.LBB0_31
# %bb.12:                               #   in Loop: Header=BB0_5 Depth=2
	cmpq	72(%rsp), %r9                   # 8-byte Folded Reload
	jle	.LBB0_23
# %bb.13:                               #   in Loop: Header=BB0_5 Depth=2
	movl	$2, %edx
	movq	136(%rsp), %r10                 # 8-byte Reload
	movq	144(%rsp), %rsi                 # 8-byte Reload
	movq	%rsi, 8(%rsp)                   # 8-byte Spill
	xorl	%r11d, %r11d
	movq	(%rsp), %r9                     # 8-byte Reload
	jmp	.LBB0_15
	.p2align	4
.LBB0_14:                               #   in Loop: Header=BB0_15 Depth=3
	leaq	2(%r11), %rdx
	movq	280(%rsp), %rsi                 # 8-byte Reload
	addq	%rsi, 8(%rsp)                   # 8-byte Folded Spill
	addq	%rsi, %r10
	movq	(%rsp), %r9                     # 8-byte Reload
	cmpq	%r9, %rdx
	jg	.LBB0_31
.LBB0_15:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        # =>    This Loop Header: Depth=3
                                        #         Child Loop BB0_19 Depth 4
                                        #           Child Loop BB0_21 Depth 5
	movq	%r11, %rsi
	imulq	%r9, %rsi
	movq	288(%rsp), %r14                 # 8-byte Reload
	leaq	(%r14,%rsi,8), %r15
	movq	56(%rsp), %r11                  # 8-byte Reload
	leaq	(%r11,%rsi,8), %rsi
	movq	%rdx, %r11
	leaq	(%r15,%r9,8), %rdx
	movq	%rdx, 16(%rsp)                  # 8-byte Spill
	leaq	(%rsi,%r9,8), %rdx
	movq	%rdi, %r12
	movq	40(%rsp), %r13                  # 8-byte Reload
	jmp	.LBB0_19
	.p2align	4
.LBB0_16:                               #   in Loop: Header=BB0_19 Depth=4
	xorl	%r14d, %r14d
.LBB0_17:                               #   in Loop: Header=BB0_19 Depth=4
	vmovupd	(%r12), %ymm8
	vmovupd	32(%r12), %ymm9
	vmovupd	64(%r12), %ymm10
	vmovupd	96(%r12), %ymm11
	vbroadcastsd	(%r15,%r14,8), %ymm12
	vfmadd231pd	%ymm12, %ymm8, %ymm7    # ymm7 = (ymm8 * ymm12) + ymm7
	vfmadd231pd	%ymm12, %ymm9, %ymm6    # ymm6 = (ymm9 * ymm12) + ymm6
	vfmadd231pd	%ymm12, %ymm10, %ymm5   # ymm5 = (ymm10 * ymm12) + ymm5
	vfmadd231pd	%ymm12, %ymm11, %ymm4   # ymm4 = (ymm11 * ymm12) + ymm4
	movq	16(%rsp), %r9                   # 8-byte Reload
	vbroadcastsd	(%r9,%r14,8), %ymm12
	vfmadd231pd	%ymm8, %ymm12, %ymm3    # ymm3 = (ymm12 * ymm8) + ymm3
	vfmadd231pd	%ymm9, %ymm12, %ymm2    # ymm2 = (ymm12 * ymm9) + ymm2
	vfmadd231pd	%ymm10, %ymm12, %ymm1   # ymm1 = (ymm12 * ymm10) + ymm1
	vfmadd231pd	%ymm12, %ymm11, %ymm0   # ymm0 = (ymm11 * ymm12) + ymm0
	subq	$-128, %r12
.LBB0_18:                               #   in Loop: Header=BB0_19 Depth=4
	vmovupd	%ymm7, (%rsi,%r13,8)
	vmovupd	%ymm6, 32(%rsi,%r13,8)
	vmovupd	%ymm5, 64(%rsi,%r13,8)
	vmovupd	%ymm4, 96(%rsi,%r13,8)
	vmovupd	%ymm3, (%rdx,%r13,8)
	vmovupd	%ymm2, 32(%rdx,%r13,8)
	vmovupd	%ymm1, 64(%rdx,%r13,8)
	vmovupd	%ymm0, 96(%rdx,%r13,8)
	addq	$16, %r13
	cmpq	%rbp, %r13
	jge	.LBB0_14
.LBB0_19:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_15 Depth=3
                                        # =>      This Loop Header: Depth=4
                                        #           Child Loop BB0_21 Depth 5
	vmovupd	(%rsi,%r13,8), %ymm7
	vmovupd	32(%rsi,%r13,8), %ymm6
	vmovupd	64(%rsi,%r13,8), %ymm5
	vmovupd	96(%rsi,%r13,8), %ymm4
	vmovupd	(%rdx,%r13,8), %ymm3
	vmovupd	32(%rdx,%r13,8), %ymm2
	vmovupd	64(%rdx,%r13,8), %ymm1
	vmovupd	96(%rdx,%r13,8), %ymm0
	movq	304(%rsp), %r9                  # 8-byte Reload
	cmpq	%r9, 48(%rsp)                   # 8-byte Folded Reload
	je	.LBB0_16
# %bb.20:                               #   in Loop: Header=BB0_19 Depth=4
	movq	8(%rsp), %r9                    # 8-byte Reload
	xorl	%r14d, %r14d
	.p2align	4
.LBB0_21:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_15 Depth=3
                                        #         Parent Loop BB0_19 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vmovupd	(%r12), %ymm8
	vmovupd	32(%r12), %ymm9
	vmovupd	64(%r12), %ymm10
	vmovupd	96(%r12), %ymm11
	vbroadcastsd	-8(%r9), %ymm12
	vfmadd231pd	%ymm12, %ymm8, %ymm7    # ymm7 = (ymm8 * ymm12) + ymm7
	vfmadd231pd	%ymm12, %ymm9, %ymm6    # ymm6 = (ymm9 * ymm12) + ymm6
	vfmadd231pd	%ymm12, %ymm10, %ymm5   # ymm5 = (ymm10 * ymm12) + ymm5
	vfmadd231pd	%ymm12, %ymm11, %ymm4   # ymm4 = (ymm11 * ymm12) + ymm4
	vbroadcastsd	-8(%r10,%r14,8), %ymm12
	vfmadd231pd	%ymm8, %ymm12, %ymm3    # ymm3 = (ymm12 * ymm8) + ymm3
	vfmadd231pd	%ymm9, %ymm12, %ymm2    # ymm2 = (ymm12 * ymm9) + ymm2
	vfmadd231pd	%ymm10, %ymm12, %ymm1   # ymm1 = (ymm12 * ymm10) + ymm1
	vfmadd231pd	%ymm12, %ymm11, %ymm0   # ymm0 = (ymm11 * ymm12) + ymm0
	vmovupd	128(%r12), %ymm8
	vmovupd	160(%r12), %ymm9
	vmovupd	192(%r12), %ymm10
	vmovupd	224(%r12), %ymm11
	vbroadcastsd	(%r9), %ymm12
	vfmadd231pd	%ymm12, %ymm8, %ymm7    # ymm7 = (ymm8 * ymm12) + ymm7
	vfmadd231pd	%ymm12, %ymm9, %ymm6    # ymm6 = (ymm9 * ymm12) + ymm6
	vfmadd231pd	%ymm12, %ymm10, %ymm5   # ymm5 = (ymm10 * ymm12) + ymm5
	vfmadd231pd	%ymm12, %ymm11, %ymm4   # ymm4 = (ymm11 * ymm12) + ymm4
	vbroadcastsd	(%r10,%r14,8), %ymm12
	vfmadd231pd	%ymm8, %ymm12, %ymm3    # ymm3 = (ymm12 * ymm8) + ymm3
	vfmadd231pd	%ymm9, %ymm12, %ymm2    # ymm2 = (ymm12 * ymm9) + ymm2
	vfmadd231pd	%ymm10, %ymm12, %ymm1   # ymm1 = (ymm12 * ymm10) + ymm1
	vfmadd231pd	%ymm12, %ymm11, %ymm0   # ymm0 = (ymm11 * ymm12) + ymm0
	addq	$2, %r14
	addq	$256, %r12                      # imm = 0x100
	addq	$16, %r9
	cmpq	%r14, %r8
	jne	.LBB0_21
# %bb.22:                               #   in Loop: Header=BB0_19 Depth=4
	testb	$1, 48(%rsp)                    # 1-byte Folded Reload
	jne	.LBB0_17
	jmp	.LBB0_18
.LBB0_23:                               #   in Loop: Header=BB0_5 Depth=2
	movl	$2, %r11d
	movq	240(%rsp), %rdx                 # 8-byte Reload
	cmpq	$14, 248(%rsp)                  # 8-byte Folded Reload
	jb	.LBB0_27
	.p2align	4
.LBB0_24:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        # =>    This Inner Loop Header: Depth=3
	addq	$-8, %rdx
	jne	.LBB0_24
# %bb.25:                               #   in Loop: Header=BB0_5 Depth=2
	movq	128(%rsp), %r11                 # 8-byte Reload
	cmpq	$0, 224(%rsp)                   # 8-byte Folded Reload
	movq	(%rsp), %r9                     # 8-byte Reload
	je	.LBB0_31
# %bb.26:                               #   in Loop: Header=BB0_5 Depth=2
	movq	128(%rsp), %rdx                 # 8-byte Reload
	leaq	2(%rdx), %r11
.LBB0_27:                               #   in Loop: Header=BB0_5 Depth=2
	xorl	%edx, %edx
	movq	232(%rsp), %rdi                 # 8-byte Reload
	.p2align	4
.LBB0_28:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        # =>    This Inner Loop Header: Depth=3
	addq	$-2, %rdx
	movq	%rdi, %rsi
	addq	%rdx, %rsi
	jne	.LBB0_28
# %bb.29:                               #   in Loop: Header=BB0_5 Depth=2
	subq	%rdx, %r11
	addq	$-2, %r11
	jmp	.LBB0_30
	.p2align	4
.LBB0_31:                               #   in Loop: Header=BB0_5 Depth=2
	cmpq	$16, 32(%rsp)                   # 8-byte Folded Reload
	setl	%dl
	cmpq	%r9, %r11
	setge	%sil
	orb	%dl, %sil
	je	.LBB0_48
.LBB0_32:                               #   in Loop: Header=BB0_5 Depth=2
	cmpq	%rbx, %rbp
	jge	.LBB0_4
# %bb.33:                               #   in Loop: Header=BB0_5 Depth=2
	movq	%rcx, %rdx
	andq	$-4, %rdx
	andq	$-16, %rcx
	sarq	$4, %rax
	movq	80(%rsp), %rdi                  # 8-byte Reload
	shlq	$8, %rdi
	movq	112(%rsp), %r11                 # 8-byte Reload
	addq	%r11, %rdi
	movq	%rbx, %rsi
	subq	%rdi, %rsi
	movl	%ebx, %r10d
	andl	$15, %r10d
	movq	%rsi, %rdi
	subq	%r10, %rdi
	movq	%rdi, 8(%rsp)                   # 8-byte Spill
	addq	%rbp, %rdi
	movq	%rdi, 32(%rsp)                  # 8-byte Spill
	movl	%ebx, %edi
	andl	$3, %edi
	movq	%rsi, %r14
	movq	%rdi, 40(%rsp)                  # 8-byte Spill
	subq	%rdi, %r14
	addq	%rbp, %r14
	movq	%r14, 16(%rsp)                  # 8-byte Spill
	addq	88(%rsp), %rcx                  # 8-byte Folded Reload
	subq	%r11, %rcx
	shlq	$7, %rax
	movq	104(%rsp), %rdi                 # 8-byte Reload
	addq	%rax, %rdi
	movq	%rdi, 296(%rsp)                 # 8-byte Spill
	addq	96(%rsp), %rax                  # 8-byte Folded Reload
	movq	56(%rsp), %r13                  # 8-byte Reload
	xorl	%r11d, %r11d
	jmp	.LBB0_35
	.p2align	4
.LBB0_34:                               #   in Loop: Header=BB0_35 Depth=3
	movq	112(%rsp), %r11                 # 8-byte Reload
	incq	%r11
	movq	24(%rsp), %rdi                  # 8-byte Reload
	addq	%rdi, %rax
	addq	%rdi, %r13
	movq	(%rsp), %r9                     # 8-byte Reload
	cmpq	%r9, %r11
	je	.LBB0_4
.LBB0_35:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        # =>    This Loop Header: Depth=3
                                        #         Child Loop BB0_37 Depth 4
                                        #           Child Loop BB0_41 Depth 5
                                        #           Child Loop BB0_45 Depth 5
                                        #           Child Loop BB0_47 Depth 5
	movq	%r11, 112(%rsp)                 # 8-byte Spill
	movq	%r11, %rdi
	imulq	%r9, %rdi
	movq	64(%rsp), %r9                   # 8-byte Reload
	leaq	(%r9,%rdi,8), %r11
	movq	120(%rsp), %r14                 # 8-byte Reload
	movq	296(%rsp), %r15                 # 8-byte Reload
	movq	72(%rsp), %r12                  # 8-byte Reload
	jmp	.LBB0_37
	.p2align	4
.LBB0_36:                               #   in Loop: Header=BB0_37 Depth=4
	incq	%r12
	movq	24(%rsp), %rdi                  # 8-byte Reload
	addq	%rdi, %r15
	addq	%rdi, %r14
	cmpq	48(%rsp), %r12                  # 8-byte Folded Reload
	jge	.LBB0_34
.LBB0_37:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_35 Depth=3
                                        # =>      This Loop Header: Depth=4
                                        #           Child Loop BB0_41 Depth 5
                                        #           Child Loop BB0_45 Depth 5
                                        #           Child Loop BB0_47 Depth 5
	vmovsd	(%r11,%r12,8), %xmm0            # xmm0 = mem[0],zero
	movq	%rbp, %rdi
	cmpq	$4, %rsi
	jb	.LBB0_47
# %bb.38:                               #   in Loop: Header=BB0_37 Depth=4
	cmpq	$16, %rsi
	jae	.LBB0_40
# %bb.39:                               #   in Loop: Header=BB0_37 Depth=4
	xorl	%r9d, %r9d
	jmp	.LBB0_44
	.p2align	4
.LBB0_40:                               #   in Loop: Header=BB0_37 Depth=4
	vbroadcastsd	%xmm0, %ymm1
	xorl	%edi, %edi
	.p2align	4
.LBB0_41:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_35 Depth=3
                                        #         Parent Loop BB0_37 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vmovupd	-96(%r15,%rdi,8), %ymm2
	vmovupd	-64(%r15,%rdi,8), %ymm3
	vmovupd	-32(%r15,%rdi,8), %ymm4
	vmovupd	(%r15,%rdi,8), %ymm5
	vfmadd213pd	(%rax,%rdi,8), %ymm1, %ymm2 # ymm2 = (ymm1 * ymm2) + mem
	vfmadd213pd	32(%rax,%rdi,8), %ymm1, %ymm3 # ymm3 = (ymm1 * ymm3) + mem
	vfmadd213pd	64(%rax,%rdi,8), %ymm1, %ymm4 # ymm4 = (ymm1 * ymm4) + mem
	vfmadd213pd	96(%rax,%rdi,8), %ymm1, %ymm5 # ymm5 = (ymm1 * ymm5) + mem
	vmovupd	%ymm2, (%rax,%rdi,8)
	vmovupd	%ymm3, 32(%rax,%rdi,8)
	vmovupd	%ymm4, 64(%rax,%rdi,8)
	vmovupd	%ymm5, 96(%rax,%rdi,8)
	addq	$16, %rdi
	cmpq	%rdi, %rcx
	jne	.LBB0_41
# %bb.42:                               #   in Loop: Header=BB0_37 Depth=4
	testq	%r10, %r10
	je	.LBB0_36
# %bb.43:                               #   in Loop: Header=BB0_37 Depth=4
	movq	8(%rsp), %r9                    # 8-byte Reload
	movq	32(%rsp), %rdi                  # 8-byte Reload
	cmpl	$4, %r10d
	jb	.LBB0_47
.LBB0_44:                               #   in Loop: Header=BB0_37 Depth=4
	vbroadcastsd	%xmm0, %ymm1
	addq	%rbp, %r9
	.p2align	4
.LBB0_45:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_35 Depth=3
                                        #         Parent Loop BB0_37 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vmovupd	(%r14,%r9,8), %ymm2
	vfmadd213pd	(%r13,%r9,8), %ymm1, %ymm2 # ymm2 = (ymm1 * ymm2) + mem
	vmovupd	%ymm2, (%r13,%r9,8)
	addq	$4, %r9
	cmpq	%r9, %rdx
	jne	.LBB0_45
# %bb.46:                               #   in Loop: Header=BB0_37 Depth=4
	movq	16(%rsp), %rdi                  # 8-byte Reload
	cmpq	$0, 40(%rsp)                    # 8-byte Folded Reload
	je	.LBB0_36
	.p2align	4
.LBB0_47:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_35 Depth=3
                                        #         Parent Loop BB0_37 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vmovsd	(%r14,%rdi,8), %xmm1            # xmm1 = mem[0],zero
	vfmadd213sd	(%r13,%rdi,8), %xmm0, %xmm1 # xmm1 = (xmm0 * xmm1) + mem
	vmovsd	%xmm1, (%r13,%rdi,8)
	incq	%rdi
	cmpq	%rbx, %rdi
	jl	.LBB0_47
	jmp	.LBB0_36
	.p2align	4
.LBB0_48:                               #   in Loop: Header=BB0_5 Depth=2
	movq	40(%rsp), %rdi                  # 8-byte Reload
	leaq	1(%rdi), %r10
	cmpq	%rbp, %r10
	cmovleq	%rbp, %r10
	movq	80(%rsp), %rdx                  # 8-byte Reload
	shlq	$8, %rdx
	movq	%r10, %rsi
	subq	%rdx, %rsi
	andl	$1, %r10d
	movq	%rsi, %rdx
	movq	%r10, 16(%rsp)                  # 8-byte Spill
	subq	%r10, %rdx
	addq	%rdi, %rdx
	movq	%rdx, 8(%rsp)                   # 8-byte Spill
	movq	160(%rsp), %rdx                 # 8-byte Reload
	cmpq	%rbp, %rdx
	movq	%rbp, %r14
	cmovgq	%rdx, %r14
	andq	$-2, %r14
	addq	88(%rsp), %r14                  # 8-byte Folded Reload
	movq	24(%rsp), %r15                  # 8-byte Reload
	imulq	%r11, %r15
	movq	96(%rsp), %rdx                  # 8-byte Reload
	leaq	(%rdx,%r15), %r12
	addq	56(%rsp), %r15                  # 8-byte Folded Reload
	jmp	.LBB0_50
	.p2align	4
.LBB0_49:                               #   in Loop: Header=BB0_50 Depth=3
	movq	32(%rsp), %r11                  # 8-byte Reload
	incq	%r11
	movq	24(%rsp), %rdx                  # 8-byte Reload
	addq	%rdx, %r12
	addq	%rdx, %r15
	movq	(%rsp), %r9                     # 8-byte Reload
	cmpq	%r9, %r11
	je	.LBB0_32
.LBB0_50:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        # =>    This Loop Header: Depth=3
                                        #         Child Loop BB0_52 Depth 4
                                        #           Child Loop BB0_55 Depth 5
                                        #           Child Loop BB0_54 Depth 5
                                        #           Child Loop BB0_57 Depth 5
	movq	%r11, 32(%rsp)                  # 8-byte Spill
	imulq	%r9, %r11
	movq	64(%rsp), %rdi                  # 8-byte Reload
	leaq	(%rdi,%r11,8), %r13
	movq	120(%rsp), %r11                 # 8-byte Reload
	movq	168(%rsp), %rdx                 # 8-byte Reload
	movq	104(%rsp), %r10                 # 8-byte Reload
	movq	72(%rsp), %r9                   # 8-byte Reload
	jmp	.LBB0_52
	.p2align	4
.LBB0_51:                               #   in Loop: Header=BB0_52 Depth=4
	incq	%r9
	movq	24(%rsp), %rdi                  # 8-byte Reload
	addq	%rdi, %r10
	addq	%rdi, %rdx
	addq	%rdi, %r11
	cmpq	48(%rsp), %r9                   # 8-byte Folded Reload
	jge	.LBB0_49
.LBB0_52:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_50 Depth=3
                                        # =>      This Loop Header: Depth=4
                                        #           Child Loop BB0_55 Depth 5
                                        #           Child Loop BB0_54 Depth 5
                                        #           Child Loop BB0_57 Depth 5
	vmovsd	(%r13,%r9,8), %xmm0             # xmm0 = mem[0],zero
	movq	40(%rsp), %rdi                  # 8-byte Reload
	cmpq	$4, %rsi
	jb	.LBB0_57
# %bb.53:                               #   in Loop: Header=BB0_52 Depth=4
	vbroadcastsd	%xmm0, %ymm1
	xorl	%edi, %edi
	cmpq	$16, %rsi
	jae	.LBB0_55
	.p2align	4
.LBB0_54:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_50 Depth=3
                                        #         Parent Loop BB0_52 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vmovupd	(%rdx,%rdi,8), %ymm2
	vfmadd213pd	(%r12,%rdi,8), %ymm1, %ymm2 # ymm2 = (ymm1 * ymm2) + mem
	vmovupd	%ymm2, (%r12,%rdi,8)
	addq	$4, %rdi
	cmpq	%rdi, %r14
	jne	.LBB0_54
	jmp	.LBB0_56
	.p2align	4
.LBB0_55:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_50 Depth=3
                                        #         Parent Loop BB0_52 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vmovupd	-96(%r10,%rdi,8), %ymm2
	vmovupd	-64(%r10,%rdi,8), %ymm3
	vmovupd	-32(%r10,%rdi,8), %ymm4
	vmovupd	(%r10,%rdi,8), %ymm5
	vfmadd213pd	(%r12,%rdi,8), %ymm1, %ymm2 # ymm2 = (ymm1 * ymm2) + mem
	vfmadd213pd	32(%r12,%rdi,8), %ymm1, %ymm3 # ymm3 = (ymm1 * ymm3) + mem
	vfmadd213pd	64(%r12,%rdi,8), %ymm1, %ymm4 # ymm4 = (ymm1 * ymm4) + mem
	vfmadd213pd	96(%r12,%rdi,8), %ymm1, %ymm5 # ymm5 = (ymm1 * ymm5) + mem
	vmovupd	%ymm2, (%r12,%rdi,8)
	vmovupd	%ymm3, 32(%r12,%rdi,8)
	vmovupd	%ymm4, 64(%r12,%rdi,8)
	vmovupd	%ymm5, 96(%r12,%rdi,8)
	addq	$16, %rdi
	cmpq	%rdi, %r14
	jne	.LBB0_55
.LBB0_56:                               #   in Loop: Header=BB0_52 Depth=4
	movq	8(%rsp), %rdi                   # 8-byte Reload
	cmpq	$0, 16(%rsp)                    # 8-byte Folded Reload
	je	.LBB0_51
	.p2align	4
.LBB0_57:                               #   Parent Loop BB0_3 Depth=1
                                        #     Parent Loop BB0_5 Depth=2
                                        #       Parent Loop BB0_50 Depth=3
                                        #         Parent Loop BB0_52 Depth=4
                                        # =>        This Inner Loop Header: Depth=5
	vmovsd	(%r11,%rdi,8), %xmm1            # xmm1 = mem[0],zero
	vfmadd213sd	(%r15,%rdi,8), %xmm0, %xmm1 # xmm1 = (xmm0 * xmm1) + mem
	vmovsd	%xmm1, (%r15,%rdi,8)
	incq	%rdi
	cmpq	%rbp, %rdi
	jl	.LBB0_57
	jmp	.LBB0_51
.LBB0_58:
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
