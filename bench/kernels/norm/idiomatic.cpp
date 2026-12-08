#include <cmath>

extern "C" double k_norm(long n, const double *x) {
  double s = 0.0;
  for (long i = 0; i < n; ++i)
    s += x[i] * x[i];
  return std::sqrt(s);
}
