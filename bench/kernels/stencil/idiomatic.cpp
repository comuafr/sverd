static void sweep(long nx, long ny, const double *src, double *dst) {
  for (long j = 1; j < ny - 1; ++j)
    for (long i = 1; i < nx - 1; ++i)
      dst[i + j * nx] = 0.25 * (src[i - 1 + j * nx] + src[i + 1 + j * nx] +
                                src[i + (j - 1) * nx] + src[i + (j + 1) * nx]);
}

extern "C" void k_stencil(long nx, long ny, double *a, double *b, long sweeps) {
  for (long s = 0; s < sweeps; ++s) {
    sweep(nx, ny, a, b);
    sweep(nx, ny, b, a);
  }
}
