#include <cmath>

extern "C" __attribute__((pure)) double k_norm(long n,
                                               const double *__restrict x) {
  double s = 0.0;
#pragma omp simd reduction(+ : s)
  for (long i = 0; i < n; ++i)
    s += x[i] * x[i];
  return std::sqrt(s);
}
