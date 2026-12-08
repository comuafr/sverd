subroutine k_prefix(n, x, out) bind(C, name="k_prefix")
  use iso_c_binding
  implicit none
  integer(c_long), value :: n
  real(c_double), intent(in) :: x(n)
  real(c_double), intent(out) :: out(n)
  real(c_double) :: s
  integer(c_long) :: i
  s = 0.0d0
  do i = 1, n
    s = s + x(i)
    out(i) = s
  end do
end subroutine
