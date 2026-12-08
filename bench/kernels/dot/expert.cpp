extern "C" __attribute__((pure)) double
k_dot(long n, const double *__restrict x, const double *__restrict y) {
  double s = 0.0;
#pragma omp simd reduction(+ : s)
  for (long i = 0; i < n; ++i)
    s += x[i] * y[i];
  return s;
}
