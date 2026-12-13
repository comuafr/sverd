double precision function ddot(n, x, incx, y, incy)
  integer :: n, incx, incy, i
  double precision :: x(*), y(*)
  ddot = 0d0
  do i = 1, n
     ddot = ddot + x(1 + (i-1)*incx) * y(1 + (i-1)*incy)
  end do
end function
subroutine SCALE2(trans, n, alpha, x)
  character(len=*) :: trans
  integer :: n, i
  double precision :: alpha, x(*)
  do i = 1, n
     x(i) = alpha * x(i)
     if (trans(1:1) == 'N') x(i) = -x(i)
  end do
  x(1) = x(1) + len(trans)
end subroutine
integer function isum(n, v)
  integer :: n, v(n)
  isum = sum(v)
end function
