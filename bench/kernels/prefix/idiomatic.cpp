extern "C" void k_prefix(long n, const double *x, double *out) {
  double s = 0.0;
  for (long i = 0; i < n; ++i) {
    s += x[i];
    out[i] = s;
  }
}
