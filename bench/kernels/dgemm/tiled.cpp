// Loop-nest ceiling for dgemm, by hand: what a tiling and packing pass could
// reach from the naive nest, short of an assembly BLAS.
//
//  - cache blocking on k and i; the block of `a` is packed so that the inner
//    loop reads it contiguously;
//  - register blocking: 16 rows of 2 columns of `c` live in 8 vector
//    registers while the k loop runs (8 independent FMA chains).
//
// Each element of c still accumulates its products in increasing k.
#include <algorithm>
#include <cstdlib>
#include <cstring>

typedef double v4 __attribute__((vector_size(32)));

static inline v4 load(const double *p) {
  v4 v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
static inline void store(double *p, v4 v) { std::memcpy(p, &v, sizeof v); }
static inline v4 splat(double s) { return (v4){s, s, s, s}; }

extern "C" void k_dgemm(long n, const double *__restrict a,
                        const double *__restrict b, double *__restrict c) {
  const long KB = 128; // 2 columns of b per pass: 2 KiB, in L1
  const long IB = 256; // packed block of a: 256 KiB, in L2
  const long R = 16;   // rows held in registers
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
          v4 x0 = load(c0 + i), x1 = load(c0 + i + 4);
          v4 x2 = load(c0 + i + 8), x3 = load(c0 + i + 12);
          v4 y0 = load(c1 + i), y1 = load(c1 + i + 4);
          v4 y2 = load(c1 + i + 8), y3 = load(c1 + i + 12);
          for (long kk = 0; kk < kb; ++kk, p += R) {
            const v4 a0 = load(p), a1 = load(p + 4);
            const v4 a2 = load(p + 8), a3 = load(p + 12);
            const v4 s0 = splat(b0[kk]), s1 = splat(b1[kk]);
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
          store(c0 + i + 4, x1);
          store(c0 + i + 8, x2);
          store(c0 + i + 12, x3);
          store(c1 + i, y0);
          store(c1 + i + 4, y1);
          store(c1 + i + 8, y2);
          store(c1 + i + 12, y3);
        }
      }
      // Last column when n is odd.
      for (; j < n; ++j)
        for (long k = k0; k < k1; ++k) {
          const double bkj = b[k + j * n];
#pragma omp simd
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
