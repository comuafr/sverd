// Référence C++ de l'exemple radon-seismic : voir README.md. Les fonctions
// sont des templates sur le type des échantillons.
#include <cmath>
#include <string>
#include <vector>

#include "npy.h"

namespace {

constexpr int NT = 128, NX = 32, NP = 41;
constexpr double Dt = 0.004, Dx = 25.0, Dp = 0.00002;

template <class T> class Panel {
public:
  explicit Panel(int n1) : n1(n1), v(static_cast<std::size_t>(NT) * n1) {}
  T &operator()(int it, int k) { return v[static_cast<std::size_t>(it + NT * k)]; }
  const T &operator()(int it, int k) const { return v[static_cast<std::size_t>(it + NT * k)]; }
  int n1;
  std::vector<T> v;
};

double crossing(int it, int ip, int ix) {
  const double p = (ip - (NP - 1) / 2) * Dp;
  const double x = (ix - (NX - 1) / 2.0) * Dx;
  return it + p * x / Dt;
}

double ricker(double t) {
  const double a = 3.141592653589793 * 30.0 * t;
  return (1.0 - 2.0 * a * a) * std::exp(-a * a);
}

template <class T> void forward(const Panel<T> &m, Panel<T> &d) {
  for (T &x : d.v)
    x = T(0);
  for (int ip = 0; ip < NP; ++ip)
    for (int ix = 0; ix < NX; ++ix)
      for (int it = 0; it < NT; ++it) {
        const double s = crossing(it, ip, ix);
        const int i = static_cast<int>(std::floor(s));
        if (i >= 0 && i < NT - 1) {
          const double w = s - i;
          d(i, ix) = d(i, ix) + static_cast<T>(1.0 - w) * m(it, ip);
          d(i + 1, ix) = d(i + 1, ix) + static_cast<T>(w) * m(it, ip);
        }
      }
}

template <class T> void adjoint(const Panel<T> &d, Panel<T> &m) {
  for (int ip = 0; ip < NP; ++ip)
    for (int it = 0; it < NT; ++it) {
      T acc = T(0);
      for (int ix = 0; ix < NX; ++ix) {
        const double s = crossing(it, ip, ix);
        const int i = static_cast<int>(std::floor(s));
        if (i >= 0 && i < NT - 1) {
          const double w = s - i;
          acc = acc + static_cast<T>(1.0 - w) * d(i, ix) + static_cast<T>(w) * d(i + 1, ix);
        }
      }
      m(it, ip) = acc;
    }
}

template <class T> double dot(const Panel<T> &a, const Panel<T> &b) {
  double s = 0.0;
  for (std::size_t k = 0; k < a.v.size(); ++k)
    s = s + static_cast<double>(a.v[k]) * static_cast<double>(b.v[k]);
  return s;
}

template <class T> void run(const std::string &prefix, const std::string &kind, const char *descr, double *dots) {
  static const double events[3][3] = {{40.0, 10.0, 1.0}, {64.0, 20.0, -0.7}, {90.0, 35.0, 0.5}};
  Panel<T> m(NP), d(NX), stack(NP), y(NX), aty(NP);
  for (const auto &e : events) {
    const int ip = static_cast<int>(e[1]);
    for (int it = 0; it < NT; ++it)
      m(it, ip) = static_cast<T>(e[2] * ricker((it - e[0]) * Dt));
  }
  forward(m, d);
  adjoint(d, stack);
  for (int ix = 0; ix < NX; ++ix)
    for (int it = 0; it < NT; ++it)
      y(it, ix) = static_cast<T>(std::sin(0.1 * it + 0.3 * ix));
  adjoint(y, aty);
  dots[0] = dot(d, y);
  dots[1] = dot(m, aty);
  const long data_shape[] = {NT, NX}, model_shape[] = {NT, NP};
  npy_write((prefix + "_data" + kind + ".npy").c_str(), descr, 2, data_shape, sizeof(T), d.v.data());
  npy_write((prefix + "_stack" + kind + ".npy").c_str(), descr, 2, model_shape, sizeof(T), stack.v.data());
}

} // namespace

int main(int argc, char **argv) {
  const std::string prefix = argc > 1 ? argv[1] : "cpp";
  double dots[4];
  run<double>(prefix, "64", "<f8", dots);
  run<float>(prefix, "32", "<f4", dots + 2);
  const long four[] = {4};
  npy_write((prefix + "_dots.npy").c_str(), "<f8", 1, four, 8, dots);
  return 0;
}
