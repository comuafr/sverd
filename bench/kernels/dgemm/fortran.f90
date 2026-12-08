subroutine k_dgemm(n, a, b, c) bind(C, name="k_dgemm")
  use iso_c_binding
  implicit none
  integer(c_long), value :: n
  real(c_double), intent(in) :: a(n, n), b(n, n)
  real(c_double), intent(inout) :: c(n, n)
  integer(c_long) :: i, j, k
  do j = 1, n
    do k = 1, n
      do i = 1, n
        c(i, j) = c(i, j) + a(i, k) * b(k, j)
      end do
    end do
  end do
end subroutine
