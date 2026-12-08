subroutine k_daxpy(n, a, x, y) bind(C, name="k_daxpy")
  use iso_c_binding
  implicit none
  integer(c_long), value :: n
  real(c_double), value :: a
  real(c_double), intent(in) :: x(n)
  real(c_double), intent(inout) :: y(n)
  y = y + a * x
end subroutine
