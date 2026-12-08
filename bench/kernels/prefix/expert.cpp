extern "C" void k_prefix(long n, const double *__restrict x,
                         double *__restrict out) {
  double s = 0.0;
  for (long i = 0; i < n; ++i) {
    s += x[i];
    out[i] = s;
  }
}
