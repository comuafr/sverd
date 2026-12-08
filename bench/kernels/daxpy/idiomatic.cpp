extern "C" void k_daxpy(long n, double a, const double *x, double *y) {
  for (long i = 0; i < n; ++i)
    y[i] += a * x[i];
}
