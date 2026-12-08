subroutine k_stencil(nx, ny, a, b, sweeps) bind(C, name="k_stencil")
  use iso_c_binding
  implicit none
  integer(c_long), value :: nx, ny, sweeps
  real(c_double), intent(inout) :: a(nx, ny), b(nx, ny)
  integer(c_long) :: s
  do s = 1, sweeps
    call sweep(a, b)
    call sweep(b, a)
  end do
contains
  subroutine sweep(src, dst)
    real(c_double), intent(in) :: src(nx, ny)
    real(c_double), intent(inout) :: dst(nx, ny)
    dst(2:nx-1, 2:ny-1) = 0.25d0 * (src(1:nx-2, 2:ny-1) + src(3:nx, 2:ny-1) &
                                  + src(2:nx-1, 1:ny-2) + src(2:nx-1, 3:ny))
  end subroutine
end subroutine
