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
	movq	%rcx, -128(%rsp)
	movq	%rdx, -64(%rsp)
	leaq	255(%rdi), %rcx
	testq	%rdi, %rdi
	cmovnsq	%rdi, %rcx
	jle	.LBB0_89
	movq	%rcx, %rax
	andq	$-256, %rax
	leaq	-1(%rdi), %r10
	movq	%rdi, %r8
	subq	%rax, %r8
	cmpq	$256, %rdi
	movq	%rdi, -72(%rsp)
	jb	.LBB0_57
	shrq	$8, %r10
	movq	%r10, -88(%rsp)
	addq	$-256, %rax
	shrq	$8, %rax
	movq	%rax, -104(%rsp)
	testq	%r8, %r8
	jle	.LBB0_3
	sarq	$8, %rcx
	movabsq	$9223372036854775792, %rbx
	movq	%r8, %r10
	andq	%rbx, %r10
	orq	$12, %rbx
	andq	%r8, %rbx
	movq	-128(%rsp), %rax
	leaq	96(%rax), %rdx
	movq	%rdx, 16(%rsp)
	leaq	(,%rdi,8), %r15
	leaq	96(%rsi), %rdx
	movq	%rdx, -48(%rsp)
	movq	%rdi, %rdx
	shlq	$11, %rdx
	movq	%rdx, 24(%rsp)
	shlq	$11, %rcx
	leaq	(%rcx,%rdi,8), %rdx
	leaq	(%rsi,%rdx), %r9
	addq	$96, %r9
	movq	%r9, -8(%rsp)
	movq	%rdi, %r9
	shlq	$4, %r9
	movq	%r9, -96(%rsp)
	leaq	(%rax,%rcx), %r9
	addq	$96, %r9
	movq	%r9, 8(%rsp)
	leaq	(%rsi,%rcx), %r9
	addq	$96, %r9
	addq	%rsi, %rdx
	movq	%rdx, (%rsp)
	addq	%rcx, %rax
	movq	%rax, -128(%rsp)
	addq	%rsi, %rcx
	xorl	%ebp, %ebp
	xorl	%r11d, %r11d
	movq	%rcx, -80(%rsp)
	movq	%rcx, -16(%rsp)
	movq	%r9, 40(%rsp)
	movq	%r9, -24(%rsp)
	movq	%rdi, %r12
	movq	%r10, -120(%rsp)
	jmp	.LBB0_15
	.p2align	4
.LBB0_56:
	addq	$-256, %r12
	movq	24(%rsp), %rax
	addq	%rax, -48(%rsp)
	addq	%rax, -8(%rsp)
	addq	%rax, -24(%rsp)
	addq	%rax, (%rsp)
	addq	%rax, -16(%rsp)
	addq	$256, %r11
	movq	32(%rsp), %rax
	cmpq	-88(%rsp), %rax
	leaq	1(%rax), %rbp
	je	.LBB0_89
.LBB0_15:
	cmpq	$256, %r12
	movl	$256, %r14d
	cmovlq	%r12, %r14
	movq	%rbp, 32(%rsp)
	shlq	$8, %rbp
	cmpq	%rbp, %rdi
	jle	.LBB0_56
	movq	%r12, -40(%rsp)
	movq	%r11, -32(%rsp)
	movq	-48(%rsp), %rax
	movq	16(%rsp), %rcx
	xorl	%edx, %edx
	.p2align	4
.LBB0_17:
	movq	%rcx, %rsi
	xorl	%r9d, %r9d
	.p2align	4
.LBB0_18:
	movq	%r9, %r11
	imulq	%rdi, %r11
	movq	-64(%rsp), %r10
	leaq	(%r10,%r11,8), %r10
	movq	%rax, %r12
	xorl	%r13d, %r13d
	.p2align	4
.LBB0_19:
	movq	%r13, %rdi
	addq	%rbp, %rdi
	vbroadcastsd	(%r10,%rdi,8), %ymm0
	xorl	%edi, %edi
	.p2align	4
.LBB0_20:
	vmovupd	-96(%r12,%rdi,8), %ymm1
	vmovupd	-64(%r12,%rdi,8), %ymm2
	vmovupd	-32(%r12,%rdi,8), %ymm3
	vmovupd	(%r12,%rdi,8), %ymm4
	vfmadd213pd	-96(%rsi,%rdi,8), %ymm0, %ymm1
	vfmadd213pd	-64(%rsi,%rdi,8), %ymm0, %ymm2
	vfmadd213pd	-32(%rsi,%rdi,8), %ymm0, %ymm3
	vfmadd213pd	(%rsi,%rdi,8), %ymm0, %ymm4
	vmovupd	%ymm1, -96(%rsi,%rdi,8)
	vmovupd	%ymm2, -64(%rsi,%rdi,8)
	vmovupd	%ymm3, -32(%rsi,%rdi,8)
	vmovupd	%ymm4, (%rsi,%rdi,8)
	addq	$16, %rdi
	cmpq	$256, %rdi
	jne	.LBB0_20
	incq	%r13
	addq	%r15, %r12
	cmpq	%r14, %r13
	jne	.LBB0_19
	incq	%r9
	addq	%r15, %rsi
	movq	-72(%rsp), %rdi
	cmpq	%rdi, %r9
	jne	.LBB0_18
	addq	$2048, %rcx
	addq	$2048, %rax
	cmpq	-104(%rsp), %rdx
	leaq	1(%rdx), %rdx
	jne	.LBB0_17
	movq	%r14, %rax
	andq	$-2, %rax
	movq	%rax, -112(%rsp)
	movq	-128(%rsp), %rcx
	movq	8(%rsp), %r9
	xorl	%r13d, %r13d
	movq	-120(%rsp), %r10
	movq	-32(%rsp), %r11
	movq	-40(%rsp), %r12
	jmp	.LBB0_25
	.p2align	4
.LBB0_55:
	incq	%r13
	addq	%r15, %r9
	addq	%r15, %rcx
	cmpq	%rdi, %r13
	je	.LBB0_56
.LBB0_25:
	movq	%r13, %rax
	imulq	%rdi, %rax
	movq	-64(%rsp), %rdx
	leaq	(%rdx,%rax,8), %rsi
	cmpq	$1, %r12
	jne	.LBB0_27
	xorl	%eax, %eax
	jmp	.LBB0_42
	.p2align	4
.LBB0_27:
	movq	%r13, -56(%rsp)
	movq	-16(%rsp), %r10
	movq	(%rsp), %r12
	movq	-24(%rsp), %r13
	movq	-8(%rsp), %rdx
	xorl	%eax, %eax
	jmp	.LBB0_28
	.p2align	4
.LBB0_40:
	addq	$2, %rax
	movq	-96(%rsp), %rdi
	addq	%rdi, %rdx
	addq	%rdi, %r13
	addq	%rdi, %r12
	addq	%rdi, %r10
	cmpq	-112(%rsp), %rax
	je	.LBB0_41
.LBB0_28:
	leaq	(%rax,%rbp), %rdi
	vmovsd	(%rsi,%rdi,8), %xmm0
	vmovsd	8(%rsi,%rdi,8), %xmm1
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
	vfmadd213pd	-96(%r9,%rdi,8), %ymm2, %ymm4
	vfmadd213pd	-64(%r9,%rdi,8), %ymm2, %ymm5
	vfmadd213pd	-32(%r9,%rdi,8), %ymm2, %ymm6
	vfmadd213pd	(%r9,%rdi,8), %ymm2, %ymm7
	vfmadd231pd	-96(%rdx,%rdi,8), %ymm3, %ymm4
	vfmadd231pd	-64(%rdx,%rdi,8), %ymm3, %ymm5
	vfmadd231pd	-32(%rdx,%rdi,8), %ymm3, %ymm6
	vfmadd231pd	(%rdx,%rdi,8), %ymm3, %ymm7
	vmovupd	%ymm4, -96(%r9,%rdi,8)
	vmovupd	%ymm5, -64(%r9,%rdi,8)
	vmovupd	%ymm6, -32(%r9,%rdi,8)
	vmovupd	%ymm7, (%r9,%rdi,8)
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
	vmovupd	(%r10,%rdi,8), %ymm4
	vfmadd213pd	(%rcx,%rdi,8), %ymm2, %ymm4
	vfmadd231pd	(%r12,%rdi,8), %ymm3, %ymm4
	vmovupd	%ymm4, (%rcx,%rdi,8)
	addq	$4, %rdi
	cmpq	%rdi, %rbx
	jne	.LBB0_37
	movq	%rbx, %r11
	cmpq	%rbx, %r8
	je	.LBB0_40
	.p2align	4
.LBB0_39:
	vmovsd	(%r10,%r11,8), %xmm2
	vfmadd213sd	(%rcx,%r11,8), %xmm0, %xmm2
	vfmadd231sd	(%r12,%r11,8), %xmm1, %xmm2
	vmovsd	%xmm2, (%rcx,%r11,8)
	incq	%r11
	cmpq	%r11, %r8
	jne	.LBB0_39
	jmp	.LBB0_40
	.p2align	4
.LBB0_41:
	testb	$1, %r14b
	movq	-72(%rsp), %rdi
	movq	-120(%rsp), %r10
	movq	-32(%rsp), %r11
	movq	-40(%rsp), %r12
	movq	-56(%rsp), %r13
	je	.LBB0_55
.LBB0_42:
	leaq	(%rax,%rbp), %rdx
	vmovsd	(%rsi,%rdx,8), %xmm0
	cmpq	$4, %r8
	jae	.LBB0_44
	xorl	%edx, %edx
	jmp	.LBB0_53
	.p2align	4
.LBB0_44:
	cmpq	$16, %r8
	jae	.LBB0_46
	xorl	%esi, %esi
	jmp	.LBB0_50
.LBB0_46:
	vbroadcastsd	%xmm0, %ymm1
	leaq	(%r11,%rax), %rdx
	imulq	%r15, %rdx
	addq	40(%rsp), %rdx
	xorl	%esi, %esi
	.p2align	4
.LBB0_47:
	vmovupd	-96(%rdx,%rsi,8), %ymm2
	vmovupd	-64(%rdx,%rsi,8), %ymm3
	vmovupd	-32(%rdx,%rsi,8), %ymm4
	vmovupd	(%rdx,%rsi,8), %ymm5
	vfmadd213pd	-96(%r9,%rsi,8), %ymm1, %ymm2
	vfmadd213pd	-64(%r9,%rsi,8), %ymm1, %ymm3
	vfmadd213pd	-32(%r9,%rsi,8), %ymm1, %ymm4
	vfmadd213pd	(%r9,%rsi,8), %ymm1, %ymm5
	vmovupd	%ymm2, -96(%r9,%rsi,8)
	vmovupd	%ymm3, -64(%r9,%rsi,8)
	vmovupd	%ymm4, -32(%r9,%rsi,8)
	vmovupd	%ymm5, (%r9,%rsi,8)
	addq	$16, %rsi
	cmpq	%rsi, %r10
	jne	.LBB0_47
	cmpq	%r10, %r8
	je	.LBB0_55
	movq	%r10, %rsi
	movq	%r10, %rdx
	testb	$12, %r8b
	je	.LBB0_53
.LBB0_50:
	vbroadcastsd	%xmm0, %ymm1
	leaq	(%r11,%rax), %rdx
	imulq	%r15, %rdx
	addq	-80(%rsp), %rdx
	.p2align	4
.LBB0_51:
	vmovupd	(%rdx,%rsi,8), %ymm2
	vfmadd213pd	(%rcx,%rsi,8), %ymm1, %ymm2
	vmovupd	%ymm2, (%rcx,%rsi,8)
	addq	$4, %rsi
	cmpq	%rsi, %rbx
	jne	.LBB0_51
	movq	%rbx, %rdx
	cmpq	%rbx, %r8
	je	.LBB0_55
.LBB0_53:
	addq	%r11, %rax
	imulq	%r15, %rax
	addq	-80(%rsp), %rax
	.p2align	4
.LBB0_54:
	vmovsd	(%rax,%rdx,8), %xmm1
	vfmadd213sd	(%rcx,%rdx,8), %xmm0, %xmm1
	vmovsd	%xmm1, (%rcx,%rdx,8)
	incq	%rdx
	cmpq	%rdx, %r8
	jne	.LBB0_54
	jmp	.LBB0_55
.LBB0_57:
	testq	%r8, %r8
	jle	.LBB0_89
	movl	%edi, %eax
	andl	$254, %eax
	movabsq	$9223372036854775792, %rbp
	movq	%r8, %r9
	andq	%rbp, %r9
	orq	$12, %rbp
	andq	%r8, %rbp
	leaq	(,%rdi,8), %rcx
	movq	%rcx, -120(%rsp)
	leaq	(%rsi,%rdi,8), %rcx
	addq	$96, %rcx
	movq	%rcx, -56(%rsp)
	movq	%rdi, %r11
	shlq	$4, %r11
	movq	-128(%rsp), %rcx
	leaq	96(%rcx), %rbx
	leaq	96(%rsi), %rcx
	movq	%rcx, -104(%rsp)
	leaq	(%rsi,%rdi,8), %rcx
	movq	%rcx, -80(%rsp)
	xorl	%r12d, %r12d
	movq	%r10, -88(%rsp)
	movq	%rsi, -112(%rsp)
	jmp	.LBB0_59
	.p2align	4
.LBB0_88:
	incq	%r12
	movq	-120(%rsp), %rcx
	addq	%rcx, %rbx
	addq	%rcx, %r14
	movq	%r14, -128(%rsp)
	cmpq	%rdi, %r12
	movq	-88(%rsp), %r10
	je	.LBB0_89
.LBB0_59:
	movq	%r12, %rcx
	imulq	%rdi, %rcx
	movq	-64(%rsp), %rdx
	leaq	(%rdx,%rcx,8), %r15
	testq	%r10, %r10
	je	.LBB0_60
	movq	%r12, -96(%rsp)
	movq	%rsi, %r12
	movq	-80(%rsp), %r13
	movq	-104(%rsp), %rdx
	movq	-56(%rsp), %r14
	xorl	%r10d, %r10d
	jmp	.LBB0_62
	.p2align	4
.LBB0_74:
	addq	$2, %r10
	addq	%r11, %r14
	addq	%r11, %rdx
	addq	%r11, %r13
	addq	%r11, %r12
	cmpq	%rax, %r10
	je	.LBB0_75
.LBB0_62:
	vmovsd	(%r15,%r10,8), %xmm0
	vmovsd	8(%r15,%r10,8), %xmm1
	cmpq	$4, %r8
	jae	.LBB0_64
	xorl	%edi, %edi
	movq	-128(%rsp), %rsi
	jmp	.LBB0_73
	.p2align	4
.LBB0_64:
	cmpq	$16, %r8
	jae	.LBB0_66
	xorl	%ecx, %ecx
	movq	-128(%rsp), %rsi
	jmp	.LBB0_70
	.p2align	4
.LBB0_66:
	vbroadcastsd	%xmm0, %ymm2
	vbroadcastsd	%xmm1, %ymm3
	xorl	%ecx, %ecx
	.p2align	4
.LBB0_67:
	vmovupd	-96(%rdx,%rcx,8), %ymm4
	vmovupd	-64(%rdx,%rcx,8), %ymm5
	vmovupd	-32(%rdx,%rcx,8), %ymm6
	vmovupd	(%rdx,%rcx,8), %ymm7
	vfmadd213pd	-96(%rbx,%rcx,8), %ymm2, %ymm4
	vfmadd213pd	-64(%rbx,%rcx,8), %ymm2, %ymm5
	vfmadd213pd	-32(%rbx,%rcx,8), %ymm2, %ymm6
	vfmadd213pd	(%rbx,%rcx,8), %ymm2, %ymm7
	vfmadd231pd	-96(%r14,%rcx,8), %ymm3, %ymm4
	vfmadd231pd	-64(%r14,%rcx,8), %ymm3, %ymm5
	vfmadd231pd	-32(%r14,%rcx,8), %ymm3, %ymm6
	vfmadd231pd	(%r14,%rcx,8), %ymm3, %ymm7
	vmovupd	%ymm4, -96(%rbx,%rcx,8)
	vmovupd	%ymm5, -64(%rbx,%rcx,8)
	vmovupd	%ymm6, -32(%rbx,%rcx,8)
	vmovupd	%ymm7, (%rbx,%rcx,8)
	addq	$16, %rcx
	cmpq	%rcx, %r9
	jne	.LBB0_67
	cmpq	%r9, %r8
	movq	-128(%rsp), %rsi
	je	.LBB0_74
	movq	%r9, %rcx
	movq	%r9, %rdi
	testb	$12, %r8b
	je	.LBB0_73
.LBB0_70:
	vbroadcastsd	%xmm0, %ymm2
	vbroadcastsd	%xmm1, %ymm3
	.p2align	4
.LBB0_71:
	vmovupd	(%r12,%rcx,8), %ymm4
	vfmadd213pd	(%rsi,%rcx,8), %ymm2, %ymm4
	vfmadd231pd	(%r13,%rcx,8), %ymm3, %ymm4
	vmovupd	%ymm4, (%rsi,%rcx,8)
	addq	$4, %rcx
	cmpq	%rcx, %rbp
	jne	.LBB0_71
	movq	%rbp, %rdi
	cmpq	%rbp, %r8
	je	.LBB0_74
	.p2align	4
.LBB0_73:
	vmovsd	(%r12,%rdi,8), %xmm2
	vfmadd213sd	(%rsi,%rdi,8), %xmm0, %xmm2
	vfmadd231sd	(%r13,%rdi,8), %xmm1, %xmm2
	vmovsd	%xmm2, (%rsi,%rdi,8)
	incq	%rdi
	cmpq	%rdi, %r8
	jne	.LBB0_73
	jmp	.LBB0_74
	.p2align	4
.LBB0_75:
	movq	-72(%rsp), %rdi
	testb	$1, %dil
	movq	-128(%rsp), %r14
	movq	-112(%rsp), %rsi
	movq	-96(%rsp), %r12
	je	.LBB0_88
	jmp	.LBB0_76
	.p2align	4
.LBB0_60:
	xorl	%r10d, %r10d
.LBB0_76:
	movq	%r10, %rcx
	imulq	%rdi, %rcx
	leaq	(%rsi,%rcx,8), %rdx
	vmovsd	(%r15,%r10,8), %xmm0
	cmpq	$4, %r8
	jae	.LBB0_78
	xorl	%ecx, %ecx
	movq	-128(%rsp), %r14
	jmp	.LBB0_87
	.p2align	4
.LBB0_78:
	cmpq	$16, %r8
	jae	.LBB0_80
	xorl	%r10d, %r10d
	movq	-128(%rsp), %r14
	jmp	.LBB0_84
.LBB0_80:
	vbroadcastsd	%xmm0, %ymm1
	imulq	-120(%rsp), %r10
	addq	-104(%rsp), %r10
	xorl	%ecx, %ecx
	.p2align	4
.LBB0_81:
	vmovupd	-96(%r10,%rcx,8), %ymm2
	vmovupd	-64(%r10,%rcx,8), %ymm3
	vmovupd	-32(%r10,%rcx,8), %ymm4
	vmovupd	(%r10,%rcx,8), %ymm5
	vfmadd213pd	-96(%rbx,%rcx,8), %ymm1, %ymm2
	vfmadd213pd	-64(%rbx,%rcx,8), %ymm1, %ymm3
	vfmadd213pd	-32(%rbx,%rcx,8), %ymm1, %ymm4
	vfmadd213pd	(%rbx,%rcx,8), %ymm1, %ymm5
	vmovupd	%ymm2, -96(%rbx,%rcx,8)
	vmovupd	%ymm3, -64(%rbx,%rcx,8)
	vmovupd	%ymm4, -32(%rbx,%rcx,8)
	vmovupd	%ymm5, (%rbx,%rcx,8)
	addq	$16, %rcx
	cmpq	%rcx, %r9
	jne	.LBB0_81
	cmpq	%r9, %r8
	movq	-128(%rsp), %r14
	je	.LBB0_88
	movq	%r9, %r10
	movq	%r9, %rcx
	testb	$12, %r8b
	je	.LBB0_87
.LBB0_84:
	vbroadcastsd	%xmm0, %ymm1
	.p2align	4
.LBB0_85:
	vmovupd	(%rdx,%r10,8), %ymm2
	vfmadd213pd	(%r14,%r10,8), %ymm1, %ymm2
	vmovupd	%ymm2, (%r14,%r10,8)
	addq	$4, %r10
	cmpq	%r10, %rbp
	jne	.LBB0_85
	movq	%rbp, %rcx
	cmpq	%rbp, %r8
	je	.LBB0_88
	.p2align	4
.LBB0_87:
	vmovsd	(%rdx,%rcx,8), %xmm1
	vfmadd213sd	(%r14,%rcx,8), %xmm0, %xmm1
	vmovsd	%xmm1, (%r14,%rcx,8)
	incq	%rcx
	cmpq	%rcx, %r8
	jne	.LBB0_87
	jmp	.LBB0_88
.LBB0_3:
	addq	$96, -128(%rsp)
	leaq	(,%rdi,8), %rax
	addq	$96, %rsi
	movq	%rdi, %rcx
	shlq	$11, %rcx
	movq	%rcx, -120(%rsp)
	xorl	%edx, %edx
	movq	%rdi, %rcx
	jmp	.LBB0_4
	.p2align	4
.LBB0_13:
	movq	-96(%rsp), %rcx
	addq	$-256, %rcx
	movq	-112(%rsp), %rsi
	addq	-120(%rsp), %rsi
	cmpq	-88(%rsp), %rdx
	leaq	1(%rdx), %rdx
	je	.LBB0_89
.LBB0_4:
	movq	%rsi, -112(%rsp)
	cmpq	$256, %rcx
	movl	$256, %r8d
	movq	%rcx, -96(%rsp)
	cmovlq	%rcx, %r8
	movq	%rdx, %r9
	shlq	$8, %r9
	cmpq	%r9, %rdi
	jle	.LBB0_13
	movq	-112(%rsp), %r10
	movq	-128(%rsp), %r11
	xorl	%ebx, %ebx
	.p2align	4
.LBB0_6:
	movq	%r11, %r14
	xorl	%r15d, %r15d
	.p2align	4
.LBB0_7:
	movq	%r15, %rcx
	imulq	%rdi, %rcx
	movq	-64(%rsp), %rsi
	leaq	(%rsi,%rcx,8), %r12
	movq	%r10, %r13
	xorl	%ebp, %ebp
	.p2align	4
.LBB0_8:
	leaq	(%r9,%rbp), %rcx
	vbroadcastsd	(%r12,%rcx,8), %ymm0
	xorl	%ecx, %ecx
	.p2align	4
.LBB0_9:
	vmovupd	-96(%r13,%rcx,8), %ymm1
	vmovupd	-64(%r13,%rcx,8), %ymm2
	vmovupd	-32(%r13,%rcx,8), %ymm3
	vmovupd	(%r13,%rcx,8), %ymm4
	vfmadd213pd	-96(%r14,%rcx,8), %ymm0, %ymm1
	vfmadd213pd	-64(%r14,%rcx,8), %ymm0, %ymm2
	vfmadd213pd	-32(%r14,%rcx,8), %ymm0, %ymm3
	vfmadd213pd	(%r14,%rcx,8), %ymm0, %ymm4
	vmovupd	%ymm1, -96(%r14,%rcx,8)
	vmovupd	%ymm2, -64(%r14,%rcx,8)
	vmovupd	%ymm3, -32(%r14,%rcx,8)
	vmovupd	%ymm4, (%r14,%rcx,8)
	addq	$16, %rcx
	cmpq	$256, %rcx
	jne	.LBB0_9
	incq	%rbp
	addq	%rax, %r13
	cmpq	%r8, %rbp
	jne	.LBB0_8
	incq	%r15
	addq	%rax, %r14
	movq	-72(%rsp), %rdi
	cmpq	%rdi, %r15
	jne	.LBB0_7
	addq	$2048, %r11
	addq	$2048, %r10
	cmpq	-104(%rsp), %rbx
	leaq	1(%rbx), %rbx
	jne	.LBB0_6
	jmp	.LBB0_13
.LBB0_89:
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
