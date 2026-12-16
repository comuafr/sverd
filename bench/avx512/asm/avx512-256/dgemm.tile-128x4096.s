	.att_syntax
	.file	"dgemm.sverd"
	.text
	.globl	k_dgemm
	.p2align	4
	.type	k_dgemm,@function
k_dgemm:
	pushq	%rbp
	pushq	%r15
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%rbx
	subq	$48, %rsp
	movq	%rcx, -112(%rsp)
	movq	%rdx, -24(%rsp)
	movq	%rsi, -128(%rsp)
	leaq	511(%rdi), %rdx
	testq	%rdi, %rdi
	cmovnsq	%rdi, %rdx
	jle	.LBB0_93
	movq	%rdx, %rcx
	andq	$-512, %rcx
	leaq	-1(%rdi), %rax
	shrq	$7, %rax
	movq	%rax, -8(%rsp)
	movq	%rdi, %r8
	subq	%rcx, %r8
	cmpq	$512, %rdi
	movq	%rdi, -32(%rsp)
	jb	.LBB0_57
	addq	$-512, %rcx
	shrq	$9, %rcx
	movq	%rcx, -72(%rsp)
	testq	%r8, %r8
	jle	.LBB0_3
	sarq	$9, %rdx
	movabsq	$9223372036854775792, %rbx
	movq	%r8, %r11
	andq	%rbx, %r11
	orq	$12, %rbx
	andq	%r8, %rbx
	movq	-112(%rsp), %rax
	leaq	96(%rax), %rcx
	movq	%rcx, 32(%rsp)
	leaq	(,%rdi,8), %r15
	movq	-128(%rsp), %rcx
	leaq	96(%rcx), %rsi
	movq	%rsi, -56(%rsp)
	movq	%rdi, %rsi
	shlq	$10, %rsi
	movq	%rsi, 40(%rsp)
	shlq	$12, %rdx
	leaq	(%rdx,%rdi,8), %rsi
	leaq	(%rcx,%rsi), %r9
	addq	$96, %r9
	movq	%r9, -88(%rsp)
	movq	%rdi, %r9
	shlq	$4, %r9
	movq	%r9, 16(%rsp)
	leaq	(%rax,%rdx), %r9
	addq	$96, %r9
	movq	%r9, 24(%rsp)
	leaq	(%rcx,%rdx), %r9
	addq	$96, %r9
	addq	%rcx, %rsi
	movq	%rsi, -80(%rsp)
	addq	%rdx, %rax
	movq	%rax, -112(%rsp)
	addq	%rcx, %rdx
	xorl	%r14d, %r14d
	xorl	%r13d, %r13d
	movq	%rdx, -128(%rsp)
	movq	%rdx, -96(%rsp)
	movq	%r9, (%rsp)
	movq	%r9, -104(%rsp)
	movq	%rdi, %rbp
	movq	%r11, -120(%rsp)
	jmp	.LBB0_15
	.p2align	4
.LBB0_56:
	addq	$-128, %rbp
	movq	40(%rsp), %rax
	addq	%rax, -56(%rsp)
	addq	%rax, -88(%rsp)
	addq	%rax, -104(%rsp)
	addq	%rax, -80(%rsp)
	addq	%rax, -96(%rsp)
	subq	$-128, %r13
	movq	-16(%rsp), %rax
	cmpq	-8(%rsp), %rax
	leaq	1(%rax), %r14
	je	.LBB0_93
.LBB0_15:
	cmpq	$128, %rbp
	movl	$128, %ecx
	cmovlq	%rbp, %rcx
	movq	%r14, -16(%rsp)
	shlq	$7, %r14
	cmpq	%r14, %rdi
	jle	.LBB0_56
	movq	%rbp, -48(%rsp)
	movq	%r13, -40(%rsp)
	movq	-56(%rsp), %rax
	movq	32(%rsp), %rdx
	xorl	%esi, %esi
	.p2align	4
.LBB0_17:
	movq	%rdx, %r9
	xorl	%r10d, %r10d
	.p2align	4
.LBB0_18:
	movq	%r10, %r12
	imulq	%rdi, %r12
	movq	-24(%rsp), %r11
	leaq	(%r11,%r12,8), %r12
	movq	%rax, %r13
	xorl	%ebp, %ebp
	.p2align	4
.LBB0_19:
	leaq	(%r14,%rbp), %rdi
	vbroadcastsd	(%r12,%rdi,8), %ymm0
	xorl	%edi, %edi
	.p2align	4
.LBB0_20:
	vmovupd	-96(%r13,%rdi,8), %ymm1
	vmovupd	-64(%r13,%rdi,8), %ymm2
	vmovupd	-32(%r13,%rdi,8), %ymm3
	vmovupd	(%r13,%rdi,8), %ymm4
	vfmadd213pd	-96(%r9,%rdi,8), %ymm0, %ymm1
	vfmadd213pd	-64(%r9,%rdi,8), %ymm0, %ymm2
	vfmadd213pd	-32(%r9,%rdi,8), %ymm0, %ymm3
	vfmadd213pd	(%r9,%rdi,8), %ymm0, %ymm4
	vmovupd	%ymm1, -96(%r9,%rdi,8)
	vmovupd	%ymm2, -64(%r9,%rdi,8)
	vmovupd	%ymm3, -32(%r9,%rdi,8)
	vmovupd	%ymm4, (%r9,%rdi,8)
	addq	$16, %rdi
	cmpq	$512, %rdi
	jne	.LBB0_20
	incq	%rbp
	addq	%r15, %r13
	cmpq	%rcx, %rbp
	jne	.LBB0_19
	incq	%r10
	addq	%r15, %r9
	movq	-32(%rsp), %rdi
	cmpq	%rdi, %r10
	jne	.LBB0_18
	addq	$4096, %rdx
	addq	$4096, %rax
	cmpq	-72(%rsp), %rsi
	leaq	1(%rsi), %rsi
	jne	.LBB0_17
	movq	%rcx, %rax
	andq	$-2, %rax
	movq	%rax, -64(%rsp)
	movq	-112(%rsp), %r10
	movq	24(%rsp), %rax
	xorl	%edx, %edx
	movq	-120(%rsp), %r11
	movq	-40(%rsp), %r13
	movq	-48(%rsp), %rbp
	jmp	.LBB0_25
	.p2align	4
.LBB0_55:
	movq	8(%rsp), %rdx
	incq	%rdx
	addq	%r15, %rax
	addq	%r15, %r10
	cmpq	%rdi, %rdx
	je	.LBB0_56
.LBB0_25:
	movq	%rdx, 8(%rsp)
	imulq	%rdi, %rdx
	movq	-24(%rsp), %rsi
	leaq	(%rsi,%rdx,8), %r12
	cmpq	$1, %rbp
	jne	.LBB0_27
	xorl	%esi, %esi
	jmp	.LBB0_42
	.p2align	4
.LBB0_27:
	movq	-96(%rsp), %r9
	movq	-80(%rsp), %rbp
	movq	-104(%rsp), %r13
	movq	-88(%rsp), %rdx
	xorl	%esi, %esi
	jmp	.LBB0_28
	.p2align	4
.LBB0_40:
	addq	$2, %rsi
	movq	16(%rsp), %rdi
	addq	%rdi, %rdx
	addq	%rdi, %r13
	addq	%rdi, %rbp
	addq	%rdi, %r9
	cmpq	-64(%rsp), %rsi
	je	.LBB0_41
.LBB0_28:
	leaq	(%rsi,%r14), %rdi
	vmovsd	(%r12,%rdi,8), %xmm0
	vmovsd	8(%r12,%rdi,8), %xmm1
	cmpq	$4, %r8
	jae	.LBB0_30
	xorl	%r11d, %r11d
	jmp	.LBB0_39
	.p2align	4
.LBB0_30:
	cmpq	$16, %r8
	jae	.LBB0_32
	xorl	%edi, %edi
	jmp	.LBB0_36
	.p2align	4
.LBB0_32:
	vbroadcastsd	%xmm0, %ymm2
	vbroadcastsd	%xmm1, %ymm3
	xorl	%edi, %edi
	movq	-120(%rsp), %r11
	.p2align	4
.LBB0_33:
	vmovupd	-96(%r13,%rdi,8), %ymm4
	vmovupd	-64(%r13,%rdi,8), %ymm5
	vmovupd	-32(%r13,%rdi,8), %ymm6
	vmovupd	(%r13,%rdi,8), %ymm7
	vfmadd213pd	-96(%rax,%rdi,8), %ymm2, %ymm4
	vfmadd213pd	-64(%rax,%rdi,8), %ymm2, %ymm5
	vfmadd213pd	-32(%rax,%rdi,8), %ymm2, %ymm6
	vfmadd213pd	(%rax,%rdi,8), %ymm2, %ymm7
	vfmadd231pd	-96(%rdx,%rdi,8), %ymm3, %ymm4
	vfmadd231pd	-64(%rdx,%rdi,8), %ymm3, %ymm5
	vfmadd231pd	-32(%rdx,%rdi,8), %ymm3, %ymm6
	vfmadd231pd	(%rdx,%rdi,8), %ymm3, %ymm7
	vmovupd	%ymm4, -96(%rax,%rdi,8)
	vmovupd	%ymm5, -64(%rax,%rdi,8)
	vmovupd	%ymm6, -32(%rax,%rdi,8)
	vmovupd	%ymm7, (%rax,%rdi,8)
	addq	$16, %rdi
	cmpq	%rdi, %r11
	jne	.LBB0_33
	cmpq	%r11, %r8
	je	.LBB0_40
	movq	-120(%rsp), %r11
	movq	%r11, %rdi
	testb	$12, %r8b
	je	.LBB0_39
.LBB0_36:
	vbroadcastsd	%xmm0, %ymm2
	vbroadcastsd	%xmm1, %ymm3
	.p2align	4
.LBB0_37:
	vmovupd	(%r9,%rdi,8), %ymm4
	vfmadd213pd	(%r10,%rdi,8), %ymm2, %ymm4
	vfmadd231pd	(%rbp,%rdi,8), %ymm3, %ymm4
	vmovupd	%ymm4, (%r10,%rdi,8)
	addq	$4, %rdi
	cmpq	%rdi, %rbx
	jne	.LBB0_37
	movq	%rbx, %r11
	cmpq	%rbx, %r8
	je	.LBB0_40
	.p2align	4
.LBB0_39:
	vmovsd	(%r9,%r11,8), %xmm2
	vfmadd213sd	(%r10,%r11,8), %xmm0, %xmm2
	vfmadd231sd	(%rbp,%r11,8), %xmm1, %xmm2
	vmovsd	%xmm2, (%r10,%r11,8)
	incq	%r11
	cmpq	%r11, %r8
	jne	.LBB0_39
	jmp	.LBB0_40
	.p2align	4
.LBB0_41:
	testb	$1, %cl
	movq	-32(%rsp), %rdi
	movq	-120(%rsp), %r11
	movq	-40(%rsp), %r13
	movq	-48(%rsp), %rbp
	je	.LBB0_55
.LBB0_42:
	leaq	(%rsi,%r14), %rdx
	vmovsd	(%r12,%rdx,8), %xmm0
	cmpq	$4, %r8
	jae	.LBB0_44
	xorl	%edx, %edx
	jmp	.LBB0_53
	.p2align	4
.LBB0_44:
	cmpq	$16, %r8
	jae	.LBB0_46
	xorl	%r9d, %r9d
	jmp	.LBB0_50
.LBB0_46:
	vbroadcastsd	%xmm0, %ymm1
	leaq	(%rsi,%r13), %rdx
	imulq	%r15, %rdx
	addq	(%rsp), %rdx
	xorl	%r9d, %r9d
	.p2align	4
.LBB0_47:
	vmovupd	-96(%rdx,%r9,8), %ymm2
	vmovupd	-64(%rdx,%r9,8), %ymm3
	vmovupd	-32(%rdx,%r9,8), %ymm4
	vmovupd	(%rdx,%r9,8), %ymm5
	vfmadd213pd	-96(%rax,%r9,8), %ymm1, %ymm2
	vfmadd213pd	-64(%rax,%r9,8), %ymm1, %ymm3
	vfmadd213pd	-32(%rax,%r9,8), %ymm1, %ymm4
	vfmadd213pd	(%rax,%r9,8), %ymm1, %ymm5
	vmovupd	%ymm2, -96(%rax,%r9,8)
	vmovupd	%ymm3, -64(%rax,%r9,8)
	vmovupd	%ymm4, -32(%rax,%r9,8)
	vmovupd	%ymm5, (%rax,%r9,8)
	addq	$16, %r9
	cmpq	%r9, %r11
	jne	.LBB0_47
	cmpq	%r11, %r8
	je	.LBB0_55
	movq	%r11, %r9
	movq	%r11, %rdx
	testb	$12, %r8b
	je	.LBB0_53
.LBB0_50:
	vbroadcastsd	%xmm0, %ymm1
	leaq	(%rsi,%r13), %rdx
	imulq	%r15, %rdx
	addq	-128(%rsp), %rdx
	.p2align	4
.LBB0_51:
	vmovupd	(%rdx,%r9,8), %ymm2
	vfmadd213pd	(%r10,%r9,8), %ymm1, %ymm2
	vmovupd	%ymm2, (%r10,%r9,8)
	addq	$4, %r9
	cmpq	%r9, %rbx
	jne	.LBB0_51
	movq	%rbx, %rdx
	cmpq	%rbx, %r8
	je	.LBB0_55
.LBB0_53:
	addq	%r13, %rsi
	imulq	%r15, %rsi
	addq	-128(%rsp), %rsi
	.p2align	4
.LBB0_54:
	vmovsd	(%rsi,%rdx,8), %xmm1
	vfmadd213sd	(%r10,%rdx,8), %xmm0, %xmm1
	vmovsd	%xmm1, (%r10,%rdx,8)
	incq	%rdx
	cmpq	%rdx, %r8
	jne	.LBB0_54
	jmp	.LBB0_55
.LBB0_57:
	testq	%r8, %r8
	jle	.LBB0_93
	movabsq	$9223372036854775792, %rsi
	movq	%r8, %rcx
	andq	%rsi, %rcx
	orq	$12, %rsi
	andq	%r8, %rsi
	leaq	(,%rdi,8), %r13
	movq	-128(%rsp), %rdx
	leaq	(%rdx,%rdi,8), %rax
	addq	$96, %rax
	movq	%rax, -80(%rsp)
	movq	%rdi, %rax
	shlq	$10, %rax
	movq	%rax, -16(%rsp)
	movq	%rdi, %r11
	shlq	$4, %r11
	movq	-112(%rsp), %rax
	addq	$96, %rax
	movq	%rax, -56(%rsp)
	leaq	96(%rdx), %rax
	leaq	(%rdx,%rdi,8), %r9
	movq	%r9, -88(%rsp)
	xorl	%ebx, %ebx
	movq	$0, -120(%rsp)
	movq	%rdx, -96(%rsp)
	movq	%rax, -48(%rsp)
	movq	%rax, -104(%rsp)
	movq	%rdi, %r10
	movq	%r13, -40(%rsp)
	jmp	.LBB0_59
	.p2align	4
.LBB0_92:
	addq	$-128, %r10
	movq	-16(%rsp), %rax
	addq	%rax, -80(%rsp)
	addq	%rax, -104(%rsp)
	addq	%rax, -88(%rsp)
	addq	%rax, -96(%rsp)
	subq	$-128, -120(%rsp)
	movq	(%rsp), %rax
	cmpq	-8(%rsp), %rax
	leaq	1(%rax), %rbx
	je	.LBB0_93
.LBB0_59:
	cmpq	$128, %r10
	movl	$128, %eax
	cmovlq	%r10, %rax
	movq	%rax, -72(%rsp)
	movq	%rbx, (%rsp)
	shlq	$7, %rbx
	cmpq	%rbx, %rdi
	jle	.LBB0_92
	movq	-72(%rsp), %rax
	andq	$-2, %rax
	movq	%rax, -64(%rsp)
	movq	-112(%rsp), %r9
	movq	-56(%rsp), %r15
	xorl	%eax, %eax
	movq	%r10, 8(%rsp)
	jmp	.LBB0_61
	.p2align	4
.LBB0_91:
	movq	16(%rsp), %rax
	incq	%rax
	addq	%r13, %r15
	addq	%r13, %r9
	cmpq	%rdi, %rax
	movq	8(%rsp), %r10
	je	.LBB0_92
.LBB0_61:
	movq	%rax, 16(%rsp)
	imulq	%rdi, %rax
	movq	-24(%rsp), %rdx
	leaq	(%rdx,%rax,8), %r12
	cmpq	$1, %r10
	jne	.LBB0_63
	xorl	%r14d, %r14d
	jmp	.LBB0_78
	.p2align	4
.LBB0_63:
	movq	-96(%rsp), %rdi
	movq	-88(%rsp), %r10
	movq	-104(%rsp), %r13
	movq	-80(%rsp), %rdx
	xorl	%r14d, %r14d
	jmp	.LBB0_64
	.p2align	4
.LBB0_76:
	addq	$2, %r14
	addq	%r11, %rdx
	addq	%r11, %r13
	addq	%r11, %r10
	addq	%r11, %rdi
	cmpq	-64(%rsp), %r14
	je	.LBB0_77
.LBB0_64:
	leaq	(%r14,%rbx), %rax
	vmovsd	(%r12,%rax,8), %xmm0
	vmovsd	8(%r12,%rax,8), %xmm1
	cmpq	$4, %r8
	jae	.LBB0_66
	xorl	%eax, %eax
	jmp	.LBB0_75
	.p2align	4
.LBB0_66:
	cmpq	$16, %r8
	jae	.LBB0_68
	xorl	%ebp, %ebp
	jmp	.LBB0_72
	.p2align	4
.LBB0_68:
	vbroadcastsd	%xmm0, %ymm2
	vbroadcastsd	%xmm1, %ymm3
	xorl	%ebp, %ebp
	.p2align	4
.LBB0_69:
	vmovupd	-96(%r13,%rbp,8), %ymm4
	vmovupd	-64(%r13,%rbp,8), %ymm5
	vmovupd	-32(%r13,%rbp,8), %ymm6
	vmovupd	(%r13,%rbp,8), %ymm7
	vfmadd213pd	-96(%r15,%rbp,8), %ymm2, %ymm4
	vfmadd213pd	-64(%r15,%rbp,8), %ymm2, %ymm5
	vfmadd213pd	-32(%r15,%rbp,8), %ymm2, %ymm6
	vfmadd213pd	(%r15,%rbp,8), %ymm2, %ymm7
	vfmadd231pd	-96(%rdx,%rbp,8), %ymm3, %ymm4
	vfmadd231pd	-64(%rdx,%rbp,8), %ymm3, %ymm5
	vfmadd231pd	-32(%rdx,%rbp,8), %ymm3, %ymm6
	vfmadd231pd	(%rdx,%rbp,8), %ymm3, %ymm7
	vmovupd	%ymm4, -96(%r15,%rbp,8)
	vmovupd	%ymm5, -64(%r15,%rbp,8)
	vmovupd	%ymm6, -32(%r15,%rbp,8)
	vmovupd	%ymm7, (%r15,%rbp,8)
	addq	$16, %rbp
	cmpq	%rbp, %rcx
	jne	.LBB0_69
	cmpq	%rcx, %r8
	je	.LBB0_76
	movq	%rcx, %rbp
	movq	%rcx, %rax
	testb	$12, %r8b
	je	.LBB0_75
.LBB0_72:
	vbroadcastsd	%xmm0, %ymm2
	vbroadcastsd	%xmm1, %ymm3
	.p2align	4
.LBB0_73:
	vmovupd	(%rdi,%rbp,8), %ymm4
	vfmadd213pd	(%r9,%rbp,8), %ymm2, %ymm4
	vfmadd231pd	(%r10,%rbp,8), %ymm3, %ymm4
	vmovupd	%ymm4, (%r9,%rbp,8)
	addq	$4, %rbp
	cmpq	%rbp, %rsi
	jne	.LBB0_73
	movq	%rsi, %rax
	cmpq	%rsi, %r8
	je	.LBB0_76
	.p2align	4
.LBB0_75:
	vmovsd	(%rdi,%rax,8), %xmm2
	vfmadd213sd	(%r9,%rax,8), %xmm0, %xmm2
	vfmadd231sd	(%r10,%rax,8), %xmm1, %xmm2
	vmovsd	%xmm2, (%r9,%rax,8)
	incq	%rax
	cmpq	%rax, %r8
	jne	.LBB0_75
	jmp	.LBB0_76
	.p2align	4
.LBB0_77:
	testb	$1, -72(%rsp)
	movq	-32(%rsp), %rdi
	movq	-40(%rsp), %r13
	je	.LBB0_91
.LBB0_78:
	leaq	(%r14,%rbx), %rax
	vmovsd	(%r12,%rax,8), %xmm0
	cmpq	$4, %r8
	jae	.LBB0_80
	xorl	%edx, %edx
	jmp	.LBB0_89
	.p2align	4
.LBB0_80:
	cmpq	$16, %r8
	jae	.LBB0_82
	xorl	%r10d, %r10d
	jmp	.LBB0_86
.LBB0_82:
	vbroadcastsd	%xmm0, %ymm1
	movq	-120(%rsp), %rax
	leaq	(%rax,%r14), %rdx
	imulq	%r13, %rdx
	addq	-48(%rsp), %rdx
	xorl	%eax, %eax
	.p2align	4
.LBB0_83:
	vmovupd	-96(%rdx,%rax,8), %ymm2
	vmovupd	-64(%rdx,%rax,8), %ymm3
	vmovupd	-32(%rdx,%rax,8), %ymm4
	vmovupd	(%rdx,%rax,8), %ymm5
	vfmadd213pd	-96(%r15,%rax,8), %ymm1, %ymm2
	vfmadd213pd	-64(%r15,%rax,8), %ymm1, %ymm3
	vfmadd213pd	-32(%r15,%rax,8), %ymm1, %ymm4
	vfmadd213pd	(%r15,%rax,8), %ymm1, %ymm5
	vmovupd	%ymm2, -96(%r15,%rax,8)
	vmovupd	%ymm3, -64(%r15,%rax,8)
	vmovupd	%ymm4, -32(%r15,%rax,8)
	vmovupd	%ymm5, (%r15,%rax,8)
	addq	$16, %rax
	cmpq	%rax, %rcx
	jne	.LBB0_83
	cmpq	%rcx, %r8
	je	.LBB0_91
	movq	%rcx, %r10
	movq	%rcx, %rdx
	testb	$12, %r8b
	je	.LBB0_89
.LBB0_86:
	vbroadcastsd	%xmm0, %ymm1
	movq	-120(%rsp), %rax
	addq	%r14, %rax
	imulq	%r13, %rax
	addq	-128(%rsp), %rax
	.p2align	4
.LBB0_87:
	vmovupd	(%rax,%r10,8), %ymm2
	vfmadd213pd	(%r9,%r10,8), %ymm1, %ymm2
	vmovupd	%ymm2, (%r9,%r10,8)
	addq	$4, %r10
	cmpq	%r10, %rsi
	jne	.LBB0_87
	movq	%rsi, %rdx
	cmpq	%rsi, %r8
	je	.LBB0_91
.LBB0_89:
	addq	-120(%rsp), %r14
	imulq	%r13, %r14
	addq	-128(%rsp), %r14
	.p2align	4
.LBB0_90:
	vmovsd	(%r14,%rdx,8), %xmm1
	vfmadd213sd	(%r9,%rdx,8), %xmm0, %xmm1
	vmovsd	%xmm1, (%r9,%rdx,8)
	incq	%rdx
	cmpq	%rdx, %r8
	jne	.LBB0_90
	jmp	.LBB0_91
.LBB0_3:
	addq	$96, -112(%rsp)
	leaq	(,%rdi,8), %rax
	addq	$96, -128(%rsp)
	movq	%rdi, %rcx
	shlq	$10, %rcx
	movq	%rcx, -64(%rsp)
	xorl	%edx, %edx
	movq	%rdi, %rsi
	jmp	.LBB0_4
	.p2align	4
.LBB0_13:
	addq	$-128, %rsi
	movq	-64(%rsp), %rcx
	addq	%rcx, -128(%rsp)
	cmpq	-8(%rsp), %rdx
	leaq	1(%rdx), %rdx
	je	.LBB0_93
.LBB0_4:
	cmpq	$128, %rsi
	movl	$128, %ecx
	cmovlq	%rsi, %rcx
	movq	%rdx, %r8
	shlq	$7, %r8
	cmpq	%r8, %rdi
	jle	.LBB0_13
	movq	-128(%rsp), %r9
	movq	-112(%rsp), %r10
	xorl	%r11d, %r11d
	.p2align	4
.LBB0_6:
	movq	%r10, %rbx
	xorl	%r14d, %r14d
	.p2align	4
.LBB0_7:
	movq	%r14, %r15
	imulq	%rdi, %r15
	movq	-24(%rsp), %r12
	leaq	(%r12,%r15,8), %r15
	movq	%r9, %r12
	xorl	%r13d, %r13d
	.p2align	4
.LBB0_8:
	leaq	(%r8,%r13), %rbp
	vbroadcastsd	(%r15,%rbp,8), %ymm0
	xorl	%ebp, %ebp
	.p2align	4
.LBB0_9:
	vmovupd	-96(%r12,%rbp,8), %ymm1
	vmovupd	-64(%r12,%rbp,8), %ymm2
	vmovupd	-32(%r12,%rbp,8), %ymm3
	vmovupd	(%r12,%rbp,8), %ymm4
	vfmadd213pd	-96(%rbx,%rbp,8), %ymm0, %ymm1
	vfmadd213pd	-64(%rbx,%rbp,8), %ymm0, %ymm2
	vfmadd213pd	-32(%rbx,%rbp,8), %ymm0, %ymm3
	vfmadd213pd	(%rbx,%rbp,8), %ymm0, %ymm4
	vmovupd	%ymm1, -96(%rbx,%rbp,8)
	vmovupd	%ymm2, -64(%rbx,%rbp,8)
	vmovupd	%ymm3, -32(%rbx,%rbp,8)
	vmovupd	%ymm4, (%rbx,%rbp,8)
	addq	$16, %rbp
	cmpq	$512, %rbp
	jne	.LBB0_9
	incq	%r13
	addq	%rax, %r12
	cmpq	%rcx, %r13
	jne	.LBB0_8
	incq	%r14
	addq	%rax, %rbx
	movq	-32(%rsp), %rdi
	cmpq	%rdi, %r14
	jne	.LBB0_7
	addq	$4096, %r10
	addq	$4096, %r9
	cmpq	-72(%rsp), %r11
	leaq	1(%r11), %r11
	jne	.LBB0_6
	jmp	.LBB0_13
.LBB0_93:
	addq	$48, %rsp
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%r15
	popq	%rbp
	vzeroupper
	retq
.Lfunc_end0:
	.size	k_dgemm, .Lfunc_end0-k_dgemm

	.section	".note.GNU-stack","",@progbits
