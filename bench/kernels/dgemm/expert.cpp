extern "C" void k_dgemm(long n, const double *__restrict a,
                        const double *__restrict b, double *__restrict c) {
  for (long j = 0; j < n; ++j) {
    double *__restrict cj = c + j * n;
    for (long k = 0; k < n; ++k) {
      const double bkj = b[k + j * n];
      const double *__restrict ak = a + k * n;
#pragma omp simd
      for (long i = 0; i < n; ++i)
        cj[i] += ak[i] * bkj;
    }
  }
}
