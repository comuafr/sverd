#include <cmath>

// Needs -fno-math-errno and -fveclib=libmvec to call the vector exp.
extern "C" __attribute__((pure)) double k_expsum(long n,
                                                 const double *__restrict x) {
  double s = 0.0;
#pragma omp simd reduction(+ : s)
  for (long i = 0; i < n; ++i)
    s += std::exp(x[i]);
  return s;
}
