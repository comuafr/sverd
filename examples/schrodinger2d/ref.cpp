// Référence C++ de l'exemple schrodinger2d : voir README.md.
#include <cmath>
#include <complex>
#include <string>
#include <utility>
#include <vector>

#include "npy.h"

namespace {

using C = std::complex<double>;
constexpr int NX = 96, NY = 64, Steps = 200;
constexpr double Dt = 0.2;

template <class T> struct Grid {
  std::vector<T> v = std::vector<T>(NX * NY);
  T &operator()(int i, int j) { return v[static_cast<std::size_t>(i + NX * j)]; }
  const T &operator()(int i, int j) const { return v[static_cast<std::size_t>(i + NX * j)]; }
};

double norm2(C z) { return z.real() * z.real() + z.imag() * z.imag(); }

void advance(Grid<C> &old, const Grid<C> &psi, const Grid<double> &v, C f) {
  for (int j = 1; j < NY - 1; ++j)
    for (int i = 1; i < NX - 1; ++i) {
      const C lap = psi(i - 1, j) + psi(i + 1, j) + psi(i, j - 1) + psi(i, j + 1) - 4.0 * psi(i, j);
      const C h = v(i, j) * psi(i, j) - 0.5 * lap;
      old(i, j) = old(i, j) + f * h;
    }
}

double norm(const Grid<C> &psi) {
  double n = 0.0;
  for (const C &z : psi.v)
    n = n + norm2(z);
  return n;
}

} // namespace

int main(int argc, char **argv) {
  const std::string prefix = argc > 1 ? argv[1] : "cpp";
  Grid<double> v;
  for (int j = 0; j < NY; ++j) {
    const bool open = (j >= 22 && j < 28) || (j >= 36 && j < 42);
    for (int i = 56; i < 59; ++i)
      v(i, j) = open ? 0.0 : 1.0;
  }

  Grid<C> a, b;
  double n = 0.0;
  for (int j = 1; j < NY - 1; ++j)
    for (int i = 1; i < NX - 1; ++i) {
      const double x = i - 24, y = j - 32;
      const double g = std::exp(-(x * x + y * y) / 72.0);
      a(i, j) = C(g * std::cos(x), g * std::sin(x));
      n = n + norm2(a(i, j));
    }
  const double k = 1.0 / std::sqrt(n);
  for (C &z : a.v)
    z = k * z;

  std::vector<double> norms(Steps / 10 + 1);
  norms[0] = norm(a);
  b = a;
  advance(b, a, v, C(0.0, -Dt));

  Grid<C> *old = &a, *psi = &b;
  for (int s = 1; s < Steps; ++s) {
    advance(*old, *psi, v, C(0.0, -2.0 * Dt));
    std::swap(old, psi);
    if ((s + 1) % 10 == 0)
      norms[static_cast<std::size_t>((s + 1) / 10)] = norm(*psi);
  }

  Grid<double> density;
  for (std::size_t m = 0; m < density.v.size(); ++m)
    density.v[m] = norm2(psi->v[m]);
  const long shape[] = {NX, NY}, count[] = {Steps / 10 + 1};
  npy_write((prefix + "_density.npy").c_str(), "<f8", 2, shape, 8, density.v.data());
  npy_write((prefix + "_norm.npy").c_str(), "<f8", 1, count, 8, norms.data());
  return 0;
}
