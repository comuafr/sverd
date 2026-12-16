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
	subq	$88, %rsp
	movq	%rsi, -128(%rsp)
	movq	%rcx, %rsi
	movq	%rdx, -112(%rsp)
	leaq	255(%rdi), %rcx
	testq	%rdi, %rdi
	cmovnsq	%rdi, %rcx
	jle	.LBB0_111
	movq	%rcx, %r13
	andq	$-256, %r13
	movq	%rdi, %r8
	leaq	-1(%rdi), %rbp
	movq	%rdi, -72(%rsp)
	subq	%r13, %r8
	movq	%rbp, -32(%rsp)
	cmpq	$256, %rdi
	jb	.LBB0_79
	addq	$-256, %r13
	movq	%rbp, %rax
	shrq	$8, %rax
	movabsq	$9223372036854775776, %r12
	shrq	$8, %r13
	movq	%rax, -8(%rsp)
	movq	%r13, -64(%rsp)
	testq	%r8, %r8
	jle	.LBB0_8
	leaq	30(%r12), %rax
	movq	%r8, %r15
	andq	%r12, %r15
	addq	$28, %r12
	sarq	$8, %rcx
	movq	%rdi, %rdx
	shlq	$4, %rdx
	leaq	192(%rsi), %r9
	leaq	192(%rsi,%rdi,8), %r11
	leaq	(,%rdi,8), %r10
	xorl	%ebx, %ebx
	movq	$0, -96(%rsp)
	andq	%r8, %r12
	shlq	$11, %rcx
	movq	%rdx, -80(%rsp)
	movq	%r9, 56(%rsp)
	movq	%rdi, %r9
	shlq	$11, %r9
	andq	%rdi, %rax
	movq	%r12, -104(%rsp)
	movq	-128(%rsp), %r12
	movq	%r9, 64(%rsp)
	leaq	128(%rsi), %r9
	leaq	192(%rsi,%rcx), %r14
	movq	%r11, 48(%rsp)
	addq	%rcx, %rsi
	movq	%rax, -56(%rsp)
	movq	%r9, 40(%rsp)
	movq	%rsi, -24(%rsp)
	movq	%r14, 32(%rsp)
	leaq	192(%r12), %rdx
	leaq	192(%r12,%rcx), %r11
	movq	%rdx, -16(%rsp)
	leaq	(%rcx,%rdi,8), %rdx
	addq	%r12, %rcx
	movq	%rcx, -48(%rsp)
	movq	%rcx, 8(%rsp)
	movq	%r11, 80(%rsp)
	movq	%r11, (%rsp)
	movq	%rdi, %r11
	leaq	192(%r12,%rdx), %r9
	addq	%r12, %rdx
	movq	%rdx, 24(%rsp)
	movq	%r9, 16(%rsp)
	movq	%rdi, %r9
	jmp	.LBB0_4
	.p2align	4
.LBB0_78:
	movq	64(%rsp), %rax
	addq	$256, -96(%rsp)
	addq	$-256, %r9
	addq	%rax, -16(%rsp)
	addq	%rax, 16(%rsp)
	addq	%rax, (%rsp)
	addq	%rax, 24(%rsp)
	addq	%rax, 8(%rsp)
	movq	72(%rsp), %rax
	leaq	1(%rax), %rbx
	cmpq	-8(%rsp), %rax
	je	.LBB0_111
.LBB0_4:
	cmpq	$256, %r9
	movl	$256, %r12d
	movq	%rbx, 72(%rsp)
	cmovlq	%r9, %r12
	shlq	$8, %rbx
	cmpq	%rbx, %r11
	jle	.LBB0_78
	movq	%r9, -40(%rsp)
	movq	40(%rsp), %rax
	movq	48(%rsp), %r14
	movq	-16(%rsp), %rcx
	movq	56(%rsp), %r9
	movq	%rax, -88(%rsp)
	xorl	%eax, %eax
	jmp	.LBB0_6
	.p2align	4
.LBB0_64:
	movq	-120(%rsp), %r14
	movq	-128(%rsp), %rax
	addq	$2048, -88(%rsp)
	addq	$2048, %r9
	addq	$2048, %rcx
	addq	$2048, %r14
	cmpq	%r13, %rax
	leaq	1(%rax), %rax
	je	.LBB0_65
.LBB0_6:
	movq	%rax, -128(%rsp)
	movq	%r14, -120(%rsp)
	testq	%rbp, %rbp
	je	.LBB0_7
	movq	%r9, %r13
	xorl	%edx, %edx
	.p2align	4
.LBB0_50:
	movq	-112(%rsp), %rsi
	movq	%rdx, %rax
	imulq	%r11, %rax
	leaq	(%rsi,%rax,8), %rbp
	movq	%rcx, %rsi
	xorl	%eax, %eax
	.p2align	4
.LBB0_51:
	leaq	(%rax,%rbx), %rdi
	vbroadcastsd	(%rbp,%rdi,8), %zmm0
	xorl	%edi, %edi
	.p2align	4
.LBB0_52:
	vmovupd	-192(%rsi,%rdi,8), %zmm1
	vmovupd	-128(%rsi,%rdi,8), %zmm2
	vmovupd	-64(%rsi,%rdi,8), %zmm3
	vmovupd	(%rsi,%rdi,8), %zmm4
	vfmadd213pd	-192(%r13,%rdi,8), %zmm0, %zmm1
	vfmadd213pd	-128(%r13,%rdi,8), %zmm0, %zmm2
	vfmadd213pd	-64(%r13,%rdi,8), %zmm0, %zmm3
	vfmadd213pd	(%r13,%rdi,8), %zmm0, %zmm4
	vmovupd	%zmm1, -192(%r13,%rdi,8)
	vmovupd	%zmm2, -128(%r13,%rdi,8)
	vmovupd	%zmm3, -64(%r13,%rdi,8)
	vmovupd	%zmm4, (%r13,%rdi,8)
	addq	$32, %rdi
	cmpq	$256, %rdi
	jne	.LBB0_52
	incq	%rax
	addq	%r10, %rsi
	cmpq	%r12, %rax
	jne	.LBB0_51
	movq	-112(%rsp), %rsi
	leaq	1(%rdx), %rax
	imulq	%r11, %rax
	leaq	(%rsi,%rax,8), %rbp
	movq	%rcx, %rsi
	xorl	%eax, %eax
	.p2align	4
.LBB0_55:
	leaq	(%rax,%rbx), %rdi
	vbroadcastsd	(%rbp,%rdi,8), %zmm0
	xorl	%edi, %edi
	.p2align	4
.LBB0_56:
	vmovupd	-192(%rsi,%rdi,8), %zmm1
	vmovupd	-128(%rsi,%rdi,8), %zmm2
	vmovupd	-64(%rsi,%rdi,8), %zmm3
	vmovupd	(%rsi,%rdi,8), %zmm4
	vfmadd213pd	-192(%r14,%rdi,8), %zmm0, %zmm1
	vfmadd213pd	-128(%r14,%rdi,8), %zmm0, %zmm2
	vfmadd213pd	-64(%r14,%rdi,8), %zmm0, %zmm3
	vfmadd213pd	(%r14,%rdi,8), %zmm0, %zmm4
	vmovupd	%zmm1, -192(%r14,%rdi,8)
	vmovupd	%zmm2, -128(%r14,%rdi,8)
	vmovupd	%zmm3, -64(%r14,%rdi,8)
	vmovupd	%zmm4, (%r14,%rdi,8)
	addq	$32, %rdi
	cmpq	$256, %rdi
	jne	.LBB0_56
	incq	%rax
	addq	%r10, %rsi
	cmpq	%r12, %rax
	jne	.LBB0_55
	movq	-80(%rsp), %rax
	addq	$2, %rdx
	addq	%rax, %r13
	addq	%rax, %r14
	cmpq	-56(%rsp), %rdx
	jne	.LBB0_50
	movq	-32(%rsp), %rbp
	movq	-64(%rsp), %r13
	testb	$1, %r11b
	je	.LBB0_64
	jmp	.LBB0_60
	.p2align	4
.LBB0_7:
	xorl	%edx, %edx
.LBB0_60:
	movq	-112(%rsp), %rax
	movq	%r10, %r14
	imulq	%rdx, %r14
	imulq	%r11, %rdx
	addq	-88(%rsp), %r14
	movq	%rcx, %rsi
	leaq	(%rax,%rdx,8), %rdx
	xorl	%eax, %eax
	.p2align	4
.LBB0_61:
	leaq	(%rax,%rbx), %rdi
	vbroadcastsd	(%rdx,%rdi,8), %zmm0
	xorl	%edi, %edi
	.p2align	4
.LBB0_62:
	vmovupd	-192(%rsi,%rdi,8), %zmm1
	vmovupd	-128(%rsi,%rdi,8), %zmm2
	vmovupd	-64(%rsi,%rdi,8), %zmm3
	vmovupd	(%rsi,%rdi,8), %zmm4
	vfmadd213pd	-128(%r14,%rdi,8), %zmm0, %zmm1
	vfmadd213pd	-64(%r14,%rdi,8), %zmm0, %zmm2
	vfmadd213pd	(%r14,%rdi,8), %zmm0, %zmm3
	vfmadd213pd	64(%r14,%rdi,8), %zmm0, %zmm4
	vmovupd	%zmm1, -128(%r14,%rdi,8)
	vmovupd	%zmm2, -64(%r14,%rdi,8)
	vmovupd	%zmm3, (%r14,%rdi,8)
	vmovupd	%zmm4, 64(%r14,%rdi,8)
	addq	$32, %rdi
	cmpq	$256, %rdi
	jne	.LBB0_62
	incq	%rax
	addq	%r10, %rsi
	cmpq	%r12, %rax
	jne	.LBB0_61
	jmp	.LBB0_64
	.p2align	4
.LBB0_65:
	movq	-24(%rsp), %rcx
	movq	32(%rsp), %rsi
	movq	-40(%rsp), %r9
	movq	%r12, %rax
	andq	$-2, %rax
	xorl	%edi, %edi
	movq	%rax, -120(%rsp)
	jmp	.LBB0_30
	.p2align	4
.LBB0_77:
	movq	-40(%rsp), %r9
	incq	%rdi
	addq	%r10, %rsi
	addq	%r10, %rcx
	cmpq	%r11, %rdi
	je	.LBB0_78
.LBB0_30:
	movq	-112(%rsp), %rdx
	movq	%rdi, %rax
	imulq	%r11, %rax
	leaq	(%rdx,%rax,8), %r14
	cmpq	$1, %r9
	jne	.LBB0_32
	xorl	%r9d, %r9d
	jmp	.LBB0_47
	.p2align	4
.LBB0_32:
	movq	8(%rsp), %rax
	movq	24(%rsp), %rbp
	movq	(%rsp), %r13
	movq	16(%rsp), %rdx
	xorl	%r9d, %r9d
	movq	%rdi, -128(%rsp)
	jmp	.LBB0_33
	.p2align	4
.LBB0_45:
	movq	-80(%rsp), %rdi
	movq	-72(%rsp), %r11
	addq	$2, %r9
	addq	%rdi, %rdx
	addq	%rdi, %r13
	addq	%rdi, %rbp
	addq	%rdi, %rax
	cmpq	-120(%rsp), %r9
	je	.LBB0_46
.LBB0_33:
	leaq	(%r9,%rbx), %rdi
	vmovsd	(%r14,%rdi,8), %xmm0
	vmovsd	8(%r14,%rdi,8), %xmm1
	cmpq	$4, %r8
	jae	.LBB0_36
	xorl	%r11d, %r11d
	jmp	.LBB0_35
	.p2align	4
.LBB0_36:
	cmpq	$32, %r8
	jae	.LBB0_38
	xorl	%edi, %edi
	jmp	.LBB0_42
	.p2align	4
.LBB0_38:
	vbroadcastsd	%xmm0, %zmm2
	vbroadcastsd	%xmm1, %zmm3
	xorl	%edi, %edi
	.p2align	4
.LBB0_39:
	vmovupd	-192(%r13,%rdi,8), %zmm4
	vmovupd	-128(%r13,%rdi,8), %zmm5
	vmovupd	-64(%r13,%rdi,8), %zmm6
	vmovupd	(%r13,%rdi,8), %zmm7
	vfmadd213pd	-192(%rsi,%rdi,8), %zmm2, %zmm4
	vfmadd213pd	-128(%rsi,%rdi,8), %zmm2, %zmm5
	vfmadd213pd	-64(%rsi,%rdi,8), %zmm2, %zmm6
	vfmadd213pd	(%rsi,%rdi,8), %zmm2, %zmm7
	vfmadd231pd	-192(%rdx,%rdi,8), %zmm3, %zmm4
	vfmadd231pd	-128(%rdx,%rdi,8), %zmm3, %zmm5
	vfmadd231pd	-64(%rdx,%rdi,8), %zmm3, %zmm6
	vfmadd231pd	(%rdx,%rdi,8), %zmm3, %zmm7
	vmovupd	%zmm4, -192(%rsi,%rdi,8)
	vmovupd	%zmm5, -128(%rsi,%rdi,8)
	vmovupd	%zmm6, -64(%rsi,%rdi,8)
	vmovupd	%zmm7, (%rsi,%rdi,8)
	addq	$32, %rdi
	cmpq	%rdi, %r15
	jne	.LBB0_39
	cmpq	%r15, %r8
	je	.LBB0_45
	movq	%r15, %rdi
	movq	%r15, %r11
	testb	$28, %r8b
	je	.LBB0_35
.LBB0_42:
	movq	-104(%rsp), %r11
	vbroadcastsd	%xmm0, %ymm2
	vbroadcastsd	%xmm1, %ymm3
	.p2align	4
.LBB0_43:
	vmovupd	(%rax,%rdi,8), %ymm4
	vfmadd213pd	(%rcx,%rdi,8), %ymm2, %ymm4
	vfmadd231pd	(%rbp,%rdi,8), %ymm3, %ymm4
	vmovupd	%ymm4, (%rcx,%rdi,8)
	addq	$4, %rdi
	cmpq	%rdi, %r11
	jne	.LBB0_43
	jmp	.LBB0_44
	.p2align	4
.LBB0_35:
	vmovsd	(%rax,%r11,8), %xmm2
	vfmadd213sd	(%rcx,%r11,8), %xmm0, %xmm2
	vfmadd231sd	(%rbp,%r11,8), %xmm1, %xmm2
	vmovsd	%xmm2, (%rcx,%r11,8)
	incq	%r11
.LBB0_44:
	cmpq	%r11, %r8
	jne	.LBB0_35
	jmp	.LBB0_45
	.p2align	4
.LBB0_46:
	movq	-32(%rsp), %rbp
	movq	-64(%rsp), %r13
	movq	-128(%rsp), %rdi
	testb	$1, %r12b
	je	.LBB0_77
.LBB0_47:
	leaq	(%r9,%rbx), %rax
	vmovsd	(%r14,%rax,8), %xmm0
	cmpq	$4, %r8
	jae	.LBB0_66
	xorl	%eax, %eax
	jmp	.LBB0_75
	.p2align	4
.LBB0_66:
	cmpq	$32, %r8
	jae	.LBB0_68
	xorl	%edx, %edx
	jmp	.LBB0_72
.LBB0_68:
	movq	-96(%rsp), %rax
	vbroadcastsd	%xmm0, %zmm1
	xorl	%edx, %edx
	addq	%r9, %rax
	imulq	%r10, %rax
	addq	80(%rsp), %rax
	.p2align	4
.LBB0_69:
	vmovupd	-192(%rax,%rdx,8), %zmm2
	vmovupd	-128(%rax,%rdx,8), %zmm3
	vmovupd	-64(%rax,%rdx,8), %zmm4
	vmovupd	(%rax,%rdx,8), %zmm5
	vfmadd213pd	-192(%rsi,%rdx,8), %zmm1, %zmm2
	vfmadd213pd	-128(%rsi,%rdx,8), %zmm1, %zmm3
	vfmadd213pd	-64(%rsi,%rdx,8), %zmm1, %zmm4
	vfmadd213pd	(%rsi,%rdx,8), %zmm1, %zmm5
	vmovupd	%zmm2, -192(%rsi,%rdx,8)
	vmovupd	%zmm3, -128(%rsi,%rdx,8)
	vmovupd	%zmm4, -64(%rsi,%rdx,8)
	vmovupd	%zmm5, (%rsi,%rdx,8)
	addq	$32, %rdx
	cmpq	%rdx, %r15
	jne	.LBB0_69
	cmpq	%r15, %r8
	je	.LBB0_77
	movq	%r15, %rdx
	movq	%r15, %rax
	testb	$28, %r8b
	je	.LBB0_75
.LBB0_72:
	movq	-96(%rsp), %rax
	movq	%rdi, %r14
	movq	-104(%rsp), %rdi
	vbroadcastsd	%xmm0, %ymm1
	addq	%r9, %rax
	imulq	%r10, %rax
	addq	-48(%rsp), %rax
	.p2align	4
.LBB0_73:
	vmovupd	(%rax,%rdx,8), %ymm2
	vfmadd213pd	(%rcx,%rdx,8), %ymm1, %ymm2
	vmovupd	%ymm2, (%rcx,%rdx,8)
	addq	$4, %rdx
	cmpq	%rdx, %rdi
	jne	.LBB0_73
	movq	%rdi, %rax
	cmpq	%rdi, %r8
	movq	%r14, %rdi
	je	.LBB0_77
.LBB0_75:
	addq	-96(%rsp), %r9
	imulq	%r10, %r9
	addq	-48(%rsp), %r9
	.p2align	4
.LBB0_76:
	vmovsd	(%r9,%rax,8), %xmm1
	vfmadd213sd	(%rcx,%rax,8), %xmm0, %xmm1
	vmovsd	%xmm1, (%rcx,%rax,8)
	incq	%rax
	cmpq	%rax, %r8
	jne	.LBB0_76
	jmp	.LBB0_77
.LBB0_79:
	testq	%r8, %r8
	jle	.LBB0_111
	movq	-128(%rsp), %r14
	leaq	(,%rdi,8), %rdx
	movl	%edi, %eax
	andl	$254, %eax
	movabsq	$9223372036854775776, %rcx
	movq	%r8, %r9
	movq	%rdi, %r11
	shlq	$4, %r11
	leaq	192(%rsi), %rbx
	xorl	%r15d, %r15d
	movq	%rax, -80(%rsp)
	andq	%rcx, %r9
	orq	$28, %rcx
	movq	%rdx, -120(%rsp)
	andq	%r8, %rcx
	leaq	192(%r14,%rdi,8), %rdx
	leaq	(%r14,%rdi,8), %rax
	leaq	192(%r14), %r10
	movq	%r10, -104(%rsp)
	movq	%rdx, -88(%rsp)
	movq	%rax, -64(%rsp)
	jmp	.LBB0_81
	.p2align	4
.LBB0_110:
	movq	-120(%rsp), %rax
	movq	-72(%rsp), %rdi
	incq	%r15
	addq	%rax, %r14
	addq	%rax, %rbx
	movq	%r14, %rsi
	cmpq	%rdi, %r15
	je	.LBB0_111
.LBB0_81:
	movq	-112(%rsp), %rax
	movq	%r15, %rdx
	imulq	%rdi, %rdx
	leaq	(%rax,%rdx,8), %r10
	movq	%rsi, %rax
	testq	%rbp, %rbp
	je	.LBB0_82
	movq	%r15, -56(%rsp)
	movq	-128(%rsp), %rbp
	movq	-64(%rsp), %rdi
	movq	-104(%rsp), %rdx
	movq	-88(%rsp), %r15
	xorl	%r13d, %r13d
	jmp	.LBB0_84
	.p2align	4
.LBB0_96:
	addq	$2, %r13
	addq	%r11, %r15
	addq	%r11, %rdx
	addq	%r11, %rdi
	addq	%r11, %rbp
	cmpq	-80(%rsp), %r13
	je	.LBB0_97
.LBB0_84:
	vmovsd	(%r10,%r13,8), %xmm0
	vmovsd	8(%r10,%r13,8), %xmm1
	cmpq	$4, %r8
	jae	.LBB0_86
	xorl	%esi, %esi
	movq	%rax, %r12
	jmp	.LBB0_95
	.p2align	4
.LBB0_86:
	cmpq	$32, %r8
	jae	.LBB0_88
	xorl	%r14d, %r14d
	movq	%rax, %r12
	jmp	.LBB0_92
	.p2align	4
.LBB0_88:
	vbroadcastsd	%xmm0, %zmm2
	vbroadcastsd	%xmm1, %zmm3
	xorl	%r14d, %r14d
	.p2align	4
.LBB0_89:
	vmovupd	-192(%rdx,%r14,8), %zmm4
	vmovupd	-128(%rdx,%r14,8), %zmm5
	vmovupd	-64(%rdx,%r14,8), %zmm6
	vmovupd	(%rdx,%r14,8), %zmm7
	vfmadd213pd	-192(%rbx,%r14,8), %zmm2, %zmm4
	vfmadd213pd	-128(%rbx,%r14,8), %zmm2, %zmm5
	vfmadd213pd	-64(%rbx,%r14,8), %zmm2, %zmm6
	vfmadd213pd	(%rbx,%r14,8), %zmm2, %zmm7
	vfmadd231pd	-192(%r15,%r14,8), %zmm3, %zmm4
	vfmadd231pd	-128(%r15,%r14,8), %zmm3, %zmm5
	vfmadd231pd	-64(%r15,%r14,8), %zmm3, %zmm6
	vfmadd231pd	(%r15,%r14,8), %zmm3, %zmm7
	vmovupd	%zmm4, -192(%rbx,%r14,8)
	vmovupd	%zmm5, -128(%rbx,%r14,8)
	vmovupd	%zmm6, -64(%rbx,%r14,8)
	vmovupd	%zmm7, (%rbx,%r14,8)
	addq	$32, %r14
	cmpq	%r14, %r9
	jne	.LBB0_89
	cmpq	%r9, %r8
	je	.LBB0_96
	movq	%rax, %r12
	movq	%r9, %r14
	movq	%r9, %rsi
	testb	$28, %r8b
	je	.LBB0_95
.LBB0_92:
	vbroadcastsd	%xmm0, %ymm2
	vbroadcastsd	%xmm1, %ymm3
	.p2align	4
.LBB0_93:
	vmovupd	(%rbp,%r14,8), %ymm4
	vfmadd213pd	(%r12,%r14,8), %ymm2, %ymm4
	vfmadd231pd	(%rdi,%r14,8), %ymm3, %ymm4
	vmovupd	%ymm4, (%r12,%r14,8)
	addq	$4, %r14
	cmpq	%r14, %rcx
	jne	.LBB0_93
	movq	%rcx, %rsi
	cmpq	%rcx, %r8
	je	.LBB0_96
	.p2align	4
.LBB0_95:
	vmovsd	(%rbp,%rsi,8), %xmm2
	vfmadd213sd	(%r12,%rsi,8), %xmm0, %xmm2
	vfmadd231sd	(%rdi,%rsi,8), %xmm1, %xmm2
	vmovsd	%xmm2, (%r12,%rsi,8)
	incq	%rsi
	cmpq	%rsi, %r8
	jne	.LBB0_95
	jmp	.LBB0_96
	.p2align	4
.LBB0_97:
	testb	$1, -72(%rsp)
	movq	-32(%rsp), %rbp
	movq	-56(%rsp), %r15
	movq	%rax, %r14
	je	.LBB0_110
	jmp	.LBB0_98
	.p2align	4
.LBB0_82:
	xorl	%r13d, %r13d
.LBB0_98:
	movq	%r13, %rdx
	imulq	-72(%rsp), %rdx
	vmovsd	(%r10,%r13,8), %xmm0
	movq	-128(%rsp), %rsi
	leaq	(%rsi,%rdx,8), %rdx
	cmpq	$4, %r8
	jae	.LBB0_100
	xorl	%esi, %esi
	movq	%rax, %r14
	jmp	.LBB0_109
	.p2align	4
.LBB0_100:
	cmpq	$32, %r8
	jae	.LBB0_102
	xorl	%edi, %edi
	movq	%rax, %r14
	jmp	.LBB0_106
.LBB0_102:
	imulq	-120(%rsp), %r13
	vbroadcastsd	%xmm0, %zmm1
	xorl	%edi, %edi
	addq	-104(%rsp), %r13
	.p2align	4
.LBB0_103:
	vmovupd	-192(%r13,%rdi,8), %zmm2
	vmovupd	-128(%r13,%rdi,8), %zmm3
	vmovupd	-64(%r13,%rdi,8), %zmm4
	vmovupd	(%r13,%rdi,8), %zmm5
	vfmadd213pd	-192(%rbx,%rdi,8), %zmm1, %zmm2
	vfmadd213pd	-128(%rbx,%rdi,8), %zmm1, %zmm3
	vfmadd213pd	-64(%rbx,%rdi,8), %zmm1, %zmm4
	vfmadd213pd	(%rbx,%rdi,8), %zmm1, %zmm5
	vmovupd	%zmm2, -192(%rbx,%rdi,8)
	vmovupd	%zmm3, -128(%rbx,%rdi,8)
	vmovupd	%zmm4, -64(%rbx,%rdi,8)
	vmovupd	%zmm5, (%rbx,%rdi,8)
	addq	$32, %rdi
	cmpq	%rdi, %r9
	jne	.LBB0_103
	movq	%rax, %r14
	cmpq	%r9, %r8
	je	.LBB0_110
	movq	%r9, %rdi
	movq	%r9, %rsi
	testb	$28, %r8b
	je	.LBB0_109
.LBB0_106:
	vbroadcastsd	%xmm0, %ymm1
	.p2align	4
.LBB0_107:
	vmovupd	(%rdx,%rdi,8), %ymm2
	vfmadd213pd	(%r14,%rdi,8), %ymm1, %ymm2
	vmovupd	%ymm2, (%r14,%rdi,8)
	addq	$4, %rdi
	cmpq	%rdi, %rcx
	jne	.LBB0_107
	movq	%rcx, %rsi
	cmpq	%rcx, %r8
	je	.LBB0_110
	.p2align	4
.LBB0_109:
	vmovsd	(%rdx,%rsi,8), %xmm1
	vfmadd213sd	(%r14,%rsi,8), %xmm0, %xmm1
	vmovsd	%xmm1, (%r14,%rsi,8)
	incq	%rsi
	cmpq	%rsi, %r8
	jne	.LBB0_109
	jmp	.LBB0_110
.LBB0_8:
	addq	$192, -128(%rsp)
	leaq	192(%rsi), %rax
	addq	$30, %r12
	leaq	(,%rdi,8), %r8
	movq	%rdi, %rcx
	shlq	$4, %rcx
	movq	%rdi, %rdx
	movq	%rdi, %r11
	movq	%rax, -96(%rsp)
	movq	%rdi, %rax
	shlq	$11, %rax
	andq	%rdi, %r12
	movq	%rax, -40(%rsp)
	leaq	192(%rsi,%rdi,8), %rax
	subq	$-128, %rsi
	movq	%rsi, -24(%rsp)
	movq	%rax, -48(%rsp)
	xorl	%eax, %eax
	jmp	.LBB0_9
	.p2align	4
.LBB0_29:
	movq	-40(%rsp), %rax
	movq	-88(%rsp), %rdx
	addq	%rax, -128(%rsp)
	movq	-104(%rsp), %rax
	addq	$-256, %rdx
	cmpq	-8(%rsp), %rax
	leaq	1(%rax), %rax
	je	.LBB0_111
.LBB0_9:
	cmpq	$256, %rdx
	movl	$256, %r14d
	movq	%rax, %r15
	movq	%rdx, -88(%rsp)
	movq	%rax, -104(%rsp)
	cmovlq	%rdx, %r14
	shlq	$8, %r15
	cmpq	%r15, %r11
	jle	.LBB0_29
	movq	-48(%rsp), %rdi
	movq	-128(%rsp), %rbx
	movq	-96(%rsp), %r9
	xorl	%eax, %eax
	movq	%rsi, -120(%rsp)
	jmp	.LBB0_11
	.p2align	4
.LBB0_28:
	movq	-80(%rsp), %rdi
	movq	-56(%rsp), %rax
	addq	$2048, -120(%rsp)
	movq	-24(%rsp), %rsi
	addq	$2048, %r9
	addq	$2048, %rbx
	addq	$2048, %rdi
	cmpq	%r13, %rax
	leaq	1(%rax), %rax
	je	.LBB0_29
.LBB0_11:
	movq	%rax, -56(%rsp)
	movq	%rdi, -80(%rsp)
	testq	%rbp, %rbp
	je	.LBB0_12
	movq	%r9, %rbp
	xorl	%edx, %edx
	.p2align	4
.LBB0_14:
	movq	-112(%rsp), %rsi
	movq	%rdx, %rax
	imulq	%r11, %rax
	leaq	(%rsi,%rax,8), %r10
	movq	%rbx, %rax
	xorl	%esi, %esi
	.p2align	4
.LBB0_15:
	leaq	(%rsi,%r15), %r11
	xorl	%r13d, %r13d
	vbroadcastsd	(%r10,%r11,8), %zmm0
	.p2align	4
.LBB0_16:
	vmovupd	-192(%rax,%r13,8), %zmm1
	vmovupd	-128(%rax,%r13,8), %zmm2
	vmovupd	-64(%rax,%r13,8), %zmm3
	vmovupd	(%rax,%r13,8), %zmm4
	vfmadd213pd	-192(%rbp,%r13,8), %zmm0, %zmm1
	vfmadd213pd	-128(%rbp,%r13,8), %zmm0, %zmm2
	vfmadd213pd	-64(%rbp,%r13,8), %zmm0, %zmm3
	vfmadd213pd	(%rbp,%r13,8), %zmm0, %zmm4
	vmovupd	%zmm1, -192(%rbp,%r13,8)
	vmovupd	%zmm2, -128(%rbp,%r13,8)
	vmovupd	%zmm3, -64(%rbp,%r13,8)
	vmovupd	%zmm4, (%rbp,%r13,8)
	addq	$32, %r13
	cmpq	$256, %r13
	jne	.LBB0_16
	incq	%rsi
	addq	%r8, %rax
	cmpq	%r14, %rsi
	jne	.LBB0_15
	leaq	1(%rdx), %rax
	imulq	-72(%rsp), %rax
	movq	-112(%rsp), %rsi
	leaq	(%rsi,%rax,8), %r10
	movq	%rbx, %rax
	xorl	%esi, %esi
	.p2align	4
.LBB0_19:
	leaq	(%rsi,%r15), %r11
	xorl	%r13d, %r13d
	vbroadcastsd	(%r10,%r11,8), %zmm0
	.p2align	4
.LBB0_20:
	vmovupd	-192(%rax,%r13,8), %zmm1
	vmovupd	-128(%rax,%r13,8), %zmm2
	vmovupd	-64(%rax,%r13,8), %zmm3
	vmovupd	(%rax,%r13,8), %zmm4
	vfmadd213pd	-192(%rdi,%r13,8), %zmm0, %zmm1
	vfmadd213pd	-128(%rdi,%r13,8), %zmm0, %zmm2
	vfmadd213pd	-64(%rdi,%r13,8), %zmm0, %zmm3
	vfmadd213pd	(%rdi,%r13,8), %zmm0, %zmm4
	vmovupd	%zmm1, -192(%rdi,%r13,8)
	vmovupd	%zmm2, -128(%rdi,%r13,8)
	vmovupd	%zmm3, -64(%rdi,%r13,8)
	vmovupd	%zmm4, (%rdi,%r13,8)
	addq	$32, %r13
	cmpq	$256, %r13
	jne	.LBB0_20
	incq	%rsi
	addq	%r8, %rax
	cmpq	%r14, %rsi
	jne	.LBB0_19
	movq	-72(%rsp), %r11
	addq	$2, %rdx
	addq	%rcx, %rbp
	addq	%rcx, %rdi
	cmpq	%r12, %rdx
	jne	.LBB0_14
	movq	-32(%rsp), %rbp
	movq	-64(%rsp), %r13
	testb	$1, %r11b
	je	.LBB0_28
	jmp	.LBB0_24
	.p2align	4
.LBB0_12:
	xorl	%edx, %edx
.LBB0_24:
	movq	-112(%rsp), %rax
	movq	%r8, %rdi
	imulq	%rdx, %rdi
	imulq	%r11, %rdx
	addq	-120(%rsp), %rdi
	xorl	%esi, %esi
	leaq	(%rax,%rdx,8), %rdx
	movq	%rbx, %rax
	.p2align	4
.LBB0_25:
	leaq	(%rsi,%r15), %r10
	vbroadcastsd	(%rdx,%r10,8), %zmm0
	xorl	%r10d, %r10d
	.p2align	4
.LBB0_26:
	vmovupd	-192(%rax,%r10,8), %zmm1
	vmovupd	-128(%rax,%r10,8), %zmm2
	vmovupd	-64(%rax,%r10,8), %zmm3
	vmovupd	(%rax,%r10,8), %zmm4
	vfmadd213pd	-128(%rdi,%r10,8), %zmm0, %zmm1
	vfmadd213pd	-64(%rdi,%r10,8), %zmm0, %zmm2
	vfmadd213pd	(%rdi,%r10,8), %zmm0, %zmm3
	vfmadd213pd	64(%rdi,%r10,8), %zmm0, %zmm4
	vmovupd	%zmm1, -128(%rdi,%r10,8)
	vmovupd	%zmm2, -64(%rdi,%r10,8)
	vmovupd	%zmm3, (%rdi,%r10,8)
	vmovupd	%zmm4, 64(%rdi,%r10,8)
	addq	$32, %r10
	cmpq	$256, %r10
	jne	.LBB0_26
	incq	%rsi
	addq	%r8, %rax
	cmpq	%r14, %rsi
	jne	.LBB0_25
	jmp	.LBB0_28
.LBB0_111:
	addq	$88, %rsp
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
