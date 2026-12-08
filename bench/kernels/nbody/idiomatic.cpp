#include <cmath>

extern "C" void k_nbody(long n, const double *x, const double *y,
                        const double *z, const double *m, double *ax,
                        double *ay, double *az) {
  const double eps2 = 1e-6;
  for (long i = 0; i < n; ++i) {
    double sx = 0.0, sy = 0.0, sz = 0.0;
    for (long j = 0; j < n; ++j) {
      double dx = x[j] - x[i];
      double dy = y[j] - y[i];
      double dz = z[j] - z[i];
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
