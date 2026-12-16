	.file	"fortran.f90"
	.text
	.p2align 4
	.globl	__integrate_mod_MOD___copy___iso_c_binding_C_ptr
	.type	__integrate_mod_MOD___copy___iso_c_binding_C_ptr, @function
__integrate_mod_MOD___copy___iso_c_binding_C_ptr:
	movq	(%rdi), %rax
	movq	%rax, (%rsi)
	ret
	.size	__integrate_mod_MOD___copy___iso_c_binding_C_ptr, .-__integrate_mod_MOD___copy___iso_c_binding_C_ptr
	.p2align 4
	.globl	__integrate_mod_MOD___copy___iso_c_binding_C_funptr
	.type	__integrate_mod_MOD___copy___iso_c_binding_C_funptr, @function
__integrate_mod_MOD___copy___iso_c_binding_C_funptr:
	movq	(%rdi), %rax
	movq	%rax, (%rsi)
	ret
	.size	__integrate_mod_MOD___copy___iso_c_binding_C_funptr, .-__integrate_mod_MOD___copy___iso_c_binding_C_funptr
	.p2align 4
	.globl	__integrate_mod_MOD_square_law
	.type	__integrate_mod_MOD_square_law, @function
__integrate_mod_MOD_square_law:
	movq	__integrate_mod_MOD_coeff@GOTPCREL(%rip), %rax
	vmovsd	(%rdi), %xmm1
	vmulsd	(%rax), %xmm1, %xmm0
	vmulsd	%xmm1, %xmm0, %xmm0
	ret
	.size	__integrate_mod_MOD_square_law, .-__integrate_mod_MOD_square_law
	.p2align 4
	.globl	__integrate_mod_MOD_integrate
	.type	__integrate_mod_MOD_integrate, @function
__integrate_mod_MOD_integrate:
	pushq	%r13
	pushq	%r12
	pushq	%rbp
	pushq	%rbx
	subq	$56, %rsp
	movq	(%rcx), %rbp
	testq	%rbp, %rbp
	jle	.L8
	vmovsd	(%rsi), %xmm5
	vmovsd	(%rdx), %xmm1
	vxorpd	%xmm6, %xmm6, %xmm6
	movq	%rdi, %r12
	vcvtsi2sdq	%rbp, %xmm6, %xmm0
	xorl	%ebx, %ebx
	vsubsd	%xmm5, %xmm1, %xmm1
	vmovsd	%xmm5, 24(%rsp)
	vdivsd	%xmm0, %xmm1, %xmm7
	vxorpd	%xmm1, %xmm1, %xmm1
	vmovsd	%xmm7, 8(%rsp)
	.p2align 4
	.p2align 3
.L7:
	vxorpd	%xmm3, %xmm3, %xmm3
	vmovsd	24(%rsp), %xmm4
	vmovsd	%xmm1, 16(%rsp)
	leaq	40(%rsp), %rdi
	vcvtsi2sdq	%rbx, %xmm3, %xmm0
	vaddsd	.LC1(%rip), %xmm0, %xmm0
	vfmadd132sd	8(%rsp), %xmm4, %xmm0
	addq	$1, %rbx
	vmovsd	%xmm0, 40(%rsp)
	call	*%r12
	vmovsd	16(%rsp), %xmm1
	vfmadd231sd	8(%rsp), %xmm0, %xmm1
	cmpq	%rbx, %rbp
	jne	.L7
	addq	$56, %rsp
	vmovapd	%xmm1, %xmm0
	popq	%rbx
	popq	%rbp
	popq	%r12
	popq	%r13
	ret
	.p2align 4,,10
	.p2align 3
.L8:
	addq	$56, %rsp
	vxorpd	%xmm1, %xmm1, %xmm1
	popq	%rbx
	vmovapd	%xmm1, %xmm0
	popq	%rbp
	popq	%r12
	popq	%r13
	ret
	.size	__integrate_mod_MOD_integrate, .-__integrate_mod_MOD_integrate
	.p2align 4
	.globl	k_integrate
	.type	k_integrate, @function
k_integrate:
	subq	$40, %rsp
	movq	__integrate_mod_MOD_coeff@GOTPCREL(%rip), %rax
	movq	%rdi, 8(%rsp)
	leaq	8(%rsp), %rcx
	leaq	16(%rsp), %rdx
	movq	__integrate_mod_MOD_square_law@GOTPCREL(%rip), %rdi
	leaq	24(%rsp), %rsi
	vmovsd	%xmm0, 24(%rsp)
	vmovsd	%xmm1, 16(%rsp)
	vmovsd	%xmm2, (%rax)
	call	__integrate_mod_MOD_integrate@PLT
	addq	$40, %rsp
	ret
	.size	k_integrate, .-k_integrate
	.globl	__integrate_mod_MOD_coeff
	.bss
	.align 8
	.type	__integrate_mod_MOD_coeff, @object
	.size	__integrate_mod_MOD_coeff, 8
__integrate_mod_MOD_coeff:
	.zero	8
	.globl	__integrate_mod_MOD___vtab___iso_c_binding_C_ptr
	.section	.data.rel,"aw"
	.align 32
	.type	__integrate_mod_MOD___vtab___iso_c_binding_C_ptr, @object
	.size	__integrate_mod_MOD___vtab___iso_c_binding_C_ptr, 56
__integrate_mod_MOD___vtab___iso_c_binding_C_ptr:
	.long	0
	.zero	4
	.quad	8
	.quad	0
	.quad	__integrate_mod_MOD___def_init___iso_c_binding_C_ptr
	.quad	__integrate_mod_MOD___copy___iso_c_binding_C_ptr
	.quad	0
	.quad	0
	.globl	__integrate_mod_MOD___vtab___iso_c_binding_C_funptr
	.align 32
	.type	__integrate_mod_MOD___vtab___iso_c_binding_C_funptr, @object
	.size	__integrate_mod_MOD___vtab___iso_c_binding_C_funptr, 56
__integrate_mod_MOD___vtab___iso_c_binding_C_funptr:
	.long	0
	.zero	4
	.quad	8
	.quad	0
	.quad	__integrate_mod_MOD___def_init___iso_c_binding_C_funptr
	.quad	__integrate_mod_MOD___copy___iso_c_binding_C_funptr
	.quad	0
	.quad	0
	.globl	__integrate_mod_MOD___def_init___iso_c_binding_C_ptr
	.bss
	.align 8
	.type	__integrate_mod_MOD___def_init___iso_c_binding_C_ptr, @object
	.size	__integrate_mod_MOD___def_init___iso_c_binding_C_ptr, 8
__integrate_mod_MOD___def_init___iso_c_binding_C_ptr:
	.zero	8
	.globl	__integrate_mod_MOD___def_init___iso_c_binding_C_funptr
	.align 8
	.type	__integrate_mod_MOD___def_init___iso_c_binding_C_funptr, @object
	.size	__integrate_mod_MOD___def_init___iso_c_binding_C_funptr, 8
__integrate_mod_MOD___def_init___iso_c_binding_C_funptr:
	.zero	8
	.section	.rodata.cst8,"aM",@progbits,8
	.align 8
.LC1:
	.long	0
	.long	1071644672
	.section	.note.GNU-stack,"",@progbits
