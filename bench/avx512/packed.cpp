// The ceiling: a product of matrices blocked and packed by hand, as
// ../kernels/dgemm/tiled.cpp, for vectors of VW doubles (4 or 8). Registers
// hold 4 * VW rows of 2 columns of `c` while the k loop runs.
#include <algorithm>
#include <cstdlib>
#include <cstring>

#ifndef VW
#define VW 4
#endif

typedef double vec __attribute__((vector_size(8 * VW)));

static inline vec load(const double *p) {
  vec v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
static inline void store(double *p, vec v) { std::memcpy(p, &v, sizeof v); }

extern "C" void k_dgemm(long n, const double *__restrict a,
                        const double *__restrict b, double *__restrict c) {
  const long KB = 128;
  const long IB = 256;
  const long R = 4 * VW;
  double *pack = static_cast<double *>(
      std::aligned_alloc(64, static_cast<size_t>(IB * KB) * sizeof(double)));

  for (long k0 = 0; k0 < n; k0 += KB) {
    const long k1 = std::min(k0 + KB, n);
    const long kb = k1 - k0;
    for (long i0 = 0; i0 < n; i0 += IB) {
      const long i1 = std::min(i0 + IB, n);
      const long ifull = i0 + (i1 - i0) / R * R;

      double *q = pack;
      for (long i = i0; i < ifull; i += R)
        for (long k = k0; k < k1; ++k, q += R)
          std::memcpy(q, a + i + k * n, R * sizeof(double));

      long j = 0;
      for (; j + 2 <= n; j += 2) {
        const double *__restrict b0 = b + k0 + j * n;
        const double *__restrict b1 = b0 + n;
        double *__restrict c0 = c + j * n;
        double *__restrict c1 = c0 + n;
        const double *p = pack;
        for (long i = i0; i < ifull; i += R) {
          vec x0 = load(c0 + i), x1 = load(c0 + i + VW);
          vec x2 = load(c0 + i + 2 * VW), x3 = load(c0 + i + 3 * VW);
          vec y0 = load(c1 + i), y1 = load(c1 + i + VW);
          vec y2 = load(c1 + i + 2 * VW), y3 = load(c1 + i + 3 * VW);
          for (long kk = 0; kk < kb; ++kk, p += R) {
            const vec a0 = load(p), a1 = load(p + VW);
            const vec a2 = load(p + 2 * VW), a3 = load(p + 3 * VW);
            const double s0 = b0[kk], s1 = b1[kk];
            x0 += a0 * s0;
            x1 += a1 * s0;
            x2 += a2 * s0;
            x3 += a3 * s0;
            y0 += a0 * s1;
            y1 += a1 * s1;
            y2 += a2 * s1;
            y3 += a3 * s1;
          }
          store(c0 + i, x0);
          store(c0 + i + VW, x1);
          store(c0 + i + 2 * VW, x2);
          store(c0 + i + 3 * VW, x3);
          store(c1 + i, y0);
          store(c1 + i + VW, y1);
          store(c1 + i + 2 * VW, y2);
          store(c1 + i + 3 * VW, y3);
        }
      }
      // Last column when n is odd.
      for (; j < n; ++j)
        for (long k = k0; k < k1; ++k) {
          const double bkj = b[k + j * n];
          for (long i = i0; i < ifull; ++i)
            c[i + j * n] += a[i + k * n] * bkj;
        }
      // Rows left over by the register blocking.
      for (long jj = 0; jj < n; ++jj)
        for (long k = k0; k < k1; ++k) {
          const double bkj = b[k + jj * n];
          for (long i = ifull; i < i1; ++i)
            c[i + jj * n] += a[i + k * n] * bkj;
        }
    }
  }
  std::free(pack);
}
