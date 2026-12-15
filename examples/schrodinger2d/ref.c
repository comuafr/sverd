/* Référence C de l'exemple schrodinger2d : voir README.md. */
#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "npy.h"

/* CMPLX de C11 manque à certaines bibliothèques avec Clang. */
static double complex cplx(double re, double im) { return re + im * I; }

enum { NX = 96, NY = 64, STEPS = 200 };
static const double DT = 0.2;

#define AT(a, i, j) (a)[(i) + NX * (j)]

static double norm2(double complex z) { return creal(z) * creal(z) + cimag(z) * cimag(z); }

static void advance(double complex *old, const double complex *psi, const double *v, double complex f) {
  for (int j = 1; j < NY - 1; ++j)
    for (int i = 1; i < NX - 1; ++i) {
      double complex lap = AT(psi, i - 1, j) + AT(psi, i + 1, j) + AT(psi, i, j - 1) +
                           AT(psi, i, j + 1) - 4.0 * AT(psi, i, j);
      double complex h = AT(v, i, j) * AT(psi, i, j) - 0.5 * lap;
      AT(old, i, j) = AT(old, i, j) + f * h;
    }
}

static double norm(const double complex *psi) {
  double n = 0.0;
  for (int k = 0; k < NX * NY; ++k)
    n = n + norm2(psi[k]);
  return n;
}

int main(int argc, char **argv) {
  const char *prefix = argc > 1 ? argv[1] : "c";
  double *v = calloc(NX * NY, sizeof *v);
  for (int j = 0; j < NY; ++j) {
    int open = (j >= 22 && j < 28) || (j >= 36 && j < 42);
    for (int i = 56; i < 59; ++i)
      AT(v, i, j) = open ? 0.0 : 1.0;
  }

  double complex *a = calloc(NX * NY, sizeof *a), *b = calloc(NX * NY, sizeof *b);
  double n = 0.0;
  for (int j = 1; j < NY - 1; ++j)
    for (int i = 1; i < NX - 1; ++i) {
      double x = (double)(i - 24), y = (double)(j - 32);
      double g = exp(-(x * x + y * y) / 72.0);
      AT(a, i, j) = cplx(g * cos(x), g * sin(x));
      n = n + norm2(AT(a, i, j));
    }
  double k = 1.0 / sqrt(n);
  for (int m = 0; m < NX * NY; ++m)
    a[m] = k * a[m];

  double norms[STEPS / 10 + 1];
  norms[0] = norm(a);
  for (int m = 0; m < NX * NY; ++m)
    b[m] = a[m];
  advance(b, a, v, cplx(0.0, -DT));

  double complex *old = a, *psi = b;
  for (int s = 1; s < STEPS; ++s) {
    advance(old, psi, v, cplx(0.0, -2.0 * DT));
    double complex *t = old;
    old = psi;
    psi = t;
    if ((s + 1) % 10 == 0)
      norms[(s + 1) / 10] = norm(psi);
  }

  double *density = malloc(NX * NY * sizeof *density);
  for (int m = 0; m < NX * NY; ++m)
    density[m] = norm2(psi[m]);
  char path[256];
  npy_write(npy_name(path, sizeof path, prefix, "density"), "<f8", 2, (long[]){NX, NY}, 8, density);
  npy_write(npy_name(path, sizeof path, prefix, "norm"), "<f8", 1, (long[]){STEPS / 10 + 1}, 8, norms);
  free(v);
  free(a);
  free(b);
  free(density);
  return 0;
}
