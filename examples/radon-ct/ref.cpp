// Référence C++ de l'exemple radon-ct : voir README.md.
#include <array>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "npy.h"

namespace {

constexpr int N = 64, ND = 95, NA = 90;
constexpr double Pi = 3.141592653589793;

// Un tableau 2D dans l'ordre de Fortran.
class Grid {
public:
  Grid(int n0, int n1) : n0(n0), n1(n1), v(static_cast<std::size_t>(n0) * n1) {}
  double &operator()(int i, int j) { return v[static_cast<std::size_t>(i + n0 * j)]; }
  double operator()(int i, int j) const { return v[static_cast<std::size_t>(i + n0 * j)]; }
  void save(const std::string &prefix, const char *name) const {
    const long shape[] = {n0, n1};
    npy_write((prefix + "_" + name + ".npy").c_str(), "<f8", 2, shape, 8, v.data());
  }

private:
  int n0, n1;
  std::vector<double> v;
};

struct Ellipse { double density, a, b, x0, y0, degrees; };
constexpr std::array<Ellipse, 10> Ellipses = {{
    {1.0, 0.69, 0.92, 0.0, 0.0, 0.0},      {-0.8, 0.6624, 0.874, 0.0, -0.0184, 0.0},
    {-0.2, 0.11, 0.31, 0.22, 0.0, -18.0},  {-0.2, 0.16, 0.41, -0.22, 0.0, 18.0},
    {0.1, 0.21, 0.25, 0.0, 0.35, 0.0},     {0.1, 0.046, 0.046, 0.0, 0.1, 0.0},
    {0.1, 0.046, 0.046, 0.0, -0.1, 0.0},   {0.1, 0.046, 0.023, -0.08, -0.605, 0.0},
    {0.1, 0.023, 0.023, 0.0, -0.606, 0.0}, {0.1, 0.023, 0.046, 0.06, -0.605, 0.0},
}};

Grid phantom() {
  Grid img(N, N);
  for (int j = 0; j < N; ++j)
    for (int i = 0; i < N; ++i) {
      const double x = (2.0 * i + 1.0 - N) / N, y = (2.0 * j + 1.0 - N) / N;
      double v = 0.0;
      for (const Ellipse &e : Ellipses) {
        const double phi = e.degrees * Pi / 180.0;
        const double dx = x - e.x0, dy = y - e.y0;
        const double xr = dx * std::cos(phi) + dy * std::sin(phi);
        const double yr = dy * std::cos(phi) - dx * std::sin(phi);
        if ((xr / e.a) * (xr / e.a) + (yr / e.b) * (yr / e.b) <= 1.0)
          v = v + e.density;
      }
      img(i, j) = v;
    }
  return img;
}

double sample(const Grid &img, double x, double y) {
  if (!(x >= 0.0 && x < N - 1 && y >= 0.0 && y < N - 1))
    return 0.0;
  const int i = static_cast<int>(std::floor(x)), j = static_cast<int>(std::floor(y));
  const double fx = x - i, fy = y - j;
  return (1.0 - fx) * (1.0 - fy) * img(i, j) + fx * (1.0 - fy) * img(i + 1, j) + (1.0 - fx) * fy * img(i, j + 1) +
         fx * fy * img(i + 1, j + 1);
}

void project(const Grid &img, Grid &sino) {
  const double c = (N - 1) / 2.0, half = (ND - 1) / 2.0;
  for (int a = 0; a < NA; ++a) {
    const double ct = std::cos(Pi * a / NA), st = std::sin(Pi * a / NA);
    for (int d = 0; d < ND; ++d) {
      const double s = d - half;
      double acc = 0.0;
      for (int k = 0; k < ND; ++k) {
        const double t = k - half;
        acc += sample(img, c + s * ct - t * st, c + s * st + t * ct);
      }
      sino(d, a) = acc;
    }
  }
}

void filter(const Grid &sino, Grid &out) {
  std::vector<double> h(ND, 0.0);
  h[0] = 0.25;
  for (int n = 1; n < ND; ++n)
    if (n % 2 == 1)
      h[static_cast<std::size_t>(n)] = -1.0 / (Pi * Pi * static_cast<double>(n * n));
  for (int a = 0; a < NA; ++a)
    for (int d = 0; d < ND; ++d) {
      double acc = 0.0;
      for (int e = 0; e < ND; ++e)
        acc += h[static_cast<std::size_t>(std::abs(d - e))] * sino(e, a);
      out(d, a) = acc;
    }
}

void backproject(const Grid &q, Grid &img) {
  const double c = (N - 1) / 2.0, half = (ND - 1) / 2.0;
  std::vector<double> ct(NA), st(NA);
  for (int a = 0; a < NA; ++a) {
    ct[static_cast<std::size_t>(a)] = std::cos(Pi * a / NA);
    st[static_cast<std::size_t>(a)] = std::sin(Pi * a / NA);
  }
  for (int j = 0; j < N; ++j)
    for (int i = 0; i < N; ++i) {
      const double x = i - c, y = j - c;
      double acc = 0.0;
      for (int a = 0; a < NA; ++a) {
        const double s = x * ct[static_cast<std::size_t>(a)] + y * st[static_cast<std::size_t>(a)] + half;
        const int d = static_cast<int>(std::floor(s));
        const double w = s - d;
        acc += d >= 0 && d < ND - 1 ? (1.0 - w) * q(d, a) + w * q(d + 1, a) : 0.0;
      }
      img(i, j) = acc * Pi / NA;
    }
}

} // namespace

int main(int argc, char **argv) {
  const std::string prefix = argc > 1 ? argv[1] : "cpp";
  const Grid img = phantom();
  Grid sino(ND, NA), filtered(ND, NA), rec(N, N);
  project(img, sino);
  filter(sino, filtered);
  backproject(filtered, rec);
  img.save(prefix, "phantom");
  sino.save(prefix, "sinogram");
  rec.save(prefix, "reconstruction");
  return 0;
}
