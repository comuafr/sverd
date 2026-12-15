! Référence Fortran de l'exemple montecarlo : voir README.md.
! Fortran n'a pas d'entiers non signés : le générateur est écrit sur des
! integer(int64), dont les bits sont les mêmes (compilé avec -fwrapv).
module rng_mod
  use iso_fortran_env, only: int64, real64
  implicit none
  type :: rng
    integer(int64) :: s(4)
  end type
contains
  pure function rotl(x, k) result(y)
    integer(int64), intent(in) :: x
    integer, intent(in) :: k
    integer(int64) :: y
    y = ior(shiftl(x, k), shiftr(x, 64 - k))
  end function

  function splitmix(state) result(z)
    integer(int64), intent(inout) :: state
    integer(int64) :: z
    state = state + int(z'9e3779b97f4a7c15', int64)
    z = state
    z = ieor(z, shiftr(z, 30)) * int(z'bf58476d1ce4e5b9', int64)
    z = ieor(z, shiftr(z, 27)) * int(z'94d049bb133111eb', int64)
    z = ieor(z, shiftr(z, 31))
  end function

  function seeded(seed) result(r)
    integer(int64), intent(in) :: seed
    type(rng) :: r
    integer(int64) :: state
    integer :: i
    state = seed
    do i = 1, 4
      r%s(i) = splitmix(state)
    end do
  end function

  function next(r) result(res)
    type(rng), intent(inout) :: r
    integer(int64) :: res, t
    res = rotl(r%s(2) * 5_int64, 7) * 9_int64
    t = shiftl(r%s(2), 17)
    r%s(3) = ieor(r%s(3), r%s(1))
    r%s(4) = ieor(r%s(4), r%s(2))
    r%s(2) = ieor(r%s(2), r%s(3))
    r%s(1) = ieor(r%s(1), r%s(4))
    r%s(3) = ieor(r%s(3), t)
    r%s(4) = rotl(r%s(4), 45)
  end function

  function uniform(r) result(u)
    type(rng), intent(inout) :: r
    real(real64) :: u
    u = (real(shiftr(next(r), 11), real64) + 0.5_real64) * (1.0_real64 / 9007199254740992.0_real64)
  end function

  function normal(r) result(z)
    type(rng), intent(inout) :: r
    real(real64) :: z, u1, u2
    u1 = uniform(r)
    u2 = uniform(r)
    z = sqrt(-2.0_real64 * log(u1)) * cos(6.283185307179586_real64 * u2)
  end function
end module

program montecarlo
  use iso_fortran_env, only: int64, real64
  use rng_mod
  use npy
  implicit none
  real(real64), parameter :: s0 = 100.0_real64, strike = 100.0_real64, rate = 0.05_real64
  real(real64), parameter :: sigma = 0.2_real64, maturity = 1.0_real64
  integer, parameter :: steps = 16
  character(256) :: prefix, arg
  integer(int64) :: paths, p, draws(16)
  type(rng) :: g, r
  real(real64) :: total, squares, x, n, price, err
  integer :: i

  prefix = 'f90'
  paths = 20000
  if (command_argument_count() >= 1) call get_command_argument(1, prefix)
  if (command_argument_count() >= 2) then
    call get_command_argument(2, arg)
    read (arg, *) paths
  end if

  g = seeded(42_int64)
  do i = 1, 16
    draws(i) = next(g)
  end do

  r = seeded(2026_int64)
  total = 0.0_real64
  squares = 0.0_real64
  do p = 1, paths
    x = payoff(r)
    total = total + x
    squares = squares + x * x
  end do
  n = real(paths, real64)
  price = total / n
  err = sqrt((squares / n - price * price) / (n - 1.0_real64))
  call npy_write(npy_name(prefix, 'result'), [price, err, n])
  call npy_write(npy_name(prefix, 'draws'), draws)

contains

  function payoff(r) result(v)
    type(rng), intent(inout) :: r
    real(real64) :: v, dt, drift, vol, s, total
    integer :: k
    dt = maturity / steps
    drift = (rate - 0.5_real64 * sigma * sigma) * dt
    vol = sigma * sqrt(dt)
    s = s0
    total = 0.0_real64
    do k = 1, steps
      s = s * exp(drift + vol * normal(r))
      total = total + s
    end do
    v = exp(-rate * maturity) * max(total / steps - strike, 0.0_real64)
  end function
end program
