	.file	"fortran.f90"
	.text
	.p2align 4
	.globl	k_dgemm
	.type	k_dgemm, @function
k_dgemm:
	testq	%rdi, %rdi
	jle	.L44
	pushq	%rbp
	leaq	1(%rdi), %rax
	movq	%rdi, %r10
	movq	%rdi, %r9
	vmovq	%rax, %xmm10
	leaq	(%rdi,%rdi), %rax
	andq	$-4, %r10
	vmovq	%rax, %xmm8
	leaq	-1(%rdi), %rax
	vmovq	%rdx, %xmm5
	movq	%rsp, %rbp
	pushq	%r15
	pushq	%r14
	movq	%rsi, %r14
	pushq	%r13
	movq	%rdi, %r13
	pushq	%r12
	notq	%r13
	pushq	%rbx
	andq	$-32, %rsp
	movq	%rax, -24(%rsp)
	leaq	-3(%rdi), %rax
	movq	$-1, -16(%rsp)
	andq	$-2, %rax
	movq	%rax, -56(%rsp)
	leaq	8(%rcx), %rax
	movq	$1, -40(%rsp)
	vmovq	%rax, %xmm6
	leaq	8(%rsi), %rax
	vmovq	%rax, %xmm11
	leaq	8(%rsi,%rdi,8), %rax
	vmovq	%rax, %xmm9
	.p2align 4
	.p2align 3
.L20:
	cmpq	$2, %r9
	jle	.L21
	movq	-56(%rsp), %rax
	movq	%r13, -48(%rsp)
	vmovq	%xmm10, %rdx
	movq	%r14, %r12
	vmovdqa	%xmm8, %xmm10
	movq	$-1, %r8
	vmovq	%rdx, %xmm8
	leaq	3(%rax), %r11
	movq	-16(%rsp), %rax
	movq	%r11, -8(%rsp)
	leaq	0(,%rax,8), %rdi
	addq	$1, %rax
	vmovq	%rdi, %xmm7
	vmovq	%xmm5, %rdi
	vmovq	%rax, %xmm1
	movq	%r9, %rax
	vmovq	%xmm7, %rsi
	subq	%r10, %rax
	leaq	(%rdi,%rsi), %r15
	vmovq	%xmm6, %rdi
	movq	%rax, -32(%rsp)
	movq	%rcx, %rax
	leaq	(%rdi,%rsi), %rbx
	movq	%r9, %rsi
	movl	$1, %edi
	movq	%r15, %r14
	shrq	$2, %rsi
	.p2align 4
	.p2align 3
.L11:
	vmovsd	(%r14,%rdi,8), %xmm4
	cmpq	$2, -24(%rsp)
	je	.L22
	movq	%r10, %r11
.L8:
	leaq	0(,%r8,8), %r13
	vmovq	%xmm11, %rcx
	vbroadcastsd	%xmm4, %ymm3
	xorl	%edx, %edx
	leaq	(%rcx,%r13), %r15
	vbroadcastsd	8(%r14,%rdi,8), %ymm2
	vmovq	%xmm9, %rcx
	addq	%rcx, %r13
	xorl	%ecx, %ecx
	.p2align 6
	.p2align 4
	.p2align 3
.L5:
	vmovupd	(%r15,%rdx), %ymm0
	vfmadd213pd	(%rbx,%rdx), %ymm3, %ymm0
	addq	$1, %rcx
	vfmadd231pd	0(%r13,%rdx), %ymm2, %ymm0
	vmovupd	%ymm0, (%rbx,%rdx)
	addq	$32, %rdx
	cmpq	%rsi, %rcx
	jne	.L5
	cmpq	%r10, %r9
	je	.L48
	movq	-32(%rsp), %rcx
	leaq	1(%r10), %rdx
	movq	%rcx, %r15
	cmpq	$1, %rcx
	je	.L9
.L4:
	vmovq	%xmm1, %rcx
	vmovddup	%xmm4, %xmm0
	vmovddup	8(%r14,%rdi,8), %xmm2
	addq	%r11, %rcx
	leaq	(%rax,%rcx,8), %r13
	vmovq	%xmm8, %rcx
	addq	%r8, %rcx
	vmovupd	0(%r13), %xmm3
	addq	%r11, %rcx
	leaq	1(%r8,%r11), %r11
	vfmadd132pd	(%r12,%r11,8), %xmm3, %xmm0
	vfmadd231pd	(%r12,%rcx,8), %xmm2, %xmm0
	vmovupd	%xmm0, 0(%r13)
	testb	$1, %r15b
	je	.L10
	andq	$-2, %r15
	addq	%r15, %rdx
.L9:
	movq	-16(%rsp), %rcx
	addq	%rdx, %rcx
	addq	%r8, %rdx
	vmovsd	(%rax,%rcx,8), %xmm3
	leaq	(%rdx,%r9), %r15
	vfmadd132sd	(%r12,%rdx,8), %xmm3, %xmm4
	vmovsd	8(%r14,%rdi,8), %xmm3
	vfmadd231sd	(%r12,%r15,8), %xmm3, %xmm4
	vmovsd	%xmm4, (%rax,%rcx,8)
.L10:
	vmovq	%xmm10, %rcx
	addq	$2, %rdi
	addq	%rcx, %r8
	movq	-8(%rsp), %rcx
	cmpq	%rcx, %rdi
	jne	.L11
	vmovq	%xmm8, %rdi
	movq	-48(%rsp), %r13
	movq	%rcx, %r11
	movq	%r12, %r14
	vmovdqa	%xmm10, %xmm8
	movq	%rax, %rcx
	vmovq	%rdi, %xmm10
.L3:
	movq	%r9, %r8
	vmovq	%xmm5, %rax
	vmovq	%xmm7, %rdi
	imulq	%r11, %r8
	leaq	(%rax,%rdi), %rbx
	vmovsd	(%rbx,%r11,8), %xmm2
	addq	%r13, %r8
	cmpq	$2, -24(%rsp)
	jbe	.L23
.L19:
	vmovq	%xmm6, %rax
	vmovq	%xmm7, %rdi
	vbroadcastsd	%xmm2, %ymm1
	xorl	%edx, %edx
	leaq	(%rax,%rdi), %rsi
	vmovq	%xmm11, %rax
	movq	%r9, %rdi
	leaq	(%rax,%r8,8), %r12
	shrq	$2, %rdi
	xorl	%eax, %eax
	.p2align 6
	.p2align 4
	.p2align 3
.L13:
	vmovupd	(%r12,%rax), %ymm0
	vfmadd213pd	(%rsi,%rax), %ymm1, %ymm0
	addq	$1, %rdx
	vmovupd	%ymm0, (%rsi,%rax)
	addq	$32, %rax
	cmpq	%rdx, %rdi
	jne	.L13
	movq	%r10, %rsi
	leaq	1(%r10), %rax
	cmpq	%r9, %r10
	je	.L14
.L12:
	movq	%r9, %rdx
	subq	%rsi, %rdx
	cmpq	$1, %rdx
	je	.L15
.L18:
	movq	-16(%rsp), %rdi
	vmovddup	%xmm2, %xmm0
	leaq	1(%rsi,%rdi), %rdi
	leaq	1(%rsi,%r8), %rsi
	vmovupd	(%rcx,%rdi,8), %xmm4
	vfmadd132pd	(%r14,%rsi,8), %xmm4, %xmm0
	vmovupd	%xmm0, (%rcx,%rdi,8)
	testb	$1, %dl
	je	.L14
	andq	$-2, %rdx
	addq	%rdx, %rax
.L15:
	movq	-16(%rsp), %rdi
	leaq	(%rdi,%rax), %rdx
	addq	%r8, %rax
	vmovsd	(%rcx,%rdx,8), %xmm4
	vfmadd132sd	(%r14,%rax,8), %xmm4, %xmm2
	vmovsd	%xmm2, (%rcx,%rdx,8)
.L14:
	addq	$1, %r11
	cmpq	%r11, %r9
	jl	.L17
	vmovsd	(%rbx,%r11,8), %xmm2
	addq	%r9, %r8
	movl	$1, %eax
	xorl	%esi, %esi
	cmpq	$2, -24(%rsp)
	ja	.L19
	movq	%r9, %rdx
	jmp	.L18
	.p2align 4,,10
	.p2align 3
.L48:
	addq	$2, %rdi
	cmpq	%rdi, -8(%rsp)
	je	.L41
	vmovq	%xmm10, %rcx
	vmovsd	(%r14,%rdi,8), %xmm4
	addq	%rcx, %r8
	jmp	.L8
	.p2align 4,,10
	.p2align 3
.L17:
	addq	$1, -40(%rsp)
	movq	-40(%rsp), %rax
	vmovq	%xmm10, %rdi
	addq	%r9, -16(%rsp)
	cmpq	%rdi, %rax
	jne	.L20
	vzeroupper
	leaq	-40(%rbp), %rsp
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%r15
	popq	%rbp
	ret
.L22:
	movl	$3, %r15d
	xorl	%r11d, %r11d
	movl	$1, %edx
	jmp	.L4
.L41:
	movq	-48(%rsp), %r13
	movq	-8(%rsp), %r11
	movq	%r12, %r14
	movq	%rax, %rcx
	vmovq	%xmm8, %rdi
	vmovdqa	%xmm10, %xmm8
	vmovq	%rdi, %xmm10
	jmp	.L3
.L21:
	movq	-16(%rsp), %rax
	movl	$1, %r11d
	leaq	0(,%rax,8), %rax
	vmovq	%rax, %xmm7
	jmp	.L3
.L23:
	xorl	%esi, %esi
	movl	$1, %eax
	jmp	.L12
.L44:
	ret
	.size	k_dgemm, .-k_dgemm
	.section	.note.GNU-stack,"",@progbits
