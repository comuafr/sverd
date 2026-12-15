! Référence Fortran de l'exemple radon-ct : voir README.md.
program radon_ct
  use iso_fortran_env, only: real64
  use npy
  implicit none
  integer, parameter :: n = 64, nd = 95, na = 90
  real(real64), parameter :: pi = 3.141592653589793_real64
  character(256) :: prefix
  real(real64) :: img(0:n - 1, 0:n - 1), rec(0:n - 1, 0:n - 1)
  real(real64) :: sino(0:nd - 1, 0:na - 1), filtered(0:nd - 1, 0:na - 1)

  prefix = 'f90'
  if (command_argument_count() >= 1) call get_command_argument(1, prefix)
  call phantom(img)
  call project(img, sino)
  call filter(sino, filtered)
  call backproject(filtered, rec)
  call npy_write(npy_name(prefix, 'phantom'), img)
  call npy_write(npy_name(prefix, 'sinogram'), sino)
  call npy_write(npy_name(prefix, 'reconstruction'), rec)

contains

  subroutine phantom(img)
    real(real64), intent(out) :: img(0:, 0:)
    ! Une ellipse par colonne : densité, demi-axes, centre, inclinaison.
    real(real64), parameter :: e(6, 10) = reshape([ &
      1.0_real64, 0.69_real64, 0.92_real64, 0.0_real64, 0.0_real64, 0.0_real64, &
      -0.8_real64, 0.6624_real64, 0.874_real64, 0.0_real64, -0.0184_real64, 0.0_real64, &
      -0.2_real64, 0.11_real64, 0.31_real64, 0.22_real64, 0.0_real64, -18.0_real64, &
      -0.2_real64, 0.16_real64, 0.41_real64, -0.22_real64, 0.0_real64, 18.0_real64, &
      0.1_real64, 0.21_real64, 0.25_real64, 0.0_real64, 0.35_real64, 0.0_real64, &
      0.1_real64, 0.046_real64, 0.046_real64, 0.0_real64, 0.1_real64, 0.0_real64, &
      0.1_real64, 0.046_real64, 0.046_real64, 0.0_real64, -0.1_real64, 0.0_real64, &
      0.1_real64, 0.046_real64, 0.023_real64, -0.08_real64, -0.605_real64, 0.0_real64, &
      0.1_real64, 0.023_real64, 0.023_real64, 0.0_real64, -0.606_real64, 0.0_real64, &
      0.1_real64, 0.023_real64, 0.046_real64, 0.06_real64, -0.605_real64, 0.0_real64], [6, 10])
    real(real64) :: x, y, v, phi, dx, dy, xr, yr
    integer :: i, j, k
    do j = 0, n - 1
      do i = 0, n - 1
        x = (2.0_real64 * real(i, real64) + 1.0_real64 - real(n, real64)) / real(n, real64)
        y = (2.0_real64 * real(j, real64) + 1.0_real64 - real(n, real64)) / real(n, real64)
        v = 0
        do k = 1, 10
          phi = e(6, k) * pi / 180.0_real64
          dx = x - e(4, k)
          dy = y - e(5, k)
          xr = dx * cos(phi) + dy * sin(phi)
          yr = dy * cos(phi) - dx * sin(phi)
          if ((xr / e(2, k)) * (xr / e(2, k)) + (yr / e(3, k)) * (yr / e(3, k)) <= 1.0_real64) v = v + e(1, k)
        end do
        img(i, j) = v
      end do
    end do
  end subroutine

  pure function sample(img, x, y) result(v)
    real(real64), intent(in) :: img(0:, 0:), x, y
    real(real64) :: v, fx, fy
    integer :: i, j
    v = 0
    if (.not. (x >= 0.0_real64 .and. x < real(n - 1, real64) .and. y >= 0.0_real64 .and. y < real(n - 1, real64))) return
    i = floor(x)
    j = floor(y)
    fx = x - real(i, real64)
    fy = y - real(j, real64)
    v = (1.0_real64 - fx) * (1.0_real64 - fy) * img(i, j) + fx * (1.0_real64 - fy) * img(i + 1, j) &
        + (1.0_real64 - fx) * fy * img(i, j + 1) + fx * fy * img(i + 1, j + 1)
  end function

  subroutine project(img, sino)
    real(real64), intent(in) :: img(0:, 0:)
    real(real64), intent(out) :: sino(0:, 0:)
    real(real64) :: c, half, ct, st, s, t, acc
    integer :: a, d, k
    c = real(n - 1, real64) / 2.0_real64
    half = real(nd - 1, real64) / 2.0_real64
    do a = 0, na - 1
      ct = cos(pi * real(a, real64) / real(na, real64))
      st = sin(pi * real(a, real64) / real(na, real64))
      do d = 0, nd - 1
        s = real(d, real64) - half
        acc = 0
        do k = 0, nd - 1
          t = real(k, real64) - half
          acc = acc + sample(img, c + s * ct - t * st, c + s * st + t * ct)
        end do
        sino(d, a) = acc
      end do
    end do
  end subroutine

  subroutine filter(sino, out)
    real(real64), intent(in) :: sino(0:, 0:)
    real(real64), intent(out) :: out(0:, 0:)
    real(real64) :: h(0:nd - 1), acc
    integer :: a, d, e, m
    h = 0
    h(0) = 0.25_real64
    do m = 1, nd - 1
      if (mod(m, 2) == 1) h(m) = -1.0_real64 / (pi * pi * real(m * m, real64))
    end do
    do a = 0, na - 1
      do d = 0, nd - 1
        acc = 0
        do e = 0, nd - 1
          acc = acc + h(abs(d - e)) * sino(e, a)
        end do
        out(d, a) = acc
      end do
    end do
  end subroutine

  subroutine backproject(q, img)
    real(real64), intent(in) :: q(0:, 0:)
    real(real64), intent(out) :: img(0:, 0:)
    real(real64) :: c, half, ct(0:na - 1), st(0:na - 1), x, y, s, w, acc
    integer :: a, d, i, j
    c = real(n - 1, real64) / 2.0_real64
    half = real(nd - 1, real64) / 2.0_real64
    do a = 0, na - 1
      ct(a) = cos(pi * real(a, real64) / real(na, real64))
      st(a) = sin(pi * real(a, real64) / real(na, real64))
    end do
    do j = 0, n - 1
      do i = 0, n - 1
        x = real(i, real64) - c
        y = real(j, real64) - c
        acc = 0
        do a = 0, na - 1
          s = x * ct(a) + y * st(a) + half
          d = floor(s)
          w = s - real(d, real64)
          if (d >= 0 .and. d < nd - 1) acc = acc + ((1.0_real64 - w) * q(d, a) + w * q(d + 1, a))
        end do
        img(i, j) = acc * pi / real(na, real64)
      end do
    end do
  end subroutine

end program
