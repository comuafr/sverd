! Reference dgemm and dgemv, with the interface of BLAS, for the tests of
! `extern "fortran"`: 'N' and 'T' for dgemv, 'N', 'N' for dgemm.
subroutine dgemv(trans, m, n, alpha, a, lda, x, incx, beta, y, incy)
  character :: trans
  integer :: m, n, lda, incx, incy, i, j
  double precision :: alpha, beta, a(lda, *), x(*), y(*)
  if (trans == 'N') then
     do i = 1, m
        y(1 + (i-1)*incy) = beta * y(1 + (i-1)*incy)
     end do
     do j = 1, n
        do i = 1, m
           y(1 + (i-1)*incy) = y(1 + (i-1)*incy) + alpha * a(i, j) * x(1 + (j-1)*incx)
        end do
     end do
  else
     do j = 1, n
        y(1 + (j-1)*incy) = beta * y(1 + (j-1)*incy)
        do i = 1, m
           y(1 + (j-1)*incy) = y(1 + (j-1)*incy) + alpha * a(i, j) * x(1 + (i-1)*incx)
        end do
     end do
  end if
end subroutine

subroutine dgemm(transa, transb, m, n, k, alpha, a, lda, b, ldb, beta, c, ldc)
  character :: transa, transb
  integer :: m, n, k, lda, ldb, ldc, i, j, l
  double precision :: alpha, beta, a(lda, *), b(ldb, *), c(ldc, *)
  if (transa /= 'N' .or. transb /= 'N') error stop 'dgemm: only N, N'
  do j = 1, n
     do i = 1, m
        c(i, j) = beta * c(i, j)
     end do
     do l = 1, k
        do i = 1, m
           c(i, j) = c(i, j) + alpha * a(i, l) * b(l, j)
        end do
     end do
  end do
end subroutine
