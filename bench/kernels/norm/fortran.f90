function k_norm(n, x) result(r) bind(C, name="k_norm")
  use iso_c_binding
  implicit none
  integer(c_long), value :: n
  real(c_double), intent(in) :: x(n)
  real(c_double) :: r
  r = sqrt(sum(x * x))
end function
