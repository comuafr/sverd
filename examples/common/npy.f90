! Écrit un tableau au format .npy de NumPy (version 1.0), pour les
! références Fortran des exemples.
module npy
  use iso_fortran_env, only: int8, int64, real32, real64
  implicit none
  private
  public :: npy_write, npy_name

  interface npy_write
    module procedure write_r8_1, write_r8_2, write_r8_3
    module procedure write_r4_1, write_r4_2, write_i8_1, write_c8_2
  end interface

contains

  function npy_name(prefix, name) result(path)
    character(*), intent(in) :: prefix, name
    character(:), allocatable :: path
    path = trim(prefix) // '_' // name // '.npy'
  end function

  ! Ouvre le fichier et écrit l'en-tête ; les données suivent.
  subroutine header(unit, path, descr, shape)
    integer, intent(out) :: unit
    character(*), intent(in) :: path, descr
    integer, intent(in) :: shape(:)
    character(256) :: dict
    character(32) :: one
    character(:), allocatable :: dims
    integer :: d, n
    dims = ''
    do d = 1, size(shape)
      write (one, '(i0)') shape(d)
      dims = dims // trim(one)
      if (d < size(shape) .or. size(shape) == 1) dims = dims // ', '
    end do
    dict = "{'descr': '" // descr // "', 'fortran_order': True, 'shape': (" // dims // "), }"
    n = len_trim(dict)
    do while (mod(10 + n + 1, 64) /= 0)
      n = n + 1
    end do
    n = n + 1
    dict(n:n) = achar(10)
    open (newunit=unit, file=path, access='stream', form='unformatted', status='replace')
    write (unit) int(-109, int8), 'NUMPY', int(1, int8), int(0, int8), &
      int(mod(n, 256), int8), int(n / 256, int8)
    write (unit) dict(1:n)
  end subroutine

  subroutine write_r8_1(path, a)
    character(*), intent(in) :: path
    real(real64), intent(in) :: a(:)
    integer :: u
    call header(u, path, '<f8', shape(a))
    write (u) a
    close (u)
  end subroutine

  subroutine write_r8_2(path, a)
    character(*), intent(in) :: path
    real(real64), intent(in) :: a(:, :)
    integer :: u
    call header(u, path, '<f8', shape(a))
    write (u) a
    close (u)
  end subroutine

  subroutine write_r8_3(path, a)
    character(*), intent(in) :: path
    real(real64), intent(in) :: a(:, :, :)
    integer :: u
    call header(u, path, '<f8', shape(a))
    write (u) a
    close (u)
  end subroutine

  subroutine write_r4_1(path, a)
    character(*), intent(in) :: path
    real(real32), intent(in) :: a(:)
    integer :: u
    call header(u, path, '<f4', shape(a))
    write (u) a
    close (u)
  end subroutine

  subroutine write_r4_2(path, a)
    character(*), intent(in) :: path
    real(real32), intent(in) :: a(:, :)
    integer :: u
    call header(u, path, '<f4', shape(a))
    write (u) a
    close (u)
  end subroutine

  subroutine write_c8_2(path, a)
    character(*), intent(in) :: path
    complex(real64), intent(in) :: a(:, :)
    integer :: u
    call header(u, path, '<c16', shape(a))
    write (u) a
    close (u)
  end subroutine

  ! Les bits d'entiers non signés de 64 bits, que Fortran n'a pas.
  subroutine write_i8_1(path, a)
    character(*), intent(in) :: path
    integer(int64), intent(in) :: a(:)
    integer :: u
    call header(u, path, '<u8', shape(a))
    write (u) a
    close (u)
  end subroutine

end module
