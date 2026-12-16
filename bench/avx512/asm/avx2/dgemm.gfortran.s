	.file	"fortran.f90"
	.text
	.p2align 4
	.globl	k_dgemm
	.type	k_dgemm, @function
k_dgemm:
	testq	%rdi, %rdi
	jle	.L44
	pushq	%rbp
	movq	%rdi, %rax
	notq	%rax
	movq	%rsp, %rbp
	pushq	%r15
	movq	%rsi, %r15
	pushq	%r14
	leaq	8(%rcx), %r14
	pushq	%r13
	pushq	%r12
	movq	%rdi, %r12
	pushq	%rbx
	andq	$-4, %r12
	movq	%rdi, %rbx
	andq	$-32, %rsp
	subq	$8, %rsp
	movq	%rax, -112(%rsp)
	leaq	1(%rdi), %rax
	movq	%rax, -48(%rsp)
	leaq	(%rdi,%rdi), %rax
	movq	%rax, -32(%rsp)
	leaq	-1(%rdi), %rax
	movq	%rax, -24(%rsp)
	leaq	-3(%rdi), %rax
	andq	$-2, %rax
	movq	%rdx, -88(%rsp)
	movq	%rax, -120(%rsp)
	leaq	8(%rsi), %rax
	movq	%rax, -8(%rsp)
	leaq	8(%rsi,%rdi,8), %rax
	movq	$-1, -16(%rsp)
	movq	$1, -80(%rsp)
	movq	%rax, -40(%rsp)
	movq	%rcx, -72(%rsp)
	.p2align 4
	.p2align 3
.L20:
	cmpq	$2, %rbx
	jle	.L21
	movq	-120(%rsp), %rax
	movq	-88(%rsp), %rdi
	movq	%r14, -104(%rsp)
	movq	%rbx, %r8
	movq	$-1, %r10
	movl	$1, %r9d
	shrq	$2, %r8
	addq	$3, %rax
	movq	%rax, (%rsp)
	movq	-16(%rsp), %rax
	leaq	0(,%rax,8), %r13
	addq	$1, %rax
	leaq	(%rdi,%r13), %r11
	movq	%rbx, %rdi
	movq	%rax, -56(%rsp)
	leaq	(%r14,%r13), %rcx
	subq	%r12, %rdi
	movq	%r13, -96(%rsp)
	movq	%rdi, -64(%rsp)
	movq	-72(%rsp), %rdi
	.p2align 4
	.p2align 3
.L11:
	vmovsd	(%r11,%r9,8), %xmm3
	cmpq	$2, -24(%rsp)
	je	.L22
	movq	%r12, %rax
.L8:
	movq	-8(%rsp), %rsi
	leaq	0(,%r10,8), %r13
	vbroadcastsd	8(%r11,%r9,8), %ymm1
	xorl	%edx, %edx
	vbroadcastsd	%xmm3, %ymm2
	leaq	(%rsi,%r13), %r14
	addq	-40(%rsp), %r13
	xorl	%esi, %esi
	.p2align 6
	.p2align 4
	.p2align 3
.L5:
	vmovupd	(%r14,%rdx), %ymm0
	vfmadd213pd	(%rcx,%rdx), %ymm2, %ymm0
	addq	$1, %rsi
	vfmadd231pd	0(%r13,%rdx), %ymm1, %ymm0
	vmovupd	%ymm0, (%rcx,%rdx)
	addq	$32, %rdx
	cmpq	%r8, %rsi
	jne	.L5
	cmpq	%r12, %rbx
	je	.L48
	movq	-64(%rsp), %r14
	leaq	1(%r12), %rdx
	movq	%r14, %rsi
	cmpq	$1, %r14
	je	.L9
.L4:
	movq	-56(%rsp), %r14
	vmovddup	%xmm3, %xmm1
	vmovddup	8(%r11,%r9,8), %xmm0
	leaq	(%r14,%rax), %r13
	leaq	(%rdi,%r13,8), %r14
	movq	-48(%rsp), %r13
	vmovupd	(%r14), %xmm4
	addq	%r10, %r13
	addq	%rax, %r13
	leaq	1(%r10,%rax), %rax
	vfmadd132pd	(%r15,%rax,8), %xmm4, %xmm1
	vfmadd132pd	(%r15,%r13,8), %xmm1, %xmm0
	vmovupd	%xmm0, (%r14)
	testb	$1, %sil
	je	.L10
	andq	$-2, %rsi
	addq	%rsi, %rdx
.L9:
	movq	-16(%rsp), %rax
	vmovsd	8(%r11,%r9,8), %xmm6
	addq	%rdx, %rax
	addq	%r10, %rdx
	vmovsd	(%rdi,%rax,8), %xmm5
	leaq	(%rdx,%rbx), %rsi
	vfmadd132sd	(%r15,%rdx,8), %xmm5, %xmm3
	vfmadd231sd	(%r15,%rsi,8), %xmm6, %xmm3
	vmovsd	%xmm3, (%rdi,%rax,8)
.L10:
	addq	$2, %r9
	addq	-32(%rsp), %r10
	cmpq	(%rsp), %r9
	jne	.L11
.L41:
	movq	-96(%rsp), %r13
	movq	-104(%rsp), %r14
.L3:
	movq	(%rsp), %rax
	movq	-88(%rsp), %rdi
	movq	%rax, %r8
	leaq	(%rdi,%r13), %r9
	imulq	%rbx, %r8
	vmovsd	(%r9,%rax,8), %xmm2
	addq	-112(%rsp), %r8
	cmpq	$2, -24(%rsp)
	jbe	.L23
.L19:
	movq	-8(%rsp), %rax
	movq	%rbx, %rdi
	leaq	(%r14,%r13), %rcx
	xorl	%edx, %edx
	shrq	$2, %rdi
	vbroadcastsd	%xmm2, %ymm1
	leaq	(%rax,%r8,8), %rsi
	xorl	%eax, %eax
	.p2align 5
	.p2align 4
	.p2align 3
.L13:
	vmovupd	(%rsi,%rax), %ymm0
	vfmadd213pd	(%rcx,%rax), %ymm1, %ymm0
	addq	$1, %rdx
	vmovupd	%ymm0, (%rcx,%rax)
	addq	$32, %rax
	cmpq	%rdx, %rdi
	jne	.L13
	movq	%r12, %rdx
	leaq	1(%r12), %rax
	cmpq	%rbx, %r12
	je	.L14
.L12:
	movq	%rbx, %rcx
	subq	%rdx, %rcx
	cmpq	$1, %rcx
	je	.L15
.L18:
	movq	-16(%rsp), %rdi
	vmovddup	%xmm2, %xmm0
	leaq	1(%rdx,%rdi), %rsi
	movq	-72(%rsp), %rdi
	leaq	1(%rdx,%r8), %rdx
	vmovupd	(%rdi,%rsi,8), %xmm7
	vfmadd132pd	(%r15,%rdx,8), %xmm7, %xmm0
	vmovupd	%xmm0, (%rdi,%rsi,8)
	testb	$1, %cl
	je	.L14
	andq	$-2, %rcx
	addq	%rcx, %rax
.L15:
	movq	-16(%rsp), %rdi
	leaq	(%rdi,%rax), %rdx
	movq	-72(%rsp), %rdi
	addq	%r8, %rax
	vmovsd	(%rdi,%rdx,8), %xmm7
	vfmadd132sd	(%r15,%rax,8), %xmm7, %xmm2
	vmovsd	%xmm2, (%rdi,%rdx,8)
.L14:
	addq	$1, (%rsp)
	movq	(%rsp), %rax
	cmpq	%rax, %rbx
	jl	.L17
	vmovsd	(%r9,%rax,8), %xmm2
	addq	%rbx, %r8
	movl	$1, %eax
	xorl	%edx, %edx
	cmpq	$2, -24(%rsp)
	ja	.L19
	movq	%rbx, %rcx
	jmp	.L18
	.p2align 4,,10
	.p2align 3
.L48:
	addq	$2, %r9
	cmpq	%r9, (%rsp)
	je	.L41
	vmovsd	(%r11,%r9,8), %xmm3
	addq	-32(%rsp), %r10
	jmp	.L8
	.p2align 4,,10
	.p2align 3
.L17:
	addq	$1, -80(%rsp)
	movq	-80(%rsp), %rax
	addq	%rbx, -16(%rsp)
	cmpq	-48(%rsp), %rax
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
	movl	$3, %esi
	xorl	%eax, %eax
	movl	$1, %edx
	jmp	.L4
.L23:
	xorl	%edx, %edx
	movl	$1, %eax
	jmp	.L12
.L21:
	movq	-16(%rsp), %rax
	movq	$1, (%rsp)
	leaq	0(,%rax,8), %r13
	jmp	.L3
.L44:
	ret
	.size	k_dgemm, .-k_dgemm
	.section	.note.GNU-stack,"",@progbits
