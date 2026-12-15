! Référence Fortran de l'exemple schrodinger2d : voir README.md.
program schrodinger2d
  use iso_fortran_env, only: real64
  use npy
  implicit none
  integer, parameter :: nx = 96, ny = 64, steps = 200
  real(real64), parameter :: dt = 0.2_real64
  character(256) :: prefix
  real(real64) :: v(0:nx - 1, 0:ny - 1), density(0:nx - 1, 0:ny - 1), norms(0:steps / 10)
  complex(real64), target :: a(0:nx - 1, 0:ny - 1), b(0:nx - 1, 0:ny - 1)
  complex(real64), pointer :: old(:, :), psi(:, :), t(:, :)
  real(real64) :: n, x, y, g, k
  integer :: i, j, s

  prefix = 'f90'
  if (command_argument_count() >= 1) call get_command_argument(1, prefix)

  v = 0
  do j = 0, ny - 1
    if (.not. ((j >= 22 .and. j < 28) .or. (j >= 36 .and. j < 42))) v(56:58, j) = 1.0_real64
  end do

  a = 0
  n = 0
  do j = 1, ny - 2
    do i = 1, nx - 2
      x = real(i - 24, real64)
      y = real(j - 32, real64)
      g = exp(-(x * x + y * y) / 72.0_real64)
      a(i, j) = cmplx(g * cos(x), g * sin(x), real64)
      n = n + norm2c(a(i, j))
    end do
  end do
  k = 1.0_real64 / sqrt(n)
  a = k * a

  norms(0) = norm(a)
  b = a
  call advance(b, a, cmplx(0.0_real64, -dt, real64))

  old(0:, 0:) => a
  psi(0:, 0:) => b
  do s = 1, steps - 1
    call advance(old, psi, cmplx(0.0_real64, -2.0_real64 * dt, real64))
    t => old
    old => psi
    psi => t
    if (mod(s + 1, 10) == 0) norms((s + 1) / 10) = norm(psi)
  end do

  do j = 0, ny - 1
    do i = 0, nx - 1
      density(i, j) = norm2c(psi(i, j))
    end do
  end do
  call npy_write(npy_name(prefix, 'density'), density)
  call npy_write(npy_name(prefix, 'norm'), norms)

contains

  pure function norm2c(z) result(r)
    complex(real64), intent(in) :: z
    real(real64) :: r
    r = real(z, real64) * real(z, real64) + aimag(z) * aimag(z)
  end function

  subroutine advance(old, psi, f)
    complex(real64), intent(inout) :: old(0:, 0:)
    complex(real64), intent(in) :: psi(0:, 0:), f
    complex(real64) :: lap, h
    integer :: i, j
    do j = 1, ny - 2
      do i = 1, nx - 2
        lap = psi(i - 1, j) + psi(i + 1, j) + psi(i, j - 1) + psi(i, j + 1) - 4.0_real64 * psi(i, j)
        h = v(i, j) * psi(i, j) - 0.5_real64 * lap
        old(i, j) = old(i, j) + f * h
      end do
    end do
  end subroutine

  function norm(psi) result(n)
    complex(real64), intent(in) :: psi(0:, 0:)
    real(real64) :: n
    integer :: i, j
    n = 0
    do j = 0, ny - 1
      do i = 0, nx - 1
        n = n + norm2c(psi(i, j))
      end do
    end do
  end function

end program
