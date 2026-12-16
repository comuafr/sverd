	.file	"fortran.f90"
	.text
	.p2align 4
	.type	sweep.0, @function
sweep.0:
	pushq	%rbp
	movq	%rsp, %rbp
	pushq	%r15
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%rbx
	andq	$-32, %rsp
	movq	%rsi, -8(%rsp)
	movq	(%r10), %rcx
	cmpq	$2, %rcx
	jle	.L22
	movq	8(%r10), %r15
	movq	%r15, -72(%rsp)
	cmpq	$2, %r15
	jle	.L22
	xorl	%ebx, %ebx
	testq	%r15, %r15
	leaq	-2(%r15), %r14
	vmovsd	.LC1(%rip), %xmm3
	cmovns	%r15, %rbx
	subq	$2, %rcx
	movq	%r14, -48(%rsp)
	movq	$-1, %r11
	movq	%rcx, -32(%rsp)
	movq	%r14, %rcx
	andq	$-4, %r14
	movq	%rbx, %rax
	movq	%r14, -80(%rsp)
	vmovddup	%xmm3, %xmm2
	shrq	$2, %rcx
	notq	%rax
	leaq	0(,%rbx,8), %r9
	vbroadcastsd	%xmm3, %ymm1
	leaq	(%rax,%rbx,2), %r10
	movq	%r9, -40(%rsp)
	leaq	0(,%r10,8), %rdx
	leaq	24(%rdi,%rdx), %rax
	leaq	16(%rsi,%rdx), %rdx
	leaq	-3(%r15), %rsi
	xorl	%r15d, %r15d
	movq	%rsi, -24(%rsp)
	movq	$-8, %rsi
	subq	%r9, %rsi
	movq	%rsi, -56(%rsp)
	leaq	-8(%r9), %rsi
	movq	%rsi, -64(%rsp)
	.p2align 4
	.p2align 3
.L5:
	movq	%r10, %rsi
	addq	%rbx, %r10
	cmpq	$2, -24(%rsp)
	jbe	.L25
	movq	-56(%rsp), %r9
	leaq	-16(%rax), %r14
	xorl	%r8d, %r8d
	leaq	(%r9,%rax), %r13
	movq	-64(%rsp), %r9
	leaq	(%r9,%rax), %r12
	xorl	%r9d, %r9d
	.p2align 6
	.p2align 4
	.p2align 3
.L6:
	vmovupd	(%rax,%r8), %ymm0
	vaddpd	(%r14,%r8), %ymm0, %ymm0
	addq	$1, %r9
	vaddpd	0(%r13,%r8), %ymm0, %ymm0
	vaddpd	(%r12,%r8), %ymm0, %ymm0
	vmulpd	%ymm1, %ymm0, %ymm0
	vmovupd	%ymm0, (%rdx,%r8)
	addq	$32, %r8
	cmpq	%r9, %rcx
	jne	.L6
	testb	$3, -48(%rsp)
	je	.L7
	movq	-80(%rsp), %r14
	movq	%r14, %r8
	leaq	1(%r14), %r9
.L3:
	movq	-72(%rsp), %r12
	subq	%r8, %r12
	cmpq	$3, %r12
	je	.L8
	leaq	-2(%r12), %r14
	leaq	1(%r8,%rsi), %r13
	movq	%r14, -16(%rsp)
	leaq	2(%r8,%r11), %r14
	addq	%rbx, %r8
	vmovupd	(%rdi,%r13,8), %xmm0
	leaq	2(%rsi,%r8), %r8
	vaddpd	16(%rdi,%r13,8), %xmm0, %xmm0
	andl	$1, %r12d
	vaddpd	(%rdi,%r14,8), %xmm0, %xmm0
	vaddpd	(%rdi,%r8,8), %xmm0, %xmm0
	movq	-8(%rsp), %r8
	vmulpd	%xmm2, %xmm0, %xmm0
	vmovupd	%xmm0, 8(%r8,%r13,8)
	je	.L7
	movq	-16(%rsp), %r14
	andq	$-2, %r14
	addq	%r14, %r9
.L8:
	leaq	1(%r9,%rsi), %r8
	addq	%r9, %rsi
	vmovsd	16(%rdi,%rsi,8), %xmm0
	vaddsd	(%rdi,%rsi,8), %xmm0, %xmm0
	leaq	1(%r9,%r11), %rsi
	vaddsd	(%rdi,%rsi,8), %xmm0, %xmm0
	leaq	1(%r10,%r9), %rsi
	vaddsd	(%rdi,%rsi,8), %xmm0, %xmm0
	movq	-8(%rsp), %rsi
	vmulsd	%xmm3, %xmm0, %xmm0
	vmovsd	%xmm0, (%rsi,%r8,8)
.L7:
	movq	-40(%rsp), %rsi
	addq	$1, %r15
	addq	%rbx, %r11
	addq	%rsi, %rax
	addq	%rsi, %rdx
	cmpq	-32(%rsp), %r15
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
.L25:
	xorl	%r8d, %r8d
	movl	$1, %r9d
	jmp	.L3
	.size	sweep.0, .-sweep.0
	.p2align 4
	.globl	k_stencil
	.type	k_stencil, @function
k_stencil:
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%rbp
	pushq	%rbx
	subq	$32, %rsp
	movq	%rdi, 8(%rsp)
	movq	%rsi, (%rsp)
	testq	%r8, %r8
	jle	.L30
	movq	%r8, %r13
	movq	%rcx, %r12
	movq	%rdx, %rbp
	movl	$1, %ebx
	.p2align 4
	.p2align 3
.L28:
	movq	%rsp, %r10
	movq	%r12, %rsi
	movq	%rbp, %rdi
	addq	$1, %rbx
	call	sweep.0
	movq	%rsp, %r10
	movq	%rbp, %rsi
	movq	%r12, %rdi
	call	sweep.0
	cmpq	%rbx, %r13
	jge	.L28
.L30:
	addq	$32, %rsp
	popq	%rbx
	popq	%rbp
	popq	%r12
	popq	%r13
	popq	%r14
	ret
	.size	k_stencil, .-k_stencil
	.section	.rodata.cst8,"aM",@progbits,8
	.align 8
.LC1:
	.long	0
	.long	1070596096
	.section	.note.GNU-stack,"",@progbits
