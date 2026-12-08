#include <functional>

static double integrate(const std::function<double(double)> &f, double a,
                        double b, long n) {
  double h = (b - a) / static_cast<double>(n);
  double s = 0.0;
  for (long i = 0; i < n; ++i)
    s += f(a + (static_cast<double>(i) + 0.5) * h) * h;
  return s;
}

extern "C" double k_integrate(double a, double b, long n, double k) {
  return integrate([k](double x) { return k * x * x; }, a, b, n);
}
