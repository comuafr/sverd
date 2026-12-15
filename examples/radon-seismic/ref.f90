! Référence Fortran de l'exemple radon-seismic : voir README.md. Fortran n'a
! pas de génériques sur le type : les sous-programmes sont écrits deux fois,
! pour real64 puis pour real32, au mot près.
module radon
  use iso_fortran_env, only: real32, real64
  use npy
  implicit none
  integer, parameter :: nt = 128, nx = 32, np = 41
  real(real64), parameter :: dt = 0.004_real64, dx = 25.0_real64, dp = 0.00002_real64

contains

  pure function crossing(it, ip, ix) result(s)
    integer, intent(in) :: it, ip, ix
    real(real64) :: s, p, x
    p = real(ip - (np - 1) / 2, real64) * dp
    x = (real(ix, real64) - real(nx - 1, real64) / 2.0_real64) * dx
    s = real(it, real64) + p * x / dt
  end function

  pure function ricker(t) result(w)
    real(real64), intent(in) :: t
    real(real64) :: w, a
    a = 3.141592653589793_real64 * 30.0_real64 * t
    w = (1.0_real64 - 2.0_real64 * a * a) * exp(-a * a)
  end function

  subroutine forward_real64(m, d)
    real(real64), intent(in) :: m(0:, 0:)
    real(real64), intent(out) :: d(0:, 0:)
    real(real64) :: s, w
    integer :: ip, ix, it, i
    d = 0
    do ip = 0, np - 1
      do ix = 0, nx - 1
        do it = 0, nt - 1
          s = crossing(it, ip, ix)
          i = floor(s)
          if (i >= 0 .and. i < nt - 1) then
            w = s - real(i, real64)
            d(i, ix) = d(i, ix) + real(1.0_real64 - w, real64) * m(it, ip)
            d(i + 1, ix) = d(i + 1, ix) + real(w, real64) * m(it, ip)
          end if
        end do
      end do
    end do
  end subroutine

  subroutine adjoint_real64(d, m)
    real(real64), intent(in) :: d(0:, 0:)
    real(real64), intent(out) :: m(0:, 0:)
    real(real64) :: acc
    real(real64) :: s, w
    integer :: ip, ix, it, i
    do ip = 0, np - 1
      do it = 0, nt - 1
        acc = 0
        do ix = 0, nx - 1
          s = crossing(it, ip, ix)
          i = floor(s)
          if (i >= 0 .and. i < nt - 1) then
            w = s - real(i, real64)
            acc = acc + real(1.0_real64 - w, real64) * d(i, ix) + real(w, real64) * d(i + 1, ix)
          end if
        end do
        m(it, ip) = acc
      end do
    end do
  end subroutine

  function dot_real64(a, b) result(s)
    real(real64), intent(in) :: a(0:, 0:), b(0:, 0:)
    real(real64) :: s
    integer :: i, j
    s = 0
    do j = 0, size(a, 2) - 1
      do i = 0, size(a, 1) - 1
        s = s + real(a(i, j), real64) * real(b(i, j), real64)
      end do
    end do
  end function

  subroutine run_real64(prefix, kind, dots)
    character(*), intent(in) :: prefix, kind
    real(real64), intent(out) :: dots(2)
    real(real64), parameter :: events(3, 3) = reshape([40.0_real64, 10.0_real64, 1.0_real64, &
      64.0_real64, 20.0_real64, -0.7_real64, 90.0_real64, 35.0_real64, 0.5_real64], [3, 3])
    real(real64) :: m(0:nt - 1, 0:np - 1), d(0:nt - 1, 0:nx - 1), stack(0:nt - 1, 0:np - 1)
    real(real64) :: y(0:nt - 1, 0:nx - 1), aty(0:nt - 1, 0:np - 1)
    integer :: e, ip, it, ix
    m = 0
    do e = 1, 3
      ip = int(events(2, e))
      do it = 0, nt - 1
        m(it, ip) = real(events(3, e) * ricker((real(it, real64) - events(1, e)) * dt), real64)
      end do
    end do
    call forward_real64(m, d)
    call adjoint_real64(d, stack)
    do ix = 0, nx - 1
      do it = 0, nt - 1
        y(it, ix) = real(sin(0.1_real64 * real(it, real64) + 0.3_real64 * real(ix, real64)), real64)
      end do
    end do
    call adjoint_real64(y, aty)
    dots(1) = dot_real64(d, y)
    dots(2) = dot_real64(m, aty)
    call npy_write(npy_name(prefix, 'data' // kind), d)
    call npy_write(npy_name(prefix, 'stack' // kind), stack)
  end subroutine

  subroutine forward_real32(m, d)
    real(real32), intent(in) :: m(0:, 0:)
    real(real32), intent(out) :: d(0:, 0:)
    real(real64) :: s, w
    integer :: ip, ix, it, i
    d = 0
    do ip = 0, np - 1
      do ix = 0, nx - 1
        do it = 0, nt - 1
          s = crossing(it, ip, ix)
          i = floor(s)
          if (i >= 0 .and. i < nt - 1) then
            w = s - real(i, real64)
            d(i, ix) = d(i, ix) + real(1.0_real64 - w, real32) * m(it, ip)
            d(i + 1, ix) = d(i + 1, ix) + real(w, real32) * m(it, ip)
          end if
        end do
      end do
    end do
  end subroutine

  subroutine adjoint_real32(d, m)
    real(real32), intent(in) :: d(0:, 0:)
    real(real32), intent(out) :: m(0:, 0:)
    real(real32) :: acc
    real(real64) :: s, w
    integer :: ip, ix, it, i
    do ip = 0, np - 1
      do it = 0, nt - 1
        acc = 0
        do ix = 0, nx - 1
          s = crossing(it, ip, ix)
          i = floor(s)
          if (i >= 0 .and. i < nt - 1) then
            w = s - real(i, real64)
            acc = acc + real(1.0_real64 - w, real32) * d(i, ix) + real(w, real32) * d(i + 1, ix)
          end if
        end do
        m(it, ip) = acc
      end do
    end do
  end subroutine

  function dot_real32(a, b) result(s)
    real(real32), intent(in) :: a(0:, 0:), b(0:, 0:)
    real(real64) :: s
    integer :: i, j
    s = 0
    do j = 0, size(a, 2) - 1
      do i = 0, size(a, 1) - 1
        s = s + real(a(i, j), real64) * real(b(i, j), real64)
      end do
    end do
  end function

  subroutine run_real32(prefix, kind, dots)
    character(*), intent(in) :: prefix, kind
    real(real64), intent(out) :: dots(2)
    real(real64), parameter :: events(3, 3) = reshape([40.0_real64, 10.0_real64, 1.0_real64, &
      64.0_real64, 20.0_real64, -0.7_real64, 90.0_real64, 35.0_real64, 0.5_real64], [3, 3])
    real(real32) :: m(0:nt - 1, 0:np - 1), d(0:nt - 1, 0:nx - 1), stack(0:nt - 1, 0:np - 1)
    real(real32) :: y(0:nt - 1, 0:nx - 1), aty(0:nt - 1, 0:np - 1)
    integer :: e, ip, it, ix
    m = 0
    do e = 1, 3
      ip = int(events(2, e))
      do it = 0, nt - 1
        m(it, ip) = real(events(3, e) * ricker((real(it, real64) - events(1, e)) * dt), real32)
      end do
    end do
    call forward_real32(m, d)
    call adjoint_real32(d, stack)
    do ix = 0, nx - 1
      do it = 0, nt - 1
        y(it, ix) = real(sin(0.1_real64 * real(it, real64) + 0.3_real64 * real(ix, real64)), real32)
      end do
    end do
    call adjoint_real32(y, aty)
    dots(1) = dot_real32(d, y)
    dots(2) = dot_real32(m, aty)
    call npy_write(npy_name(prefix, 'data' // kind), d)
    call npy_write(npy_name(prefix, 'stack' // kind), stack)
  end subroutine

end module

program radon_seismic
  use iso_fortran_env, only: real64
  use radon
  implicit none
  character(256) :: prefix
  real(real64) :: dots(4)

  prefix = 'f90'
  if (command_argument_count() >= 1) call get_command_argument(1, prefix)
  call run_real64(trim(prefix), '64', dots(1:2))
  call run_real32(trim(prefix), '32', dots(3:4))
  call npy_write(npy_name(prefix, 'dots'), dots)
end program
