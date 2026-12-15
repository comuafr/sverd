// Référence C++ de l'exemple wave3d : voir README.md.
#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "npy.h"

namespace {

constexpr int NX = 48, NY = 48, NZ = 40, Steps = 150, Sponge = 8;
constexpr double H = 10.0, Dt = 0.001, F0 = 25.0;
constexpr double C0 = -205.0 / 72.0, C1 = 8.0 / 5.0, C2 = -1.0 / 5.0, C3 = 8.0 / 315.0, C4 = -1.0 / 560.0;

struct Field {
  std::vector<double> v = std::vector<double>(static_cast<std::size_t>(NX) * NY * NZ);
  double &operator()(int i, int j, int k) { return v[static_cast<std::size_t>(i + NX * (j + NY * k))]; }
  double operator()(int i, int j, int k) const { return v[static_cast<std::size_t>(i + NX * (j + NY * k))]; }
};

double ring(const Field &u, int i, int j, int k, int r) {
  return u(i - r, j, k) + u(i + r, j, k) + u(i, j - r, k) + u(i, j + r, k) + u(i, j, k - r) + u(i, j, k + r);
}

void advance(Field &old, const Field &u, const Field &c2, const Field &s) {
  for (int k = 4; k < NZ - 4; ++k)
    for (int j = 4; j < NY - 4; ++j)
      for (int i = 4; i < NX - 4; ++i) {
        const double lap = 3.0 * C0 * u(i, j, k) + C1 * ring(u, i, j, k, 1) + C2 * ring(u, i, j, k, 2) +
                           C3 * ring(u, i, j, k, 3) + C4 * ring(u, i, j, k, 4);
        old(i, j, k) = (2.0 * u(i, j, k) - (1.0 - s(i, j, k)) * old(i, j, k) + c2(i, j, k) * lap) / (1.0 + s(i, j, k));
      }
}

double ricker(double t) {
  const double a = 3.141592653589793 * F0 * (t - 1.0 / F0);
  return (1.0 - 2.0 * a * a) * std::exp(-a * a);
}

} // namespace

int main(int argc, char **argv) {
  const std::string prefix = argc > 1 ? argv[1] : "cpp";
  Field c2, s, a, b;
  for (int k = 0; k < NZ; ++k) {
    const double v = k < 20 ? 1500.0 : 2500.0;
    for (int j = 0; j < NY; ++j)
      for (int i = 0; i < NX; ++i) {
        c2(i, j, k) = (v * Dt / H) * (v * Dt / H);
        const int d = std::min({i, NX - 1 - i, j, NY - 1 - j, k, NZ - 1 - k});
        if (d < Sponge) {
          const double x = static_cast<double>(Sponge - d) / static_cast<double>(Sponge);
          s(i, j, k) = 0.15 * x * x;
        }
      }
  }

  std::vector<double> trace(Steps);
  Field *old = &a, *u = &b;
  for (int n = 0; n < Steps; ++n) {
    advance(*old, *u, c2, s);
    (*old)(NX / 2, NY / 2, 12) = (*old)(NX / 2, NY / 2, 12) + c2(NX / 2, NY / 2, 12) * H * H * ricker(n * Dt);
    std::swap(old, u);
    trace[static_cast<std::size_t>(n)] = (*u)(NX / 2 + 10, NY / 2, 12);
  }

  std::vector<double> slice(static_cast<std::size_t>(NX) * NZ);
  for (int k = 0; k < NZ; ++k)
    for (int i = 0; i < NX; ++i)
      slice[static_cast<std::size_t>(i + NX * k)] = (*u)(i, NY / 2, k);
  const long shape[] = {NX, NZ}, count[] = {Steps};
  npy_write((prefix + "_slice.npy").c_str(), "<f8", 2, shape, 8, slice.data());
  npy_write((prefix + "_trace.npy").c_str(), "<f8", 1, count, 8, trace.data());
  return 0;
}
