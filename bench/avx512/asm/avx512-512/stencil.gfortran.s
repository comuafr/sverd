	.file	"fortran.f90"
	.text
	.p2align 4
	.type	sweep.0, @function
sweep.0:
	vmovq	%rsi, %xmm1
	movq	(%r10), %rsi
	cmpq	$2, %rsi
	jle	.L30
	pushq	%rbp
	movq	%rsp, %rbp
	pushq	%r15
	pushq	%r14
	pushq	%r13
	pushq	%r12
	pushq	%rbx
	andq	$-64, %rsp
	movq	8(%r10), %rbx
	movq	%rbx, -32(%rsp)
	cmpq	$2, %rbx
	jle	.L28
	xorl	%r12d, %r12d
	testq	%rbx, %rbx
	movq	%rdi, %r15
	vmovq	%xmm1, %r8
	cmovns	%rbx, %r12
	vmovsd	.LC1(%rip), %xmm7
	movq	$-1, %r11
	xorl	%r13d, %r13d
	movq	%r12, %rdi
	leaq	(%r12,%r12), %rcx
	leaq	0(,%r12,8), %rax
	notq	%rdi
	vmovq	%rax, %xmm3
	leaq	(%rcx,%rdi), %r10
	addq	%r12, %rcx
	leaq	0(,%r10,8), %rdx
	leaq	8(%r15,%rdx), %rax
	leaq	16(%r8,%rdx), %rdx
	leaq	(%rcx,%rdi), %r8
	leaq	-2(%rsi), %rcx
	leaq	-2(%rbx), %rdi
	movq	%rcx, -24(%rsp)
	leaq	-3(%rbx), %rcx
	vmovddup	%xmm7, %xmm6
	movq	%rcx, -16(%rsp)
	movq	%rdi, %rcx
	movq	%rdi, -40(%rsp)
	andq	$-8, %rdi
	movq	%rdi, -48(%rsp)
	vbroadcastsd	%xmm7, %ymm5
	vbroadcastsd	%xmm7, %zmm2
	shrq	$3, %rcx
	movq	%rcx, -8(%rsp)
	.p2align 4
	.p2align 3
.L5:
	cmpq	$6, -16(%rsp)
	jbe	.L34
	movq	-8(%rsp), %rcx
	leaq	16(%rax), %r14
	leaq	16(%r15,%r11,8), %rbx
	leaq	16(%r15,%r8,8), %r9
	xorl	%esi, %esi
	xorl	%edi, %edi
	.p2align 6
	.p2align 4
	.p2align 3
.L6:
	vmovupd	(%r14,%rsi), %zmm0
	vaddpd	(%rax,%rsi), %zmm0, %zmm0
	incq	%rdi
	vaddpd	(%rbx,%rsi), %zmm0, %zmm0
	vaddpd	(%r9,%rsi), %zmm0, %zmm0
	vmulpd	%zmm2, %zmm0, %zmm0
	vmovupd	%zmm0, (%rdx,%rsi)
	addq	$64, %rsi
	cmpq	%rdi, %rcx
	jne	.L6
	movq	%rcx, -8(%rsp)
	testb	$7, -40(%rsp)
	je	.L7
	movq	-48(%rsp), %rbx
	movq	%rbx, %rsi
	leaq	1(%rbx), %r9
.L3:
	movq	-32(%rsp), %rdi
	subq	%rsi, %rdi
	leaq	-3(%rdi), %rbx
	cmpq	$2, %rbx
	jbe	.L13
	leaq	1(%rsi,%r10), %r14
	leaq	2(%r11,%rsi), %rcx
	leaq	-2(%rdi), %rbx
	vmovupd	(%r15,%r14,8), %ymm0
	vaddpd	16(%r15,%r14,8), %ymm0, %ymm0
	vaddpd	(%r15,%rcx,8), %ymm0, %ymm0
	leaq	2(%r8,%rsi), %rcx
	vaddpd	(%r15,%rcx,8), %ymm0, %ymm0
	vmovq	%xmm1, %rcx
	vmulpd	%ymm5, %ymm0, %ymm0
	vmovupd	%ymm0, 8(%rcx,%r14,8)
	testb	$3, %bl
	je	.L7
	andq	$-4, %rbx
	addq	%rbx, %r9
.L8:
	subq	%rbx, %rdi
	cmpq	$3, %rdi
	je	.L10
	addq	%rbx, %rsi
	leaq	-2(%rdi), %rcx
	andl	$1, %edi
	leaq	1(%rsi,%r10), %rbx
	leaq	2(%r11,%rsi), %r14
	leaq	2(%r8,%rsi), %rsi
	vmovupd	(%r15,%rbx,8), %xmm0
	vaddpd	16(%r15,%rbx,8), %xmm0, %xmm0
	vaddpd	(%r15,%r14,8), %xmm0, %xmm0
	vaddpd	(%r15,%rsi,8), %xmm0, %xmm0
	vmovq	%xmm1, %rsi
	vmulpd	%xmm6, %xmm0, %xmm0
	vmovupd	%xmm0, 8(%rsi,%rbx,8)
	je	.L7
	andq	$-2, %rcx
	addq	%rcx, %r9
.L10:
	leaq	(%r10,%r9), %rdi
	leaq	2(%r9,%r10), %rbx
	leaq	1(%r9,%r10), %rsi
	vmovq	%xmm1, %rcx
	vmovsd	(%r15,%rbx,8), %xmm0
	vaddsd	(%r15,%rdi,8), %xmm0, %xmm0
	leaq	1(%r11,%r9), %rdi
	vaddsd	(%r15,%rdi,8), %xmm0, %xmm0
	leaq	1(%r8,%r9), %rdi
	vaddsd	(%r15,%rdi,8), %xmm0, %xmm0
	vmulsd	%xmm7, %xmm0, %xmm0
	vmovsd	%xmm0, (%rcx,%rsi,8)
.L7:
	vmovq	%xmm3, %rbx
	incq	%r13
	addq	%r12, %r10
	addq	%r12, %r11
	addq	%rbx, %rax
	addq	%rbx, %rdx
	addq	%r12, %r8
	cmpq	%r13, -24(%rsp)
	jne	.L5
	vzeroupper
.L28:
	leaq	-40(%rbp), %rsp
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%r15
	popq	%rbp
	ret
.L34:
	xorl	%esi, %esi
	movl	$1, %r9d
	jmp	.L3
.L13:
	xorl	%ebx, %ebx
	jmp	.L8
.L30:
	ret
	.size	sweep.0, .-sweep.0
	.p2align 4
	.globl	k_stencil
	.type	k_stencil, @function
k_stencil:
	pushq	%r13
	vmovq	%rsi, %xmm1
	pushq	%r12
	pushq	%rbp
	pushq	%rbx
	vpinsrq	$1, %rdi, %xmm1, %xmm0
	subq	$56, %rsp
	vmovdqa	%xmm0, 16(%rsp)
	testq	%r8, %r8
	jle	.L39
	movq	%r8, %r13
	movq	%rcx, %r12
	movq	%rdx, %rbp
	movl	$1, %ebx
	leaq	16(%rsp), %r10
	.p2align 4
	.p2align 3
.L37:
	movq	%r12, %rsi
	movq	%rbp, %rdi
	movq	%r10, 8(%rsp)
	incq	%rbx
	call	sweep.0
	movq	8(%rsp), %r10
	movq	%rbp, %rsi
	movq	%r12, %rdi
	call	sweep.0
	cmpq	%rbx, %r13
	movq	8(%rsp), %r10
	jge	.L37
.L39:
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
