! Référence Fortran de l'exemple stencil-generic : voir README.md. Fortran
! n'a pas de génériques sur le type : une interface réunit trois
! sous-programmes écrits pour chaque type, le rayon étant lu de la forme
! des poids.
module stencil
  use iso_fortran_env, only: real32, real64
  implicit none
  private
  public :: iterate

  interface iterate
    module procedure iterate_r8, iterate_r4, iterate_c8
  end interface

contains

  subroutine iterate_r8(a, b, w, steps)
    real(real64), intent(inout) :: a(0:, 0:), b(0:, 0:)
    real(real64), intent(in) :: w(0:, 0:)
    integer, intent(in) :: steps
    real(real64) :: acc
    integer :: s, i, j, di, dj, r, nx, ny
    r = (size(w, 1) - 1) / 2
    nx = size(a, 1)
    ny = size(a, 2)
    do s = 1, steps
      do j = r, ny - r - 1
        do i = r, nx - r - 1
          acc = 0
          do dj = 0, 2 * r
            do di = 0, 2 * r
              acc = acc + w(di, dj) * a(i + di - r, j + dj - r)
            end do
          end do
          b(i, j) = acc
        end do
      end do
      a(r:nx - r - 1, r:ny - r - 1) = b(r:nx - r - 1, r:ny - r - 1)
    end do
  end subroutine

  subroutine iterate_r4(a, b, w, steps)
    real(real32), intent(inout) :: a(0:, 0:), b(0:, 0:)
    real(real32), intent(in) :: w(0:, 0:)
    integer, intent(in) :: steps
    real(real32) :: acc
    integer :: s, i, j, di, dj, r, nx, ny
    r = (size(w, 1) - 1) / 2
    nx = size(a, 1)
    ny = size(a, 2)
    do s = 1, steps
      do j = r, ny - r - 1
        do i = r, nx - r - 1
          acc = 0
          do dj = 0, 2 * r
            do di = 0, 2 * r
              acc = acc + w(di, dj) * a(i + di - r, j + dj - r)
            end do
          end do
          b(i, j) = acc
        end do
      end do
      a(r:nx - r - 1, r:ny - r - 1) = b(r:nx - r - 1, r:ny - r - 1)
    end do
  end subroutine

  subroutine iterate_c8(a, b, w, steps)
    complex(real64), intent(inout) :: a(0:, 0:), b(0:, 0:)
    complex(real64), intent(in) :: w(0:, 0:)
    integer, intent(in) :: steps
    complex(real64) :: acc
    integer :: s, i, j, di, dj, r, nx, ny
    r = (size(w, 1) - 1) / 2
    nx = size(a, 1)
    ny = size(a, 2)
    do s = 1, steps
      do j = r, ny - r - 1
        do i = r, nx - r - 1
          acc = 0
          do dj = 0, 2 * r
            do di = 0, 2 * r
              acc = acc + w(di, dj) * a(i + di - r, j + dj - r)
            end do
          end do
          b(i, j) = acc
        end do
      end do
      a(r:nx - r - 1, r:ny - r - 1) = b(r:nx - r - 1, r:ny - r - 1)
    end do
  end subroutine

end module

program stencil_generic
  use iso_fortran_env, only: real32, real64
  use stencil
  use npy
  implicit none
  character(256) :: prefix

  prefix = 'f90'
  if (command_argument_count() >= 1) call get_command_argument(1, prefix)
  call jacobi()
  call blur()
  call diffusion()

contains

  subroutine jacobi()
    integer, parameter :: nx = 48, ny = 40
    real(real64) :: a(0:nx - 1, 0:ny - 1), b(0:nx - 1, 0:ny - 1), w(0:2, 0:2)
    a = 0
    b = 0
    a(0, :) = 100.0_real64
    b(0, :) = 100.0_real64
    w = 0
    w(1, 0) = 0.25_real64
    w(0, 1) = 0.25_real64
    w(2, 1) = 0.25_real64
    w(1, 2) = 0.25_real64
    call iterate(a, b, w, 200)
    call npy_write(npy_name(prefix, 'jacobi'), a)
  end subroutine

  subroutine blur()
    integer, parameter :: nx = 64, ny = 48
    real(real32) :: a(0:nx - 1, 0:ny - 1), b(0:nx - 1, 0:ny - 1), w(0:4, 0:4)
    real(real32), parameter :: c(0:4) = [1.0, 4.0, 6.0, 4.0, 1.0]
    integer :: i, j, di, dj
    do j = 0, ny - 1
      do i = 0, nx - 1
        a(i, j) = real(mod(i / 8 + j / 8, 2), real32) + 0.01_real32 * real(i, real32)
        b(i, j) = a(i, j)
      end do
    end do
    do dj = 0, 4
      do di = 0, 4
        w(di, dj) = c(dj) * c(di) / 256.0_real32
      end do
    end do
    call iterate(a, b, w, 3)
    call npy_write(npy_name(prefix, 'blur'), a)
  end subroutine

  subroutine diffusion()
    integer, parameter :: nx = 40, ny = 40
    complex(real64) :: a(0:nx - 1, 0:ny - 1), b(0:nx - 1, 0:ny - 1), w(0:2, 0:2), k
    real(real64) :: x, y, g
    integer :: i, j
    do j = 0, ny - 1
      do i = 0, nx - 1
        x = real(i - nx / 2, real64) / 4.0_real64
        y = real(j - ny / 2, real64) / 4.0_real64
        g = exp(-(x * x + y * y))
        a(i, j) = cmplx(g * cos(2.0_real64 * x), g * sin(2.0_real64 * x), real64)
        b(i, j) = a(i, j)
      end do
    end do
    k = cmplx(0.1_real64, 0.05_real64, real64)
    w = 0
    w(1, 0) = k
    w(0, 1) = k
    w(2, 1) = k
    w(1, 2) = k
    w(1, 1) = cmplx(1.0_real64, 0.0_real64, real64) - 4.0_real64 * k
    call iterate(a, b, w, 20)
    call npy_write(npy_name(prefix, 'diffusion_re'), real(a, real64))
    call npy_write(npy_name(prefix, 'diffusion_im'), aimag(a))
  end subroutine

end program
