! Référence Fortran de l'exemple wave3d : voir README.md.
program wave3d
  use iso_fortran_env, only: real64
  use npy
  implicit none
  integer, parameter :: nx = 48, ny = 48, nz = 40, steps = 150, sponge = 8
  real(real64), parameter :: h = 10.0_real64, dt = 0.001_real64, f0 = 25.0_real64
  real(real64), parameter :: c0 = -205.0_real64 / 72.0_real64, c1 = 8.0_real64 / 5.0_real64
  real(real64), parameter :: c2c = -1.0_real64 / 5.0_real64, c3 = 8.0_real64 / 315.0_real64
  real(real64), parameter :: c4 = -1.0_real64 / 560.0_real64
  character(256) :: prefix
  real(real64), allocatable :: c2(:, :, :), s(:, :, :)
  real(real64), allocatable, target :: a(:, :, :), b(:, :, :)
  real(real64), pointer :: old(:, :, :), u(:, :, :), t(:, :, :)
  real(real64) :: trace(0:steps - 1), v, x
  integer :: i, j, k, n, d

  prefix = 'f90'
  if (command_argument_count() >= 1) call get_command_argument(1, prefix)
  allocate (c2(0:nx - 1, 0:ny - 1, 0:nz - 1), s(0:nx - 1, 0:ny - 1, 0:nz - 1))
  allocate (a(0:nx - 1, 0:ny - 1, 0:nz - 1), b(0:nx - 1, 0:ny - 1, 0:nz - 1))
  s = 0
  a = 0
  b = 0
  do k = 0, nz - 1
    v = merge(1500.0_real64, 2500.0_real64, k < 20)
    do j = 0, ny - 1
      do i = 0, nx - 1
        c2(i, j, k) = (v * dt / h) * (v * dt / h)
        d = min(i, nx - 1 - i, j, ny - 1 - j, k, nz - 1 - k)
        if (d < sponge) then
          x = real(sponge - d, real64) / real(sponge, real64)
          s(i, j, k) = 0.15_real64 * x * x
        end if
      end do
    end do
  end do

  old(0:, 0:, 0:) => a
  u(0:, 0:, 0:) => b
  do n = 0, steps - 1
    call advance(old, u)
    old(nx / 2, ny / 2, 12) = old(nx / 2, ny / 2, 12) + c2(nx / 2, ny / 2, 12) * h * h * ricker(real(n, real64) * dt)
    t => old
    old => u
    u => t
    trace(n) = u(nx / 2 + 10, ny / 2, 12)
  end do

  call npy_write(npy_name(prefix, 'slice'), u(:, ny / 2, :))
  call npy_write(npy_name(prefix, 'trace'), trace)

contains

  pure function ring(u, i, j, k, r) result(x)
    real(real64), intent(in) :: u(0:, 0:, 0:)
    integer, intent(in) :: i, j, k, r
    real(real64) :: x
    x = u(i - r, j, k) + u(i + r, j, k) + u(i, j - r, k) + u(i, j + r, k) + u(i, j, k - r) + u(i, j, k + r)
  end function

  subroutine advance(old, u)
    real(real64), intent(inout) :: old(0:, 0:, 0:)
    real(real64), intent(in) :: u(0:, 0:, 0:)
    real(real64) :: lap
    integer :: i, j, k
    do k = 4, nz - 5
      do j = 4, ny - 5
        do i = 4, nx - 5
          lap = 3.0_real64 * c0 * u(i, j, k) + c1 * ring(u, i, j, k, 1) + c2c * ring(u, i, j, k, 2) &
                + c3 * ring(u, i, j, k, 3) + c4 * ring(u, i, j, k, 4)
          old(i, j, k) = (2.0_real64 * u(i, j, k) - (1.0_real64 - s(i, j, k)) * old(i, j, k) &
                          + c2(i, j, k) * lap) / (1.0_real64 + s(i, j, k))
        end do
      end do
    end do
  end subroutine

  pure function ricker(t) result(w)
    real(real64), intent(in) :: t
    real(real64) :: w, a
    a = 3.141592653589793_real64 * f0 * (t - 1.0_real64 / f0)
    w = (1.0_real64 - 2.0_real64 * a * a) * exp(-a * a)
  end function

end program
