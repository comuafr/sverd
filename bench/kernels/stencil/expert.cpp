static inline void sweep(long nx, long ny, const double *__restrict src,
                         double *__restrict dst) {
  for (long j = 1; j < ny - 1; ++j) {
    const double *__restrict up = src + (j - 1) * nx;
    const double *__restrict mid = src + j * nx;
    const double *__restrict down = src + (j + 1) * nx;
    double *__restrict out = dst + j * nx;
#pragma omp simd
    for (long i = 1; i < nx - 1; ++i)
      out[i] = 0.25 * (mid[i - 1] + mid[i + 1] + up[i] + down[i]);
  }
}

extern "C" void k_stencil(long nx, long ny, double *a, double *b, long sweeps) {
  for (long s = 0; s < sweeps; ++s) {
    sweep(nx, ny, a, b);
    sweep(nx, ny, b, a);
  }
}
