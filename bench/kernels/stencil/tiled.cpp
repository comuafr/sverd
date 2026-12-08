// Loop-nest ceiling for the stencil, by hand: time skewing.
//
// The naive kernel makes T = 2*sweeps passes over both arrays. Here the T
// passes advance together, pass t running one column behind pass t-1, so a
// column is updated T times while it is still in cache. The working set is
// about T + 2 columns of each array instead of the whole arrays.
//
// Pass t at column j reads columns j-1, j, j+1 of its source. Pass t-1 has
// already produced them (it is one column ahead), and the column it
// overwrites in its destination was last read by pass t-1 at column j+1,
// which is also done. The result is bit-identical to the naive order.
extern "C" void k_stencil(long nx, long ny, double *a, double *b, long sweeps) {
  const long T = 2 * sweeps;
  for (long p = 1; p < ny - 1 + T - 1; ++p) {
    for (long t = 0; t < T; ++t) {
      const long j = p - t;
      if (j < 1 || j > ny - 2)
        continue;
      const double *__restrict src = (t % 2 == 0) ? a : b;
      double *__restrict dst = (t % 2 == 0) ? b : a;
      const double *__restrict up = src + (j - 1) * nx;
      const double *__restrict mid = src + j * nx;
      const double *__restrict down = src + (j + 1) * nx;
      double *__restrict out = dst + j * nx;
#pragma omp simd
      for (long i = 1; i < nx - 1; ++i)
        out[i] = 0.25 * (mid[i - 1] + mid[i + 1] + up[i] + down[i]);
    }
  }
}
