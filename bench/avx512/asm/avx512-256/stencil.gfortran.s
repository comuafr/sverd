	.file	"fortran.f90"
	.text
	.p2align 4
	.type	sweep.0, @function
sweep.0:
	movq	(%r10), %rcx
	cmpq	$2, %rcx
	jle	.L24
	pushq	%rbp
	movq	%rsp, %rbp
	pushq	%r15
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%rbx
	andq	$-32, %rsp
	movq	8(%r10), %rbx
	movq	%rbx, -48(%rsp)
	cmpq	$2, %rbx
	jle	.L22
	xorl	%r11d, %r11d
	testq	%rbx, %rbx
	movq	%rdi, %r14
	vmovsd	.LC1(%rip), %xmm9
	cmovns	%rbx, %r11
	subq	$2, %rcx
	vmovq	%rsi, %xmm1
	movq	$-1, %r10
	movq	%rcx, -24(%rsp)
	movq	%rbx, %rcx
	leaq	-3(%rbx), %rbx
	leaq	0(,%r11,8), %rax
	movq	%rbx, -16(%rsp)
	xorl	%ebx, %ebx
	vmovddup	%xmm9, %xmm8
	vmovq	%rax, %xmm3
	movq	%r11, %rax
	vbroadcastsd	%xmm9, %ymm2
	notq	%rax
	vmovq	%xmm3, %r15
	leaq	(%rax,%r11,2), %r9
	leaq	0(,%r9,8), %rdx
	leaq	24(%rdi,%rdx), %rax
	leaq	-2(%rcx), %rdi
	leaq	16(%rsi,%rdx), %rdx
	movq	$-8, %rsi
	movq	%rdi, %rcx
	movq	%rdi, -32(%rsp)
	subq	%r15, %rsi
	andq	$-4, %rdi
	shrq	$2, %rcx
	movq	%r14, %r15
	movq	%rsi, -40(%rsp)
	vmovq	%xmm3, %rsi
	movq	%rdi, -56(%rsp)
	subq	$8, %rsi
	vmovq	%rsi, %xmm7
	.p2align 4
	.p2align 3
.L5:
	movq	%r9, %rsi
	addq	%r11, %r9
	cmpq	$2, -16(%rsp)
	jbe	.L28
	movq	-40(%rsp), %rdi
	leaq	-16(%rax), %r14
	xorl	%r8d, %r8d
	leaq	(%rdi,%rax), %r13
	vmovq	%xmm7, %rdi
	leaq	(%rdi,%rax), %r12
	xorl	%edi, %edi
	.p2align 6
	.p2align 4
	.p2align 3
.L6:
	vmovupd	(%rax,%rdi), %ymm0
	vaddpd	(%r14,%rdi), %ymm0, %ymm0
	addq	$1, %r8
	vaddpd	0(%r13,%rdi), %ymm0, %ymm0
	vaddpd	(%r12,%rdi), %ymm0, %ymm0
	vmulpd	%ymm2, %ymm0, %ymm0
	vmovupd	%ymm0, (%rdx,%rdi)
	addq	$32, %rdi
	cmpq	%r8, %rcx
	jne	.L6
	testb	$3, -32(%rsp)
	je	.L7
	movq	-56(%rsp), %r14
	movq	%r14, %rdi
	leaq	1(%r14), %r8
.L3:
	movq	-48(%rsp), %r12
	subq	%rdi, %r12
	cmpq	$3, %r12
	je	.L8
	leaq	-2(%r12), %r14
	leaq	1(%rdi,%rsi), %r13
	movq	%r14, -8(%rsp)
	leaq	2(%rdi,%r10), %r14
	addq	%r11, %rdi
	vmovupd	(%r15,%r13,8), %xmm0
	leaq	2(%rsi,%rdi), %rdi
	vaddpd	16(%r15,%r13,8), %xmm0, %xmm0
	andl	$1, %r12d
	vaddpd	(%r15,%r14,8), %xmm0, %xmm0
	vaddpd	(%r15,%rdi,8), %xmm0, %xmm0
	vmovq	%xmm1, %rdi
	vmulpd	%xmm8, %xmm0, %xmm0
	vmovupd	%xmm0, 8(%rdi,%r13,8)
	je	.L7
	movq	-8(%rsp), %r14
	andq	$-2, %r14
	addq	%r14, %r8
.L8:
	leaq	1(%r8,%rsi), %rdi
	addq	%r8, %rsi
	vmovsd	16(%r15,%rsi,8), %xmm0
	vaddsd	(%r15,%rsi,8), %xmm0, %xmm0
	leaq	1(%r8,%r10), %rsi
	vaddsd	(%r15,%rsi,8), %xmm0, %xmm0
	leaq	1(%r9,%r8), %rsi
	vaddsd	(%r15,%rsi,8), %xmm0, %xmm0
	vmovq	%xmm1, %rsi
	vmulsd	%xmm9, %xmm0, %xmm0
	vmovsd	%xmm0, (%rsi,%rdi,8)
.L7:
	vmovq	%xmm3, %rsi
	addq	$1, %rbx
	addq	%r11, %r10
	addq	%rsi, %rax
	addq	%rsi, %rdx
	cmpq	-24(%rsp), %rbx
	jne	.L5
	vzeroupper
.L22:
	leaq	-40(%rbp), %rsp
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%r15
	popq	%rbp
	ret
.L28:
	xorl	%edi, %edi
	movl	$1, %r8d
	jmp	.L3
.L24:
	ret
	.size	sweep.0, .-sweep.0
	.p2align 4
	.globl	k_stencil
	.type	k_stencil, @function
k_stencil:
	pushq	%r13
	pushq	%r12
	pushq	%rbp
	pushq	%rbx
	subq	$56, %rsp
	movq	%rdi, 24(%rsp)
	movq	%rsi, 16(%rsp)
	testq	%r8, %r8
	jle	.L33
	movq	%r8, %r13
	movq	%rcx, %r12
	movq	%rdx, %rbp
	movl	$1, %ebx
	leaq	16(%rsp), %r10
	.p2align 4
	.p2align 3
.L31:
	movq	%r12, %rsi
	movq	%rbp, %rdi
	movq	%r10, 8(%rsp)
	addq	$1, %rbx
	call	sweep.0
	movq	8(%rsp), %r10
	movq	%rbp, %rsi
	movq	%r12, %rdi
	call	sweep.0
	cmpq	%rbx, %r13
	movq	8(%rsp), %r10
	jge	.L31
.L33:
	addq	$56, %rsp
	popq	%rbx
	popq	%rbp
	popq	%r12
	popq	%r13
	ret
	.size	k_stencil, .-k_stencil
	.section	.rodata.cst8,"aM",@progbits,8
	.align 8
.LC1:
	.long	0
	.long	1070596096
	.section	.note.GNU-stack,"",@progbits
