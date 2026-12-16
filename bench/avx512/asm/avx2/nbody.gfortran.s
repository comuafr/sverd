	.file	"fortran.f90"
	.text
	.p2align 4
	.globl	k_nbody
	.type	k_nbody, @function
k_nbody:
	pushq	%rbp
	movq	%rsp, %rbp
	pushq	%r14
	pushq	%r13
	pushq	%r12
	movq	%r9, %r12
	movq	16(%rbp), %r9
	pushq	%rbx
	movq	24(%rbp), %rbx
	testq	%rdi, %rdi
	jle	.L17
	leaq	-1(%rdi), %rax
	cmpq	$2, %rax
	jbe	.L10
	movq	%rdi, %r14
	xorl	%r11d, %r11d
	leaq	1(%rdi), %r10
	xorl	%r13d, %r13d
	vbroadcastsd	.LC2(%rip), %ymm11
	shrq	$2, %r14
	.p2align 4
	.p2align 3
.L5:
	vxorpd	%xmm5, %xmm5, %xmm5
	vmovupd	(%rsi,%r11), %ymm10
	movl	$1, %eax
	vmovupd	(%rdx,%r11), %ymm9
	vmovupd	(%rcx,%r11), %ymm8
	vmovapd	%ymm5, %ymm6
	vmovapd	%ymm5, %ymm7
	.p2align 4
	.p2align 3
.L4:
	vbroadcastsd	-8(%rdx,%rax,8), %ymm3
	vbroadcastsd	-8(%rsi,%rax,8), %ymm2
	vbroadcastsd	-8(%rcx,%rax,8), %ymm4
	vbroadcastsd	-8(%r8,%rax,8), %ymm1
	addq	$1, %rax
	vsubpd	%ymm9, %ymm3, %ymm3
	vsubpd	%ymm10, %ymm2, %ymm2
	vsubpd	%ymm8, %ymm4, %ymm4
	vmulpd	%ymm3, %ymm3, %ymm0
	vfmadd231pd	%ymm2, %ymm2, %ymm0
	vfmadd231pd	%ymm4, %ymm4, %ymm0
	vaddpd	%ymm11, %ymm0, %ymm0
	vsqrtpd	%ymm0, %ymm12
	vmulpd	%ymm0, %ymm12, %ymm0
	vdivpd	%ymm0, %ymm1, %ymm0
	vfmadd231pd	%ymm0, %ymm4, %ymm5
	vfmadd231pd	%ymm0, %ymm3, %ymm6
	vfmadd231pd	%ymm0, %ymm2, %ymm7
	cmpq	%rax, %r10
	jne	.L4
	addq	$1, %r13
	vmovupd	%ymm7, (%r12,%r11)
	vmovupd	%ymm6, (%r9,%r11)
	vmovupd	%ymm5, (%rbx,%r11)
	addq	$32, %r11
	cmpq	%r13, %r14
	jne	.L5
	testb	$3, %dil
	je	.L16
	movq	%rdi, %r11
	andq	$-4, %r11
	addq	$1, %r11
	vzeroupper
.L3:
	vmovsd	.LC2(%rip), %xmm10
.L8:
	vxorpd	%xmm4, %xmm4, %xmm4
	vmovsd	-8(%rsi,%r11,8), %xmm9
	vmovsd	-8(%rdx,%r11,8), %xmm8
	movl	$1, %eax
	vmovsd	-8(%rcx,%r11,8), %xmm7
	vmovapd	%xmm4, %xmm5
	vmovapd	%xmm4, %xmm6
	.p2align 4
	.p2align 3
.L7:
	vmovsd	-8(%rdx,%rax,8), %xmm2
	vmovsd	-8(%rsi,%rax,8), %xmm3
	vmovsd	-8(%rcx,%rax,8), %xmm1
	vsubsd	%xmm8, %xmm2, %xmm2
	vsubsd	%xmm9, %xmm3, %xmm3
	vsubsd	%xmm7, %xmm1, %xmm1
	vmulsd	%xmm2, %xmm2, %xmm0
	vfmadd231sd	%xmm3, %xmm3, %xmm0
	vfmadd231sd	%xmm1, %xmm1, %xmm0
	vaddsd	%xmm10, %xmm0, %xmm0
	vsqrtsd	%xmm0, %xmm0, %xmm11
	vmulsd	%xmm0, %xmm11, %xmm11
	vmovsd	-8(%r8,%rax,8), %xmm0
	addq	$1, %rax
	vdivsd	%xmm11, %xmm0, %xmm0
	vfmadd231sd	%xmm3, %xmm0, %xmm6
	vfmadd231sd	%xmm2, %xmm0, %xmm5
	vfmadd231sd	%xmm1, %xmm0, %xmm4
	cmpq	%rax, %r10
	jne	.L7
	vmovsd	%xmm6, -8(%r12,%r11,8)
	vmovsd	%xmm5, -8(%r9,%r11,8)
	vmovsd	%xmm4, -8(%rbx,%r11,8)
	addq	$1, %r11
	cmpq	%r11, %rdi
	jge	.L8
.L17:
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%rbp
	ret
.L16:
	vzeroupper
	popq	%rbx
	popq	%r12
	popq	%r13
	popq	%r14
	popq	%rbp
	ret
.L10:
	movl	$1, %r11d
	leaq	1(%rdi), %r10
	jmp	.L3
	.size	k_nbody, .-k_nbody
	.section	.rodata.cst8,"aM",@progbits,8
	.align 8
.LC2:
	.long	-1598689907
	.long	1051772663
	.section	.note.GNU-stack,"",@progbits
