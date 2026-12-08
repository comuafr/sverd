! The callback reads its parameter from a module variable: the usual Fortran
! idiom, which avoids passing an internal procedure (and its trampoline).
module integrate_mod
  use iso_c_binding
  implicit none
  real(c_double) :: coeff
contains
  function square_law(x) result(v)
    real(c_double), intent(in) :: x
    real(c_double) :: v
    v = coeff * x * x
  end function

  function integrate(f, a, b, n) result(s)
    interface
      function f(x) result(v)
        import :: c_double
        real(c_double), intent(in) :: x
        real(c_double) :: v
      end function
    end interface
    real(c_double), intent(in) :: a, b
    integer(c_long), intent(in) :: n
    real(c_double) :: s, h
    integer(c_long) :: i
    h = (b - a) / real(n, c_double)
    s = 0.0d0
    do i = 0, n - 1
      s = s + f(a + (real(i, c_double) + 0.5d0) * h) * h
    end do
  end function
end module

function k_integrate(a, b, n, k) result(r) bind(C, name="k_integrate")
  use iso_c_binding
  use integrate_mod
  implicit none
  real(c_double), value :: a, b, k
  integer(c_long), value :: n
  real(c_double) :: r
  coeff = k
  r = integrate(square_law, a, b, n)
end function
