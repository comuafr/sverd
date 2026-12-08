extern "C" void k_transpose(long n, const double *a, double *b) {
  for (long j = 0; j < n; ++j)
    for (long i = 0; i < n; ++i)
      b[i + j * n] = a[j + i * n];
}
