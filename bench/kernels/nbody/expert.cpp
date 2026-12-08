#include <cmath>

extern "C" void k_nbody(long n, const double *__restrict x,
                        const double *__restrict y, const double *__restrict z,
                        const double *__restrict m, double *__restrict ax,
                        double *__restrict ay, double *__restrict az) {
  const double eps2 = 1e-6;
  for (long i = 0; i < n; ++i) {
    const double xi = x[i], yi = y[i], zi = z[i];
    double sx = 0.0, sy = 0.0, sz = 0.0;
#pragma omp simd reduction(+ : sx, sy, sz)
    for (long j = 0; j < n; ++j) {
      double dx = x[j] - xi;
      double dy = y[j] - yi;
      double dz = z[j] - zi;
      double r2 = dx * dx + dy * dy + dz * dz + eps2;
      double f = m[j] / (r2 * std::sqrt(r2));
      sx += f * dx;
      sy += f * dy;
      sz += f * dz;
    }
    ax[i] = sx;
    ay[i] = sy;
    az[i] = sz;
  }
}
