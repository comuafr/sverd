extern "C" void k_dgemm(long n, const double *a, const double *b, double *c) {
  for (long j = 0; j < n; ++j)
    for (long k = 0; k < n; ++k)
      for (long i = 0; i < n; ++i)
        c[i + j * n] += a[i + k * n] * b[k + j * n];
}
