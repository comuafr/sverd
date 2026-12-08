#include <cmath>

extern "C" double k_expsum(long n, const double *x) {
  double s = 0.0;
  for (long i = 0; i < n; ++i)
    s += std::exp(x[i]);
  return s;
}
