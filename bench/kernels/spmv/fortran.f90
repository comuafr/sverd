! The CSR arrays keep their 0-based C indices, hence the 0 lower bounds.
subroutine k_spmv(nrows, rowptr, col, val, x, y) bind(C, name="k_spmv")
  use iso_c_binding
  implicit none
  integer(c_long), value :: nrows
  integer(c_int), intent(in) :: rowptr(0:nrows), col(0:*)
  real(c_double), intent(in) :: val(0:*), x(0:*)
  real(c_double), intent(out) :: y(0:nrows-1)
  integer(c_long) :: i
  integer(c_int) :: k
  real(c_double) :: s
  do i = 0, nrows - 1
    s = 0.0d0
    do k = rowptr(i), rowptr(i + 1) - 1
      s = s + val(k) * x(col(k))
    end do
    y(i) = s
  end do
end subroutine
