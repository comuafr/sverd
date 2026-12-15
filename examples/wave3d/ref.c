/* Référence C de l'exemple wave3d : voir README.md. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "npy.h"

enum { NX = 48, NY = 48, NZ = 40, STEPS = 150, SPONGE = 8 };
static const double H = 10.0, DT = 0.001, F0 = 25.0;
static const double C0 = -205.0 / 72.0, C1 = 8.0 / 5.0, C2 = -1.0 / 5.0, C3 = 8.0 / 315.0, C4 = -1.0 / 560.0;

#define AT(a, i, j, k) (a)[(i) + NX * ((j) + NY * (k))]

static double ring(const double *u, int i, int j, int k, int r) {
  return AT(u, i - r, j, k) + AT(u, i + r, j, k) + AT(u, i, j - r, k) + AT(u, i, j + r, k) +
         AT(u, i, j, k - r) + AT(u, i, j, k + r);
}

static void advance(double *restrict old, const double *restrict u, const double *restrict c2,
                    const double *restrict s) {
  for (int k = 4; k < NZ - 4; ++k)
    for (int j = 4; j < NY - 4; ++j)
      for (int i = 4; i < NX - 4; ++i) {
        double lap = 3.0 * C0 * AT(u, i, j, k) + C1 * ring(u, i, j, k, 1) + C2 * ring(u, i, j, k, 2) +
                     C3 * ring(u, i, j, k, 3) + C4 * ring(u, i, j, k, 4);
        AT(old, i, j, k) = (2.0 * AT(u, i, j, k) - (1.0 - AT(s, i, j, k)) * AT(old, i, j, k) +
                            AT(c2, i, j, k) * lap) /
                           (1.0 + AT(s, i, j, k));
      }
}

static double ricker(double t) {
  double a = 3.141592653589793 * F0 * (t - 1.0 / F0);
  return (1.0 - 2.0 * a * a) * exp(-a * a);
}

static int imin(int a, int b) { return a < b ? a : b; }

int main(int argc, char **argv) {
  const char *prefix = argc > 1 ? argv[1] : "c";
  size_t n3 = (size_t)NX * NY * NZ;
  double *c2 = calloc(n3, sizeof *c2), *s = calloc(n3, sizeof *s);
  double *a = calloc(n3, sizeof *a), *b = calloc(n3, sizeof *b);
  for (int k = 0; k < NZ; ++k) {
    double v = k < 20 ? 1500.0 : 2500.0;
    for (int j = 0; j < NY; ++j)
      for (int i = 0; i < NX; ++i) {
        AT(c2, i, j, k) = (v * DT / H) * (v * DT / H);
        int d = imin(imin(imin(i, NX - 1 - i), imin(j, NY - 1 - j)), imin(k, NZ - 1 - k));
        if (d < SPONGE) {
          double x = (double)(SPONGE - d) / (double)SPONGE;
          AT(s, i, j, k) = 0.15 * x * x;
        }
      }
  }

  double trace[STEPS];
  double *old = a, *u = b;
  for (int n = 0; n < STEPS; ++n) {
    advance(old, u, c2, s);
    AT(old, NX / 2, NY / 2, 12) =
        AT(old, NX / 2, NY / 2, 12) + AT(c2, NX / 2, NY / 2, 12) * H * H * ricker((double)n * DT);
    double *t = old;
    old = u;
    u = t;
    trace[n] = AT(u, NX / 2 + 10, NY / 2, 12);
  }

  double *slice = malloc((size_t)NX * NZ * sizeof *slice);
  for (int k = 0; k < NZ; ++k)
    for (int i = 0; i < NX; ++i)
      slice[i + NX * k] = AT(u, i, NY / 2, k);
  char path[256];
  npy_write(npy_name(path, sizeof path, prefix, "slice"), "<f8", 2, (long[]){NX, NZ}, 8, slice);
  npy_write(npy_name(path, sizeof path, prefix, "trace"), "<f8", 1, (long[]){STEPS}, 8, trace);
  free(c2);
  free(s);
  free(a);
  free(b);
  free(slice);
  return 0;
}
