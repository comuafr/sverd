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
	movq	%rcx, -112(%rsp)
	movq	%rdx, -104(%rsp)
	leaq	255(%rdi), %rsi
	testq	%rdi, %rdi
	cmovnsq	%rdi, %rsi
	jle	.LBB0_115
	movq	%rsi, %rcx
	leaq	-1(%rdi), %rax
	andq	$-256, %rcx
	movq	%rdi, %r8
	movq	%rdi, %r11
	movq	%rdi, 8(%rsp)
	movq	%rax, -40(%rsp)
	shrq	$7, %rax
	subq	%rcx, %r8
	movq	%rax, 16(%rsp)
	cmpq	$256, %rdi
	jb	.LBB0_79
	addq	$-256, %rcx
	movabsq	$9223372036854775776, %r12
	shrq	$8, %rcx
	movq	%rcx, -80(%rsp)
	testq	%r8, %r8
	jle	.LBB0_8
	movq	-112(%rsp), %rcx
	movq	-128(%rsp), %rdx
	leaq	30(%r12), %rax
	sarq	$8, %rsi
	movq	%r8, %r15
	andq	%r12, %r15
	addq	$28, %r12
	xorl	%ebx, %ebx
	andq	%r11, %rax
	shlq	$11, %rsi
	andq	%r8, %r12
	movq	%rax, -32(%rsp)
	movq	%r12, -56(%rsp)
	leaq	192(%rcx), %rax
	leaq	192(%rcx,%r11,8), %rdi
	leaq	128(%rcx), %r9
	leaq	192(%rcx,%rsi), %r14
	leaq	192(%rdx,%rsi), %r10
	addq	%rsi, %rcx
	movq	%rax, 56(%rsp)
	movq	%r11, %rax
	shlq	$4, %rax
	movq	%r9, 40(%rsp)
	movq	%rcx, -112(%rsp)
	xorl	%ecx, %ecx
	movq	%rax, -48(%rsp)
	leaq	192(%rdx), %rax
	movq	%rdi, 48(%rsp)
	leaq	(%rsi,%r11,8), %rdi
	addq	%rdx, %rsi
	movq	%r14, 32(%rsp)
	movq	%r10, 80(%rsp)
	movq	%r10, -8(%rsp)
	movq	%r11, %r14
	movq	%rax, 24(%rsp)
	movq	%r11, %rax
	shlq	$10, %rax
	movq	%rsi, -88(%rsp)
	movq	%rsi, (%rsp)
	leaq	192(%rdx,%rdi), %r9
	movq	%rax, 64(%rsp)
	leaq	(,%r11,8), %rax
	addq	%rdx, %rdi
	movq	%rdi, -96(%rsp)
	movq	%r9, -72(%rsp)
	jmp	.LBB0_4
	.p2align	4
.LBB0_78:
	movq	64(%rsp), %rcx
	addq	$-128, %r14
	subq	$-128, %rbx
	addq	%rcx, 24(%rsp)
	addq	%rcx, -72(%rsp)
	addq	%rcx, -8(%rsp)
	addq	%rcx, -96(%rsp)
	addq	%rcx, (%rsp)
	movq	72(%rsp), %rcx
	cmpq	16(%rsp), %rcx
	leaq	1(%rcx), %rcx
	je	.LBB0_115
.LBB0_4:
	cmpq	$128, %r14
	movl	$128, %r12d
	movq	%rcx, 72(%rsp)
	cmovlq	%r14, %r12
	shlq	$7, %rcx
	cmpq	%rcx, %r11
	jle	.LBB0_78
	movq	%r14, -24(%rsp)
	movq	%rbx, -16(%rsp)
	movq	40(%rsp), %rbp
	movq	48(%rsp), %r14
	movq	24(%rsp), %r9
	movq	56(%rsp), %rbx
	movq	-80(%rsp), %r13
	xorl	%edx, %edx
	jmp	.LBB0_6
	.p2align	4
.LBB0_64:
	movq	-120(%rsp), %r14
	movq	-128(%rsp), %rdx
	addq	$2048, %rbx
	addq	$2048, %r9
	addq	$2048, %rbp
	addq	$2048, %r14
	cmpq	%r13, %rdx
	leaq	1(%rdx), %rdx
	je	.LBB0_65
.LBB0_6:
	cmpq	$0, -40(%rsp)
	movq	%rdx, -128(%rsp)
	movq	%r14, -120(%rsp)
	je	.LBB0_7
	movq	%rbp, -64(%rsp)
	movq	%rbx, %r13
	xorl	%edx, %edx
	.p2align	4
.LBB0_50:
	movq	-104(%rsp), %rdi
	movq	%rdx, %rsi
	imulq	%r11, %rsi
	movq	%r9, %r10
	leaq	(%rdi,%rsi,8), %rbp
	xorl	%esi, %esi
	.p2align	4
.LBB0_51:
	leaq	(%rsi,%rcx), %rdi
	vbroadcastsd	(%rbp,%rdi,8), %zmm0
	xorl	%edi, %edi
	.p2align	4
.LBB0_52:
	vmovupd	-192(%r10,%rdi,8), %zmm1
	vmovupd	-128(%r10,%rdi,8), %zmm2
	vmovupd	-64(%r10,%rdi,8), %zmm3
	vmovupd	(%r10,%rdi,8), %zmm4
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
	incq	%rsi
	addq	%rax, %r10
	cmpq	%r12, %rsi
	jne	.LBB0_51
	movq	-104(%rsp), %rdi
	leaq	1(%rdx), %rsi
	movq	%r9, %r10
	imulq	%r11, %rsi
	leaq	(%rdi,%rsi,8), %rbp
	xorl	%esi, %esi
	.p2align	4
.LBB0_55:
	leaq	(%rsi,%rcx), %rdi
	vbroadcastsd	(%rbp,%rdi,8), %zmm0
	xorl	%edi, %edi
	.p2align	4
.LBB0_56:
	vmovupd	-192(%r10,%rdi,8), %zmm1
	vmovupd	-128(%r10,%rdi,8), %zmm2
	vmovupd	-64(%r10,%rdi,8), %zmm3
	vmovupd	(%r10,%rdi,8), %zmm4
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
	incq	%rsi
	addq	%rax, %r10
	cmpq	%r12, %rsi
	jne	.LBB0_55
	movq	-48(%rsp), %rsi
	addq	$2, %rdx
	addq	%rsi, %r13
	addq	%rsi, %r14
	cmpq	-32(%rsp), %rdx
	jne	.LBB0_50
	movq	-80(%rsp), %r13
	movq	-64(%rsp), %rbp
	testb	$1, %r11b
	je	.LBB0_64
	jmp	.LBB0_60
	.p2align	4
.LBB0_7:
	xorl	%edx, %edx
.LBB0_60:
	movq	-104(%rsp), %rsi
	movq	%rax, %r14
	imulq	%rdx, %r14
	imulq	%r11, %rdx
	movq	%r9, %r10
	addq	%rbp, %r14
	leaq	(%rsi,%rdx,8), %rdx
	xorl	%esi, %esi
	.p2align	4
.LBB0_61:
	leaq	(%rsi,%rcx), %rdi
	vbroadcastsd	(%rdx,%rdi,8), %zmm0
	xorl	%edi, %edi
	.p2align	4
.LBB0_62:
	vmovupd	-192(%r10,%rdi,8), %zmm1
	vmovupd	-128(%r10,%rdi,8), %zmm2
	vmovupd	-64(%r10,%rdi,8), %zmm3
	vmovupd	(%r10,%rdi,8), %zmm4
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
	incq	%rsi
	addq	%rax, %r10
	cmpq	%r12, %rsi
	jne	.LBB0_61
	jmp	.LBB0_64
	.p2align	4
.LBB0_65:
	movq	-112(%rsp), %r10
	movq	32(%rsp), %r9
	movq	-16(%rsp), %rbx
	movq	-24(%rsp), %r14
	movq	%r12, %rdx
	andq	$-2, %rdx
	xorl	%r13d, %r13d
	movq	%rdx, -120(%rsp)
	jmp	.LBB0_30
	.p2align	4
.LBB0_77:
	incq	%r13
	addq	%rax, %r9
	addq	%rax, %r10
	cmpq	%r11, %r13
	je	.LBB0_78
.LBB0_30:
	movq	-104(%rsp), %rsi
	movq	%r13, %rdx
	imulq	%r11, %rdx
	leaq	(%rsi,%rdx,8), %rsi
	cmpq	$1, %r14
	jne	.LBB0_32
	xorl	%ebp, %ebp
	jmp	.LBB0_47
	.p2align	4
.LBB0_32:
	movq	%r13, -128(%rsp)
	movq	(%rsp), %r14
	movq	-96(%rsp), %rbx
	movq	-8(%rsp), %r13
	movq	-72(%rsp), %rdx
	xorl	%ebp, %ebp
	jmp	.LBB0_33
	.p2align	4
.LBB0_45:
	movq	-48(%rsp), %rdi
	movq	8(%rsp), %r11
	addq	$2, %rbp
	addq	%rdi, %rdx
	addq	%rdi, %r13
	addq	%rdi, %rbx
	addq	%rdi, %r14
	cmpq	-120(%rsp), %rbp
	je	.LBB0_46
.LBB0_33:
	leaq	(%rbp,%rcx), %rdi
	vmovsd	(%rsi,%rdi,8), %xmm0
	vmovsd	8(%rsi,%rdi,8), %xmm1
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
	vfmadd213pd	-192(%r9,%rdi,8), %zmm2, %zmm4
	vfmadd213pd	-128(%r9,%rdi,8), %zmm2, %zmm5
	vfmadd213pd	-64(%r9,%rdi,8), %zmm2, %zmm6
	vfmadd213pd	(%r9,%rdi,8), %zmm2, %zmm7
	vfmadd231pd	-192(%rdx,%rdi,8), %zmm3, %zmm4
	vfmadd231pd	-128(%rdx,%rdi,8), %zmm3, %zmm5
	vfmadd231pd	-64(%rdx,%rdi,8), %zmm3, %zmm6
	vfmadd231pd	(%rdx,%rdi,8), %zmm3, %zmm7
	vmovupd	%zmm4, -192(%r9,%rdi,8)
	vmovupd	%zmm5, -128(%r9,%rdi,8)
	vmovupd	%zmm6, -64(%r9,%rdi,8)
	vmovupd	%zmm7, (%r9,%rdi,8)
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
	movq	-56(%rsp), %r11
	vbroadcastsd	%xmm0, %ymm2
	vbroadcastsd	%xmm1, %ymm3
	.p2align	4
.LBB0_43:
	vmovupd	(%r14,%rdi,8), %ymm4
	vfmadd213pd	(%r10,%rdi,8), %ymm2, %ymm4
	vfmadd231pd	(%rbx,%rdi,8), %ymm3, %ymm4
	vmovupd	%ymm4, (%r10,%rdi,8)
	addq	$4, %rdi
	cmpq	%rdi, %r11
	jne	.LBB0_43
	jmp	.LBB0_44
	.p2align	4
.LBB0_35:
	vmovsd	(%r14,%r11,8), %xmm2
	vfmadd213sd	(%r10,%r11,8), %xmm0, %xmm2
	vfmadd231sd	(%rbx,%r11,8), %xmm1, %xmm2
	vmovsd	%xmm2, (%r10,%r11,8)
	incq	%r11
.LBB0_44:
	cmpq	%r11, %r8
	jne	.LBB0_35
	jmp	.LBB0_45
	.p2align	4
.LBB0_46:
	movq	-16(%rsp), %rbx
	movq	-24(%rsp), %r14
	movq	-128(%rsp), %r13
	testb	$1, %r12b
	je	.LBB0_77
.LBB0_47:
	leaq	(%rbp,%rcx), %rdx
	vmovsd	(%rsi,%rdx,8), %xmm0
	cmpq	$4, %r8
	jae	.LBB0_66
	xorl	%edx, %edx
	jmp	.LBB0_75
	.p2align	4
.LBB0_66:
	cmpq	$32, %r8
	jae	.LBB0_68
	xorl	%esi, %esi
	jmp	.LBB0_72
.LBB0_68:
	leaq	(%rbx,%rbp), %rdx
	vbroadcastsd	%xmm0, %zmm1
	xorl	%esi, %esi
	imulq	%rax, %rdx
	addq	80(%rsp), %rdx
	.p2align	4
.LBB0_69:
	vmovupd	-192(%rdx,%rsi,8), %zmm2
	vmovupd	-128(%rdx,%rsi,8), %zmm3
	vmovupd	-64(%rdx,%rsi,8), %zmm4
	vmovupd	(%rdx,%rsi,8), %zmm5
	vfmadd213pd	-192(%r9,%rsi,8), %zmm1, %zmm2
	vfmadd213pd	-128(%r9,%rsi,8), %zmm1, %zmm3
	vfmadd213pd	-64(%r9,%rsi,8), %zmm1, %zmm4
	vfmadd213pd	(%r9,%rsi,8), %zmm1, %zmm5
	vmovupd	%zmm2, -192(%r9,%rsi,8)
	vmovupd	%zmm3, -128(%r9,%rsi,8)
	vmovupd	%zmm4, -64(%r9,%rsi,8)
	vmovupd	%zmm5, (%r9,%rsi,8)
	addq	$32, %rsi
	cmpq	%rsi, %r15
	jne	.LBB0_69
	cmpq	%r15, %r8
	je	.LBB0_77
	movq	%r15, %rsi
	movq	%r15, %rdx
	testb	$28, %r8b
	je	.LBB0_75
.LBB0_72:
	leaq	(%rbx,%rbp), %rdx
	movq	-56(%rsp), %rdi
	vbroadcastsd	%xmm0, %ymm1
	imulq	%rax, %rdx
	addq	-88(%rsp), %rdx
	.p2align	4
.LBB0_73:
	vmovupd	(%rdx,%rsi,8), %ymm2
	vfmadd213pd	(%r10,%rsi,8), %ymm1, %ymm2
	vmovupd	%ymm2, (%r10,%rsi,8)
	addq	$4, %rsi
	cmpq	%rsi, %rdi
	jne	.LBB0_73
	movq	%rdi, %rdx
	cmpq	%rdi, %r8
	je	.LBB0_77
.LBB0_75:
	addq	%rbx, %rbp
	imulq	%rax, %rbp
	addq	-88(%rsp), %rbp
	.p2align	4
.LBB0_76:
	vmovsd	(%rbp,%rdx,8), %xmm1
	vfmadd213sd	(%r10,%rdx,8), %xmm0, %xmm1
	vmovsd	%xmm1, (%r10,%rdx,8)
	incq	%rdx
	cmpq	%rdx, %r8
	jne	.LBB0_76
	jmp	.LBB0_77
.LBB0_79:
	testq	%r8, %r8
	jle	.LBB0_115
	movq	-128(%rsp), %rdx
	movq	-112(%rsp), %rdi
	movq	%r11, %r10
	shlq	$10, %r10
	movabsq	$9223372036854775776, %rsi
	movq	%r8, %rcx
	leaq	(,%r11,8), %r9
	movq	%r11, %rbx
	shlq	$4, %rbx
	xorl	%r14d, %r14d
	movq	$0, -120(%rsp)
	movq	%r11, %r12
	andq	%rsi, %rcx
	orq	$28, %rsi
	movq	%r10, -16(%rsp)
	andq	%r8, %rsi
	movq	%r9, -72(%rsp)
	leaq	192(%rdx,%r11,8), %rax
	leaq	(%rdx,%r11,8), %r10
	movq	%rdx, -88(%rsp)
	movq	%rax, -64(%rsp)
	leaq	192(%rdi), %rax
	leaq	192(%rdx), %rdi
	movq	%r10, -80(%rsp)
	movq	%rax, -24(%rsp)
	movq	%rdi, (%rsp)
	movq	%rdi, -96(%rsp)
	jmp	.LBB0_81
	.p2align	4
.LBB0_114:
	movq	-16(%rsp), %rax
	subq	$-128, -120(%rsp)
	addq	$-128, %r12
	addq	%rax, -64(%rsp)
	addq	%rax, -96(%rsp)
	addq	%rax, -80(%rsp)
	addq	%rax, -88(%rsp)
	movq	-8(%rsp), %rax
	leaq	1(%rax), %r14
	cmpq	16(%rsp), %rax
	je	.LBB0_115
.LBB0_81:
	cmpq	$128, %r12
	movl	$128, %eax
	movq	%r14, -8(%rsp)
	cmovlq	%r12, %rax
	shlq	$7, %r14
	movq	%rax, -40(%rsp)
	cmpq	%r14, %r11
	jle	.LBB0_114
	movq	-40(%rsp), %rax
	movq	-112(%rsp), %r10
	movq	-24(%rsp), %r15
	movq	%r12, -56(%rsp)
	andq	$-2, %rax
	movq	%rax, -48(%rsp)
	xorl	%eax, %eax
	jmp	.LBB0_83
	.p2align	4
.LBB0_113:
	movq	-32(%rsp), %rax
	movq	-56(%rsp), %r12
	addq	%r9, %r15
	addq	%r9, %r10
	incq	%rax
	cmpq	%r11, %rax
	je	.LBB0_114
.LBB0_83:
	movq	-104(%rsp), %rdx
	movq	%rax, -32(%rsp)
	imulq	%r11, %rax
	leaq	(%rdx,%rax,8), %r13
	cmpq	$1, %r12
	jne	.LBB0_85
	xorl	%r12d, %r12d
	jmp	.LBB0_100
	.p2align	4
.LBB0_85:
	movq	-88(%rsp), %r9
	movq	-80(%rsp), %r11
	movq	-96(%rsp), %rdi
	movq	-64(%rsp), %rdx
	xorl	%r12d, %r12d
	jmp	.LBB0_86
	.p2align	4
.LBB0_98:
	addq	$2, %r12
	addq	%rbx, %rdx
	addq	%rbx, %rdi
	addq	%rbx, %r11
	addq	%rbx, %r9
	cmpq	-48(%rsp), %r12
	je	.LBB0_99
.LBB0_86:
	leaq	(%r12,%r14), %rax
	vmovsd	(%r13,%rax,8), %xmm0
	vmovsd	8(%r13,%rax,8), %xmm1
	cmpq	$4, %r8
	jae	.LBB0_88
	xorl	%eax, %eax
	jmp	.LBB0_97
	.p2align	4
.LBB0_88:
	cmpq	$32, %r8
	jae	.LBB0_90
	xorl	%ebp, %ebp
	jmp	.LBB0_94
	.p2align	4
.LBB0_90:
	vbroadcastsd	%xmm0, %zmm2
	vbroadcastsd	%xmm1, %zmm3
	xorl	%ebp, %ebp
	.p2align	4
.LBB0_91:
	vmovupd	-192(%rdi,%rbp,8), %zmm4
	vmovupd	-128(%rdi,%rbp,8), %zmm5
	vmovupd	-64(%rdi,%rbp,8), %zmm6
	vmovupd	(%rdi,%rbp,8), %zmm7
	vfmadd213pd	-192(%r15,%rbp,8), %zmm2, %zmm4
	vfmadd213pd	-128(%r15,%rbp,8), %zmm2, %zmm5
	vfmadd213pd	-64(%r15,%rbp,8), %zmm2, %zmm6
	vfmadd213pd	(%r15,%rbp,8), %zmm2, %zmm7
	vfmadd231pd	-192(%rdx,%rbp,8), %zmm3, %zmm4
	vfmadd231pd	-128(%rdx,%rbp,8), %zmm3, %zmm5
	vfmadd231pd	-64(%rdx,%rbp,8), %zmm3, %zmm6
	vfmadd231pd	(%rdx,%rbp,8), %zmm3, %zmm7
	vmovupd	%zmm4, -192(%r15,%rbp,8)
	vmovupd	%zmm5, -128(%r15,%rbp,8)
	vmovupd	%zmm6, -64(%r15,%rbp,8)
	vmovupd	%zmm7, (%r15,%rbp,8)
	addq	$32, %rbp
	cmpq	%rbp, %rcx
	jne	.LBB0_91
	cmpq	%rcx, %r8
	je	.LBB0_98
	movq	%rcx, %rbp
	movq	%rcx, %rax
	testb	$28, %r8b
	je	.LBB0_97
.LBB0_94:
	vbroadcastsd	%xmm0, %ymm2
	vbroadcastsd	%xmm1, %ymm3
	.p2align	4
.LBB0_95:
	vmovupd	(%r9,%rbp,8), %ymm4
	vfmadd213pd	(%r10,%rbp,8), %ymm2, %ymm4
	vfmadd231pd	(%r11,%rbp,8), %ymm3, %ymm4
	vmovupd	%ymm4, (%r10,%rbp,8)
	addq	$4, %rbp
	cmpq	%rbp, %rsi
	jne	.LBB0_95
	movq	%rsi, %rax
	cmpq	%rsi, %r8
	je	.LBB0_98
	.p2align	4
.LBB0_97:
	vmovsd	(%r9,%rax,8), %xmm2
	vfmadd213sd	(%r10,%rax,8), %xmm0, %xmm2
	vfmadd231sd	(%r11,%rax,8), %xmm1, %xmm2
	vmovsd	%xmm2, (%r10,%rax,8)
	incq	%rax
	cmpq	%rax, %r8
	jne	.LBB0_97
	jmp	.LBB0_98
	.p2align	4
.LBB0_99:
	testb	$1, -40(%rsp)
	movq	8(%rsp), %r11
	movq	-72(%rsp), %r9
	je	.LBB0_113
.LBB0_100:
	leaq	(%r12,%r14), %rax
	vmovsd	(%r13,%rax,8), %xmm0
	cmpq	$4, %r8
	jae	.LBB0_102
	xorl	%edx, %edx
	jmp	.LBB0_111
	.p2align	4
.LBB0_102:
	cmpq	$32, %r8
	jae	.LBB0_104
	xorl	%edi, %edi
	jmp	.LBB0_108
.LBB0_104:
	movq	-120(%rsp), %rax
	vbroadcastsd	%xmm0, %zmm1
	xorl	%edi, %edi
	leaq	(%rax,%r12), %rdx
	imulq	%r9, %rdx
	addq	(%rsp), %rdx
	.p2align	4
.LBB0_105:
	vmovupd	-192(%rdx,%rdi,8), %zmm2
	vmovupd	-128(%rdx,%rdi,8), %zmm3
	vmovupd	-64(%rdx,%rdi,8), %zmm4
	vmovupd	(%rdx,%rdi,8), %zmm5
	vfmadd213pd	-192(%r15,%rdi,8), %zmm1, %zmm2
	vfmadd213pd	-128(%r15,%rdi,8), %zmm1, %zmm3
	vfmadd213pd	-64(%r15,%rdi,8), %zmm1, %zmm4
	vfmadd213pd	(%r15,%rdi,8), %zmm1, %zmm5
	vmovupd	%zmm2, -192(%r15,%rdi,8)
	vmovupd	%zmm3, -128(%r15,%rdi,8)
	vmovupd	%zmm4, -64(%r15,%rdi,8)
	vmovupd	%zmm5, (%r15,%rdi,8)
	addq	$32, %rdi
	cmpq	%rdi, %rcx
	jne	.LBB0_105
	cmpq	%rcx, %r8
	je	.LBB0_113
	movq	%rcx, %rdi
	movq	%rcx, %rdx
	testb	$28, %r8b
	je	.LBB0_111
.LBB0_108:
	movq	-120(%rsp), %rax
	vbroadcastsd	%xmm0, %ymm1
	addq	%r12, %rax
	imulq	%r9, %rax
	addq	-128(%rsp), %rax
	.p2align	4
.LBB0_109:
	vmovupd	(%rax,%rdi,8), %ymm2
	vfmadd213pd	(%r10,%rdi,8), %ymm1, %ymm2
	vmovupd	%ymm2, (%r10,%rdi,8)
	addq	$4, %rdi
	cmpq	%rdi, %rsi
	jne	.LBB0_109
	movq	%rsi, %rdx
	cmpq	%rsi, %r8
	je	.LBB0_113
.LBB0_111:
	addq	-120(%rsp), %r12
	imulq	%r9, %r12
	addq	-128(%rsp), %r12
	.p2align	4
.LBB0_112:
	vmovsd	(%r12,%rdx,8), %xmm1
	vfmadd213sd	(%r10,%rdx,8), %xmm0, %xmm1
	vmovsd	%xmm1, (%r10,%rdx,8)
	incq	%rdx
	cmpq	%rdx, %r8
	jne	.LBB0_112
	jmp	.LBB0_113
.LBB0_8:
	movq	-112(%rsp), %rax
	addq	$192, -128(%rsp)
	movq	%r11, %rdx
	shlq	$10, %rdx
	addq	$30, %r12
	leaq	(,%r11,8), %r8
	movq	%rdx, -88(%rsp)
	andq	%r11, %r12
	leaq	192(%rax), %rcx
	leaq	192(%rax,%r11,8), %rdx
	subq	$-128, %rax
	movq	%rcx, -96(%rsp)
	movq	%r11, %rcx
	shlq	$4, %rcx
	movq	%rax, -112(%rsp)
	xorl	%eax, %eax
	movq	%rdx, -72(%rsp)
	movq	%r11, %rdx
	jmp	.LBB0_9
	.p2align	4
.LBB0_29:
	movq	-88(%rsp), %rax
	movq	-64(%rsp), %rdx
	addq	%rax, -128(%rsp)
	movq	-56(%rsp), %rax
	addq	$-128, %rdx
	cmpq	16(%rsp), %rax
	leaq	1(%rax), %rax
	je	.LBB0_115
.LBB0_9:
	movq	-80(%rsp), %r13
	cmpq	$128, %rdx
	movl	$128, %r14d
	movq	%rax, %r15
	movq	%rdx, -64(%rsp)
	movq	%rax, -56(%rsp)
	cmovlq	%rdx, %r14
	shlq	$7, %r15
	cmpq	%r15, %r11
	jle	.LBB0_29
	movq	-112(%rsp), %rbp
	movq	-72(%rsp), %rdi
	movq	-128(%rsp), %rbx
	movq	-96(%rsp), %rsi
	xorl	%eax, %eax
	jmp	.LBB0_11
	.p2align	4
.LBB0_28:
	movq	-48(%rsp), %rdi
	movq	-32(%rsp), %rax
	addq	$2048, %rsi
	addq	$2048, %rbx
	addq	$2048, %rbp
	addq	$2048, %rdi
	cmpq	%r13, %rax
	leaq	1(%rax), %rax
	je	.LBB0_29
.LBB0_11:
	cmpq	$0, -40(%rsp)
	movq	%rax, -32(%rsp)
	movq	%rdi, -48(%rsp)
	je	.LBB0_12
	movq	%rbp, -120(%rsp)
	movq	%rsi, %rax
	xorl	%edx, %edx
	.p2align	4
.LBB0_14:
	movq	-104(%rsp), %r10
	movq	%rdx, %r9
	imulq	%r11, %r9
	movq	%rbx, %rbp
	leaq	(%r10,%r9,8), %r10
	xorl	%r9d, %r9d
	.p2align	4
.LBB0_15:
	leaq	(%r9,%r15), %r11
	xorl	%r13d, %r13d
	vbroadcastsd	(%r10,%r11,8), %zmm0
	.p2align	4
.LBB0_16:
	vmovupd	-192(%rbp,%r13,8), %zmm1
	vmovupd	-128(%rbp,%r13,8), %zmm2
	vmovupd	-64(%rbp,%r13,8), %zmm3
	vmovupd	(%rbp,%r13,8), %zmm4
	vfmadd213pd	-192(%rax,%r13,8), %zmm0, %zmm1
	vfmadd213pd	-128(%rax,%r13,8), %zmm0, %zmm2
	vfmadd213pd	-64(%rax,%r13,8), %zmm0, %zmm3
	vfmadd213pd	(%rax,%r13,8), %zmm0, %zmm4
	vmovupd	%zmm1, -192(%rax,%r13,8)
	vmovupd	%zmm2, -128(%rax,%r13,8)
	vmovupd	%zmm3, -64(%rax,%r13,8)
	vmovupd	%zmm4, (%rax,%r13,8)
	addq	$32, %r13
	cmpq	$256, %r13
	jne	.LBB0_16
	incq	%r9
	addq	%r8, %rbp
	cmpq	%r14, %r9
	jne	.LBB0_15
	leaq	1(%rdx), %r9
	imulq	8(%rsp), %r9
	movq	-104(%rsp), %r10
	movq	%rbx, %rbp
	leaq	(%r10,%r9,8), %r10
	xorl	%r9d, %r9d
	.p2align	4
.LBB0_19:
	leaq	(%r9,%r15), %r11
	xorl	%r13d, %r13d
	vbroadcastsd	(%r10,%r11,8), %zmm0
	.p2align	4
.LBB0_20:
	vmovupd	-192(%rbp,%r13,8), %zmm1
	vmovupd	-128(%rbp,%r13,8), %zmm2
	vmovupd	-64(%rbp,%r13,8), %zmm3
	vmovupd	(%rbp,%r13,8), %zmm4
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
	incq	%r9
	addq	%r8, %rbp
	cmpq	%r14, %r9
	jne	.LBB0_19
	movq	8(%rsp), %r11
	addq	$2, %rdx
	addq	%rcx, %rax
	addq	%rcx, %rdi
	cmpq	%r12, %rdx
	jne	.LBB0_14
	movq	-80(%rsp), %r13
	movq	-120(%rsp), %rbp
	testb	$1, %r11b
	je	.LBB0_28
	jmp	.LBB0_24
	.p2align	4
.LBB0_12:
	xorl	%edx, %edx
.LBB0_24:
	movq	-104(%rsp), %rdi
	movq	%r8, %rax
	imulq	%rdx, %rax
	imulq	%r11, %rdx
	xorl	%r9d, %r9d
	addq	%rbp, %rax
	leaq	(%rdi,%rdx,8), %rdx
	movq	%rbx, %rdi
	.p2align	4
.LBB0_25:
	leaq	(%r9,%r15), %r10
	vbroadcastsd	(%rdx,%r10,8), %zmm0
	xorl	%r10d, %r10d
	.p2align	4
.LBB0_26:
	vmovupd	-192(%rdi,%r10,8), %zmm1
	vmovupd	-128(%rdi,%r10,8), %zmm2
	vmovupd	-64(%rdi,%r10,8), %zmm3
	vmovupd	(%rdi,%r10,8), %zmm4
	vfmadd213pd	-128(%rax,%r10,8), %zmm0, %zmm1
	vfmadd213pd	-64(%rax,%r10,8), %zmm0, %zmm2
	vfmadd213pd	(%rax,%r10,8), %zmm0, %zmm3
	vfmadd213pd	64(%rax,%r10,8), %zmm0, %zmm4
	vmovupd	%zmm1, -128(%rax,%r10,8)
	vmovupd	%zmm2, -64(%rax,%r10,8)
	vmovupd	%zmm3, (%rax,%r10,8)
	vmovupd	%zmm4, 64(%rax,%r10,8)
	addq	$32, %r10
	cmpq	$256, %r10
	jne	.LBB0_26
	incq	%r9
	addq	%r8, %rdi
	cmpq	%r14, %r9
	jne	.LBB0_25
	jmp	.LBB0_28
.LBB0_115:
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
