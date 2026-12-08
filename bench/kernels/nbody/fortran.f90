subroutine k_nbody(n, x, y, z, m, ax, ay, az) bind(C, name="k_nbody")
  use iso_c_binding
  implicit none
  integer(c_long), value :: n
  real(c_double), intent(in) :: x(n), y(n), z(n), m(n)
  real(c_double), intent(out) :: ax(n), ay(n), az(n)
  real(c_double), parameter :: eps2 = 1.0d-6
  real(c_double) :: sx, sy, sz, dx, dy, dz, r2, f
  integer(c_long) :: i, j
  do i = 1, n
    sx = 0.0d0
    sy = 0.0d0
    sz = 0.0d0
    do j = 1, n
      dx = x(j) - x(i)
      dy = y(j) - y(i)
      dz = z(j) - z(i)
      r2 = dx * dx + dy * dy + dz * dz + eps2
      f = m(j) / (r2 * sqrt(r2))
      sx = sx + f * dx
      sy = sy + f * dy
      sz = sz + f * dz
    end do
    ax(i) = sx
    ay(i) = sy
    az(i) = sz
  end do
end subroutine
