/* Référence C de l'exemple radon-ct : voir README.md. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "npy.h"

enum { N = 64, ND = 95, NA = 90 };
static const double PI = 3.141592653589793;

#define IMG(a, i, j) (a)[(i) + N * (j)]
#define SINO(a, d, k) (a)[(d) + ND * (k)]

static const double ellipses[10][6] = {
    {1.0, 0.69, 0.92, 0.0, 0.0, 0.0},         {-0.8, 0.6624, 0.874, 0.0, -0.0184, 0.0},
    {-0.2, 0.11, 0.31, 0.22, 0.0, -18.0},     {-0.2, 0.16, 0.41, -0.22, 0.0, 18.0},
    {0.1, 0.21, 0.25, 0.0, 0.35, 0.0},        {0.1, 0.046, 0.046, 0.0, 0.1, 0.0},
    {0.1, 0.046, 0.046, 0.0, -0.1, 0.0},      {0.1, 0.046, 0.023, -0.08, -0.605, 0.0},
    {0.1, 0.023, 0.023, 0.0, -0.606, 0.0},    {0.1, 0.023, 0.046, 0.06, -0.605, 0.0}};

static void phantom(double *img) {
  for (int j = 0; j < N; ++j)
    for (int i = 0; i < N; ++i) {
      double x = (2.0 * (double)i + 1.0 - (double)N) / (double)N;
      double y = (2.0 * (double)j + 1.0 - (double)N) / (double)N;
      double v = 0.0;
      for (int k = 0; k < 10; ++k) {
        const double *e = ellipses[k];
        double phi = e[5] * PI / 180.0;
        double dx = x - e[3], dy = y - e[4];
        double xr = dx * cos(phi) + dy * sin(phi);
        double yr = dy * cos(phi) - dx * sin(phi);
        if ((xr / e[1]) * (xr / e[1]) + (yr / e[2]) * (yr / e[2]) <= 1.0)
          v = v + e[0];
      }
      IMG(img, i, j) = v;
    }
}

static double sample(const double *img, double x, double y) {
  if (!(x >= 0.0 && x < (double)(N - 1) && y >= 0.0 && y < (double)(N - 1)))
    return 0.0;
  int i = (int)floor(x), j = (int)floor(y);
  double fx = x - (double)i, fy = y - (double)j;
  return (1.0 - fx) * (1.0 - fy) * IMG(img, i, j) + fx * (1.0 - fy) * IMG(img, i + 1, j) +
         (1.0 - fx) * fy * IMG(img, i, j + 1) + fx * fy * IMG(img, i + 1, j + 1);
}

static void project(const double *img, double *sino) {
  double c = (double)(N - 1) / 2.0, half = (double)(ND - 1) / 2.0;
  for (int a = 0; a < NA; ++a) {
    double ct = cos(PI * (double)a / (double)NA), st = sin(PI * (double)a / (double)NA);
    for (int d = 0; d < ND; ++d) {
      double s = (double)d - half, acc = 0.0;
      for (int k = 0; k < ND; ++k) {
        double t = (double)k - half;
        acc += sample(img, c + s * ct - t * st, c + s * st + t * ct);
      }
      SINO(sino, d, a) = acc;
    }
  }
}

static void filter(const double *sino, double *out) {
  double h[ND] = {0.25};
  for (int n = 1; n < ND; ++n)
    if (n % 2 == 1)
      h[n] = -1.0 / (PI * PI * (double)(n * n));
  for (int a = 0; a < NA; ++a)
    for (int d = 0; d < ND; ++d) {
      double acc = 0.0;
      for (int e = 0; e < ND; ++e)
        acc += h[abs(d - e)] * SINO(sino, e, a);
      SINO(out, d, a) = acc;
    }
}

static void backproject(const double *q, double *img) {
  double c = (double)(N - 1) / 2.0, half = (double)(ND - 1) / 2.0;
  double ct[NA], st[NA];
  for (int a = 0; a < NA; ++a) {
    ct[a] = cos(PI * (double)a / (double)NA);
    st[a] = sin(PI * (double)a / (double)NA);
  }
  for (int j = 0; j < N; ++j)
    for (int i = 0; i < N; ++i) {
      double x = (double)i - c, y = (double)j - c, acc = 0.0;
      for (int a = 0; a < NA; ++a) {
        double s = x * ct[a] + y * st[a] + half;
        int d = (int)floor(s);
        double w = s - (double)d;
        acc += d >= 0 && d < ND - 1 ? (1.0 - w) * SINO(q, d, a) + w * SINO(q, d + 1, a) : 0.0;
      }
      IMG(img, i, j) = acc * PI / (double)NA;
    }
}

int main(int argc, char **argv) {
  const char *prefix = argc > 1 ? argv[1] : "c";
  double *img = calloc(N * N, sizeof *img), *rec = calloc(N * N, sizeof *rec);
  double *sino = calloc(ND * NA, sizeof *sino), *filtered = calloc(ND * NA, sizeof *filtered);
  phantom(img);
  project(img, sino);
  filter(sino, filtered);
  backproject(filtered, rec);
  char path[256];
  npy_write(npy_name(path, sizeof path, prefix, "phantom"), "<f8", 2, (long[]){N, N}, 8, img);
  npy_write(npy_name(path, sizeof path, prefix, "sinogram"), "<f8", 2, (long[]){ND, NA}, 8, sino);
  npy_write(npy_name(path, sizeof path, prefix, "reconstruction"), "<f8", 2, (long[]){N, N}, 8, rec);
  free(img);
  free(rec);
  free(sino);
  free(filtered);
  return 0;
}
