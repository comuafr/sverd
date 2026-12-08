function k_expsum(n, x) result(s) bind(C, name="k_expsum")
  use iso_c_binding
  implicit none
  integer(c_long), value :: n
  real(c_double), intent(in) :: x(n)
  real(c_double) :: s
  s = sum(exp(x))
end function
