subroutine k_transpose(n, a, b) bind(C, name="k_transpose")
  use iso_c_binding
  implicit none
  integer(c_long), value :: n
  real(c_double), intent(in) :: a(n, n)
  real(c_double), intent(out) :: b(n, n)
  b = transpose(a)
end subroutine
