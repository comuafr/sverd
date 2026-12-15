// Référence C++ de l'exemple stencil-generic : voir README.md. Le stencil
// est un template sur le type de l'élément et sur le rayon.
#include <array>
#include <cmath>
#include <complex>
#include <string>
#include <vector>

#include "npy.h"

namespace {

template <class T> class Grid {
public:
  Grid(long nx, long ny) : nx(nx), ny(ny), v(static_cast<std::size_t>(nx * ny)) {}
  T &operator()(long i, long j) { return v[static_cast<std::size_t>(i + nx * j)]; }
  const T &operator()(long i, long j) const { return v[static_cast<std::size_t>(i + nx * j)]; }
  const T *data() const { return v.data(); }
  long nx, ny;

private:
  std::vector<T> v;
};

template <class T, int R> using Weights = std::array<std::array<T, 2 * R + 1>, 2 * R + 1>;

template <class T, int R> void apply(const Grid<T> &src, Grid<T> &dst, const Weights<T, R> &w) {
  for (long j = R; j < src.ny - R; ++j)
    for (long i = R; i < src.nx - R; ++i) {
      T acc{};
      for (int dj = 0; dj < 2 * R + 1; ++dj)
        for (int di = 0; di < 2 * R + 1; ++di)
          acc = acc + w[dj][di] * src(i + di - R, j + dj - R);
      dst(i, j) = acc;
    }
}

template <class T, int R> void iterate(Grid<T> &a, Grid<T> &b, const Weights<T, R> &w, int steps) {
  for (int s = 0; s < steps; ++s) {
    apply<T, R>(a, b, w);
    for (long j = R; j < a.ny - R; ++j)
      for (long i = R; i < a.nx - R; ++i)
        a(i, j) = b(i, j);
  }
}

template <class T> void save(const std::string &prefix, const char *name, const char *descr, const Grid<T> &g) {
  const long shape[] = {g.nx, g.ny};
  npy_write((prefix + "_" + name + ".npy").c_str(), descr, 2, shape, sizeof(T), g.data());
}

void jacobi(const std::string &prefix) {
  const long nx = 48, ny = 40;
  Grid<double> a(nx, ny), b(nx, ny);
  for (long j = 0; j < ny; ++j)
    a(0, j) = b(0, j) = 100.0;
  const Weights<double, 1> w = {{{0.0, 0.25, 0.0}, {0.25, 0.0, 0.25}, {0.0, 0.25, 0.0}}};
  iterate<double, 1>(a, b, w, 200);
  save(prefix, "jacobi", "<f8", a);
}

void blur(const std::string &prefix) {
  const long nx = 64, ny = 48;
  Grid<float> a(nx, ny), b(nx, ny);
  for (long j = 0; j < ny; ++j)
    for (long i = 0; i < nx; ++i)
      a(i, j) = b(i, j) = static_cast<float>((i / 8 + j / 8) % 2) + 0.01f * static_cast<float>(i);
  const std::array<float, 5> c = {1.0f, 4.0f, 6.0f, 4.0f, 1.0f};
  Weights<float, 2> w;
  for (int dj = 0; dj < 5; ++dj)
    for (int di = 0; di < 5; ++di)
      w[dj][di] = c[dj] * c[di] / 256.0f;
  iterate<float, 2>(a, b, w, 3);
  save(prefix, "blur", "<f4", a);
}

void diffusion(const std::string &prefix) {
  using C = std::complex<double>;
  const long nx = 40, ny = 40;
  Grid<C> a(nx, ny), b(nx, ny);
  for (long j = 0; j < ny; ++j)
    for (long i = 0; i < nx; ++i) {
      const double x = static_cast<double>(i - nx / 2) / 4.0, y = static_cast<double>(j - ny / 2) / 4.0;
      const double g = std::exp(-(x * x + y * y));
      a(i, j) = b(i, j) = C(g * std::cos(2.0 * x), g * std::sin(2.0 * x));
    }
  const C k(0.1, 0.05), o(0.0, 0.0);
  const C center = C(1.0, 0.0) - 4.0 * k;
  const Weights<C, 1> w = {{{o, k, o}, {k, center, k}, {o, k, o}}};
  iterate<C, 1>(a, b, w, 20);
  Grid<double> re(nx, ny), im(nx, ny);
  for (long j = 0; j < ny; ++j)
    for (long i = 0; i < nx; ++i) {
      re(i, j) = a(i, j).real();
      im(i, j) = a(i, j).imag();
    }
  save(prefix, "diffusion_re", "<f8", re);
  save(prefix, "diffusion_im", "<f8", im);
}

} // namespace

int main(int argc, char **argv) {
  const std::string prefix = argc > 1 ? argv[1] : "cpp";
  jacobi(prefix);
  blur(prefix);
  diffusion(prefix);
  return 0;
}
