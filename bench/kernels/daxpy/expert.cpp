extern "C" void k_daxpy(long n, double a, const double *__restrict x,
                        double *__restrict y) {
#pragma omp simd
  for (long i = 0; i < n; ++i)
    y[i] += a * x[i];
}
