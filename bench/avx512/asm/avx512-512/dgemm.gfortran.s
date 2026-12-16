	.file	"fortran.f90"
	.text
	.p2align 4
	.globl	k_dgemm
	.type	k_dgemm, @function
k_dgemm:
	testq	%rdi, %rdi
	jle	.L59
	pushq	%rbp
	leaq	1(%rdi), %rax
	movq	%rdi, %r8
	vmovq	%rdx, %xmm0
	movq	%rsp, %rbp
	pushq	%r15
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%rbx
	vmovq	%rax, %xmm6
	leaq	(%rdi,%rdi), %rax
	andq	$-64, %rsp
	vmovq	%rax, %xmm12
	leaq	-1(%rdi), %rax
	notq	%r8
	subq	$8, %rsp
	leaq	8(%rcx), %rdx
	movq	%rdi, %r10
	movq	%rdi, %r11
	vmovq	%rdx, %xmm5
	vmovdqa	%xmm6, %xmm8
	vmovq	%rsi, %xmm13
	vmovq	%rcx, %xmm14
	vmovq	%xmm0, %r14
	movq	%rax, -16(%rsp)
	leaq	-3(%rdi), %rax
	movq	$-1, -24(%rsp)
	movq	$1, -48(%rsp)
	andq	$-2, %rax
	movq	%r8, -64(%rsp)
	movq	%rax, -72(%rsp)
	leaq	8(%rsi), %rax
	andq	$-8, %r10
	vmovq	%rax, %xmm7
	leaq	8(%rsi,%rdi,8), %rax
	vmovq	%rax, %xmm10
	movq	%rdi, %rax
	andl	$7, %eax
	movq	%rax, -32(%rsp)
	decq	%rax
	movq	%rax, -40(%rsp)
	.p2align 4
	.p2align 3
.L26:
	cmpq	$2, %r11
	jle	.L27
	movq	-24(%rsp), %rax
	movq	-72(%rsp), %rsi
	movq	%r11, (%rsp)
	vmovq	%r14, %xmm11
	movq	$-1, %r13
	leaq	0(,%rax,8), %r12
	incq	%rax
	addq	$3, %rsi
	vmovq	%rax, %xmm1
	movq	%r11, %rax
	leaq	8(%r14,%r12), %rdi
	movq	%rsi, -8(%rsp)
	vmovq	%xmm5, %rsi
	movq	%r12, -56(%rsp)
	movq	%rdi, %r8
	vmovq	%xmm13, %r14
	leaq	(%rsi,%r12), %r9
	movl	$1, %r12d
	vmovq	%xmm14, %rsi
	shrq	$3, %rax
	.p2align 4
	.p2align 3
.L15:
	vmovsd	(%r8), %xmm4
	cmpq	$6, -16(%rsp)
	jbe	.L4
	movq	%r10, %rcx
	vmovq	%xmm12, %r15
.L8:
	vbroadcastsd	8(%r8), %zmm2
	leaq	0(,%r13,8), %r11
	vmovq	%xmm10, %rdi
	vmovq	%xmm7, %rbx
	addq	%r11, %rbx
	vbroadcastsd	%xmm4, %zmm3
	addq	%rdi, %r11
	xorl	%edx, %edx
	xorl	%edi, %edi
	.p2align 6
	.p2align 4
	.p2align 3
.L5:
	vmovupd	(%rbx,%rdx), %zmm0
	vfmadd213pd	(%r9,%rdx), %zmm3, %zmm0
	incq	%rdi
	vfmadd231pd	(%r11,%rdx), %zmm2, %zmm0
	vmovupd	%zmm0, (%r9,%rdx)
	addq	$64, %rdx
	cmpq	%rax, %rdi
	jne	.L5
	cmpq	(%rsp), %r10
	je	.L63
	movq	-32(%rsp), %rdi
	leaq	1(%r10), %rdx
	cmpq	$2, -40(%rsp)
	jbe	.L29
	leaq	0(%r13,%r10), %rbx
.L10:
	vmovq	%xmm1, %r15
	vbroadcastsd	%xmm4, %ymm0
	leaq	(%r15,%rcx), %r11
	leaq	(%rsi,%r11,8), %r15
	vmovq	%xmm8, %r11
	addq	%r11, %rbx
	leaq	1(%r13,%rcx), %r11
	vmovupd	(%r15), %ymm6
	vfmadd132pd	(%r14,%r11,8), %ymm6, %ymm0
	vbroadcastsd	8(%r8), %ymm6
	vfmadd231pd	(%r14,%rbx,8), %ymm6, %ymm0
	vmovupd	%ymm0, (%r15)
	testb	$3, %dil
	je	.L12
	movq	%rdi, %r11
	andq	$-4, %r11
	addq	%r11, %rdx
.L11:
	subq	%r11, %rdi
	cmpq	$1, %rdi
	je	.L13
.L9:
	addq	%r11, %rcx
	vmovq	%xmm1, %rbx
	vmovddup	%xmm4, %xmm0
	leaq	(%rbx,%rcx), %r11
	addq	%r13, %rcx
	vmovq	%xmm8, %rbx
	vmovupd	(%rsi,%r11,8), %xmm6
	vfmadd132pd	8(%r14,%rcx,8), %xmm6, %xmm0
	addq	%rcx, %rbx
	vmovddup	8(%r8), %xmm6
	vfmadd231pd	(%r14,%rbx,8), %xmm6, %xmm0
	vmovupd	%xmm0, (%rsi,%r11,8)
	testb	$1, %dil
	je	.L12
	andq	$-2, %rdi
	addq	%rdi, %rdx
.L13:
	movq	-24(%rsp), %rcx
	movq	(%rsp), %rbx
	vmovsd	8(%r8), %xmm3
	addq	%rdx, %rcx
	addq	%r13, %rdx
	vmovsd	(%rsi,%rcx,8), %xmm6
	vfmadd132sd	(%r14,%rdx,8), %xmm6, %xmm4
	leaq	(%rdx,%rbx), %rdi
	vfmadd231sd	(%r14,%rdi,8), %xmm3, %xmm4
	vmovsd	%xmm4, (%rsi,%rcx,8)
.L12:
	vmovq	%xmm12, %rcx
	addq	$2, %r12
	addq	$16, %r8
	addq	%rcx, %r13
	cmpq	-8(%rsp), %r12
	jne	.L15
.L55:
	movq	-56(%rsp), %r12
	movq	(%rsp), %r11
	vmovq	%xmm11, %r14
.L3:
	movq	-8(%rsp), %rdx
	movq	-24(%rsp), %rsi
	leaq	(%r14,%r12), %rax
	movq	%r11, %rcx
	vmovq	%rax, %xmm3
	vmovq	%xmm5, %rax
	addq	%r12, %rax
	vmovq	%xmm13, %rbx
	vmovq	%xmm14, %r9
	shrq	$3, %rcx
	movq	%rdx, %rdi
	leaq	1(%rsi), %r12
	imulq	%r11, %rdi
	addq	-64(%rsp), %rdi
	vmovq	%r12, %xmm9
.L25:
	vmovq	%xmm3, %r15
	vmovsd	(%r15,%rdx,8), %xmm2
	cmpq	$6, -16(%rsp)
	jbe	.L30
	movq	%r10, %r12
.L20:
	vmovq	%xmm7, %rsi
	vbroadcastsd	%xmm2, %zmm1
	xorl	%r8d, %r8d
	leaq	(%rsi,%rdi,8), %r13
	xorl	%esi, %esi
	.p2align 6
	.p2align 4
	.p2align 3
.L17:
	vmovupd	0(%r13,%rsi), %zmm0
	vfmadd213pd	(%rax,%rsi), %zmm1, %zmm0
	incq	%r8
	vmovupd	%zmm0, (%rax,%rsi)
	addq	$64, %rsi
	cmpq	%r8, %rcx
	jne	.L17
	cmpq	%r11, %r10
	je	.L18
	movq	%r11, %r8
	leaq	1(%r10), %rsi
	subq	%r12, %r8
	leaq	-1(%r8), %r13
	cmpq	$2, %r13
	jbe	.L31
.L64:
	vmovq	%xmm9, %r15
	vbroadcastsd	%xmm2, %ymm1
	leaq	(%r15,%r12), %r13
	leaq	1(%r12,%rdi), %r15
	vmovupd	(%r9,%r13,8), %ymm4
	vfmadd132pd	(%rbx,%r15,8), %ymm4, %ymm1
	vmovupd	%ymm1, (%r9,%r13,8)
	testb	$3, %r8b
	je	.L22
	movq	%r8, %r13
	andq	$-4, %r13
	addq	%r13, %rsi
.L21:
	subq	%r13, %r8
	cmpq	$1, %r8
	je	.L23
	addq	%r13, %r12
	vmovq	%xmm9, %r15
	vmovddup	%xmm2, %xmm1
	leaq	(%r15,%r12), %r13
	leaq	1(%rdi,%r12), %r12
	vmovupd	(%r9,%r13,8), %xmm4
	vfmadd132pd	(%rbx,%r12,8), %xmm4, %xmm1
	vmovupd	%xmm1, (%r9,%r13,8)
	testb	$1, %r8b
	je	.L22
	andq	$-2, %r8
	addq	%r8, %rsi
.L23:
	movq	-24(%rsp), %r15
	leaq	(%r15,%rsi), %r8
	addq	%rdi, %rsi
	vmovsd	(%r9,%r8,8), %xmm4
	vfmadd132sd	(%rbx,%rsi,8), %xmm4, %xmm2
	vmovsd	%xmm2, (%r9,%r8,8)
.L22:
	incq	%rdx
	addq	%r11, %rdi
	cmpq	%rdx, %r11
	jge	.L25
.L19:
	incq	-48(%rsp)
	vmovq	%xmm8, %rsi
	addq	%r11, -24(%rsp)
	movq	-48(%rsp), %rax
	cmpq	%rsi, %rax
	jne	.L26
	vzeroupper
	leaq	-40(%rbp), %rsp
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%r15
	popq	%rbp
	ret
	.p2align 4
	.p2align 3
.L63:
	addq	$2, %r12
	cmpq	%r12, -8(%rsp)
	je	.L55
	addq	$16, %r8
	addq	%r15, %r13
	vmovsd	(%r8), %xmm4
	jmp	.L8
.L4:
	movq	(%rsp), %rdi
	cmpq	$3, %rdi
	je	.L28
	movq	%r13, %rbx
	xorl	%ecx, %ecx
	movl	$1, %edx
	jmp	.L10
.L29:
	xorl	%r11d, %r11d
	jmp	.L11
.L18:
	incq	%rdx
	cmpq	%rdx, %r10
	jl	.L19
	vmovsd	(%r15,%rdx,8), %xmm2
	addq	%r10, %rdi
	jmp	.L20
.L30:
	xorl	%r12d, %r12d
	movq	%r11, %r8
	movl	$1, %esi
	subq	%r12, %r8
	leaq	-1(%r8), %r13
	cmpq	$2, %r13
	ja	.L64
.L31:
	xorl	%r13d, %r13d
	jmp	.L21
.L27:
	movq	-24(%rsp), %rax
	movq	$1, -8(%rsp)
	leaq	0(,%rax,8), %r12
	jmp	.L3
.L28:
	movl	$3, %edi
	xorl	%r11d, %r11d
	movl	$1, %edx
	xorl	%ecx, %ecx
	jmp	.L9
.L59:
	ret
	.size	k_dgemm, .-k_dgemm
	.section	.note.GNU-stack,"",@progbits
