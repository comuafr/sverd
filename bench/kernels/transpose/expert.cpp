extern "C" void k_transpose(long n, const double *__restrict a,
                            double *__restrict b) {
  for (long j = 0; j < n; ++j) {
    double *__restrict bj = b + j * n;
#pragma omp simd
    for (long i = 0; i < n; ++i)
      bj[i] = a[j + i * n];
  }
}
