complex(8) function zsum(n, x)
  integer, intent(in) :: n
  complex(8), intent(in) :: x(n)
  zsum = sum(x)
end function
complex(4) function cscale(a, z)
  real(4), intent(in) :: a
  complex(4), intent(in) :: z
  cscale = a * z
end function
subroutine zaxpy1(n, a, x, y)
  integer, intent(in) :: n
  complex(8), intent(in) :: a, x(n)
  complex(8), intent(inout) :: y(n)
  y = y + a * x
end subroutine
