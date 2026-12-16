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
	movq	24(%rbp), %r12
	pushq	%rbx
	movq	16(%rbp), %rbx
	testq	%rdi, %rdi
	jle	.L17
	leaq	-1(%rdi), %rax
	cmpq	$6, %rax
	jbe	.L10
	vbroadcastsd	.LC2(%rip), %zmm12
	movq	%rdi, %r14
	xorl	%r11d, %r11d
	xorl	%r13d, %r13d
	shrq	$3, %r14
	leaq	1(%rdi), %r10
	.p2align 4
	.p2align 3
.L5:
	vmovupd	(%rsi,%r11), %zmm11
	vmovupd	(%rdx,%r11), %zmm10
	vmovupd	(%rcx,%r11), %zmm9
	movl	$1, %eax
	vxorpd	%xmm6, %xmm6, %xmm6
	vmovapd	%zmm6, %zmm7
	vmovapd	%zmm6, %zmm8
	.p2align 4
	.p2align 3
.L4:
	vbroadcastsd	-8(%rsi,%rax,8), %zmm5
	vbroadcastsd	-8(%rcx,%rax,8), %zmm1
	vsubpd	%zmm11, %zmm5, %zmm2
	vbroadcastsd	-8(%rdx,%rax,8), %zmm5
	vsubpd	%zmm9, %zmm1, %zmm4
	vbroadcastsd	-8(%r8,%rax,8), %zmm1
	incq	%rax
	vsubpd	%zmm10, %zmm5, %zmm3
	vmulpd	%zmm3, %zmm3, %zmm0
	vfmadd231pd	%zmm2, %zmm2, %zmm0
	vfmadd231pd	%zmm4, %zmm4, %zmm0
	vaddpd	%zmm12, %zmm0, %zmm0
	vsqrtpd	%zmm0, %zmm5
	vmulpd	%zmm0, %zmm5, %zmm0
	vdivpd	%zmm0, %zmm1, %zmm0
	vfmadd231pd	%zmm0, %zmm4, %zmm6
	vfmadd231pd	%zmm0, %zmm3, %zmm7
	vfmadd231pd	%zmm0, %zmm2, %zmm8
	cmpq	%rax, %r10
	jne	.L4
	incq	%r13
	vmovupd	%zmm8, (%r9,%r11)
	vmovupd	%zmm7, (%rbx,%r11)
	vmovupd	%zmm6, (%r12,%r11)
	addq	$64, %r11
	cmpq	%r13, %r14
	jne	.L5
	testb	$7, %dil
	je	.L16
	movq	%rdi, %r11
	andq	$-8, %r11
	incq	%r11
	vzeroupper
.L3:
	vmovsd	.LC2(%rip), %xmm11
	.p2align 4
	.p2align 3
.L8:
	vmovsd	-8(%rsi,%r11,8), %xmm10
	vmovsd	-8(%rdx,%r11,8), %xmm9
	vmovsd	-8(%rcx,%r11,8), %xmm8
	vxorpd	%xmm5, %xmm5, %xmm5
	vmovapd	%xmm5, %xmm6
	movl	$1, %eax
	vmovapd	%xmm5, %xmm7
	.p2align 4
	.p2align 3
.L7:
	vmovsd	-8(%rdx,%rax,8), %xmm2
	vmovsd	-8(%rsi,%rax,8), %xmm3
	vmovsd	-8(%rcx,%rax,8), %xmm1
	vsubsd	%xmm9, %xmm2, %xmm2
	vsubsd	%xmm10, %xmm3, %xmm3
	vsubsd	%xmm8, %xmm1, %xmm1
	vmulsd	%xmm2, %xmm2, %xmm0
	vfmadd231sd	%xmm3, %xmm3, %xmm0
	vfmadd231sd	%xmm1, %xmm1, %xmm0
	vaddsd	%xmm11, %xmm0, %xmm0
	vsqrtsd	%xmm0, %xmm0, %xmm4
	vmulsd	%xmm0, %xmm4, %xmm4
	vmovsd	-8(%r8,%rax,8), %xmm0
	incq	%rax
	vdivsd	%xmm4, %xmm0, %xmm0
	vfmadd231sd	%xmm3, %xmm0, %xmm7
	vfmadd231sd	%xmm2, %xmm0, %xmm6
	vfmadd231sd	%xmm1, %xmm0, %xmm5
	cmpq	%rax, %r10
	jne	.L7
	vmovsd	%xmm7, -8(%r9,%r11,8)
	vmovsd	%xmm6, -8(%rbx,%r11,8)
	vmovsd	%xmm5, -8(%r12,%r11,8)
	incq	%r11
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
