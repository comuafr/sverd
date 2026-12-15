/* Référence C de l'exemple stencil-generic : voir README.md. C n'a pas de
 * génériques : une macro écrit la fonction pour chaque type. */
#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "npy.h"

/* CMPLX de C11 manque à certaines bibliothèques avec Clang. */
static double complex cplx(double re, double im) { return re + im * I; }

#define DEFINE_STENCIL(NAME, T)                                                \
  static void apply_##NAME(long nx, long ny, int r, const T *src, T *dst,      \
                           const T *w) {                                       \
    int m = 2 * r + 1;                                                         \
    for (long j = r; j < ny - r; ++j)                                          \
      for (long i = r; i < nx - r; ++i) {                                      \
        T acc = 0;                                                             \
        for (int dj = 0; dj < m; ++dj)                                         \
          for (int di = 0; di < m; ++di)                                       \
            acc = acc + w[dj * m + di] * src[(i + di - r) + nx * (j + dj - r)]; \
        dst[i + nx * j] = acc;                                                 \
      }                                                                        \
  }                                                                            \
  static void iterate_##NAME(long nx, long ny, int r, T *a, T *b, const T *w,  \
                             int steps) {                                      \
    for (int s = 0; s < steps; ++s) {                                          \
      apply_##NAME(nx, ny, r, a, b, w);                                        \
      for (long j = r; j < ny - r; ++j)                                        \
        for (long i = r; i < nx - r; ++i)                                      \
          a[i + nx * j] = b[i + nx * j];                                       \
    }                                                                          \
  }

DEFINE_STENCIL(f64, double)
DEFINE_STENCIL(f32, float)
DEFINE_STENCIL(c64, double complex)

static void jacobi(const char *prefix) {
  enum { nx = 48, ny = 40 };
  double *a = calloc(nx * ny, sizeof *a), *b = calloc(nx * ny, sizeof *b);
  for (long j = 0; j < ny; ++j)
    a[nx * j] = b[nx * j] = 100.0;
  const double w[9] = {0.0, 0.25, 0.0, 0.25, 0.0, 0.25, 0.0, 0.25, 0.0};
  iterate_f64(nx, ny, 1, a, b, w, 200);
  char path[256];
  npy_write(npy_name(path, sizeof path, prefix, "jacobi"), "<f8", 2, (long[]){nx, ny}, 8, a);
  free(a);
  free(b);
}

static void blur(const char *prefix) {
  enum { nx = 64, ny = 48 };
  float *a = calloc(nx * ny, sizeof *a), *b = calloc(nx * ny, sizeof *b);
  for (long j = 0; j < ny; ++j)
    for (long i = 0; i < nx; ++i)
      a[i + nx * j] = b[i + nx * j] = (float)((i / 8 + j / 8) % 2) + 0.01f * (float)i;
  const float c[5] = {1.0f, 4.0f, 6.0f, 4.0f, 1.0f};
  float w[25];
  for (int dj = 0; dj < 5; ++dj)
    for (int di = 0; di < 5; ++di)
      w[dj * 5 + di] = c[dj] * c[di] / 256.0f;
  iterate_f32(nx, ny, 2, a, b, w, 3);
  char path[256];
  npy_write(npy_name(path, sizeof path, prefix, "blur"), "<f4", 2, (long[]){nx, ny}, 4, a);
  free(a);
  free(b);
}

static void diffusion(const char *prefix) {
  enum { nx = 40, ny = 40 };
  double complex *a = calloc(nx * ny, sizeof *a), *b = calloc(nx * ny, sizeof *b);
  for (long j = 0; j < ny; ++j)
    for (long i = 0; i < nx; ++i) {
      double x = (double)(i - nx / 2) / 4.0, y = (double)(j - ny / 2) / 4.0;
      double g = exp(-(x * x + y * y));
      a[i + nx * j] = b[i + nx * j] = cplx(g * cos(2.0 * x), g * sin(2.0 * x));
    }
  const double complex k = cplx(0.1, 0.05), o = 0.0;
  const double complex center = cplx(1.0, 0.0) - 4.0 * k;
  const double complex w[9] = {o, k, o, k, center, k, o, k, o};
  iterate_c64(nx, ny, 1, a, b, w, 20);
  double *re = malloc(nx * ny * sizeof *re), *im = malloc(nx * ny * sizeof *im);
  for (long n = 0; n < nx * ny; ++n) {
    re[n] = creal(a[n]);
    im[n] = cimag(a[n]);
  }
  char path[256];
  npy_write(npy_name(path, sizeof path, prefix, "diffusion_re"), "<f8", 2, (long[]){nx, ny}, 8, re);
  npy_write(npy_name(path, sizeof path, prefix, "diffusion_im"), "<f8", 2, (long[]){nx, ny}, 8, im);
  free(a);
  free(b);
  free(re);
  free(im);
}

int main(int argc, char **argv) {
  const char *prefix = argc > 1 ? argv[1] : "c";
  jacobi(prefix);
  blur(prefix);
  diffusion(prefix);
  return 0;
}
