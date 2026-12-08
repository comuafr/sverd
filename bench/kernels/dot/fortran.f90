function k_dot(n, x, y) result(s) bind(C, name="k_dot")
  use iso_c_binding
  implicit none
  integer(c_long), value :: n
  real(c_double), intent(in) :: x(n), y(n)
  real(c_double) :: s
  s = dot_product(x, y)
end function
