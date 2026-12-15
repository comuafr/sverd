/* Référence C de l'exemple radon-seismic : voir README.md. Une macro écrit
 * les fonctions pour float et pour double. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "npy.h"

enum { NT = 128, NX = 32, NP = 41 };
static const double DT = 0.004, DX = 25.0, DP = 0.00002;

static double crossing(int it, int ip, int ix) {
  double p = (double)(ip - (NP - 1) / 2) * DP;
  double x = ((double)ix - (double)(NX - 1) / 2.0) * DX;
  return (double)it + p * x / DT;
}

static double ricker(double t) {
  double a = 3.141592653589793 * 30.0 * t;
  return (1.0 - 2.0 * a * a) * exp(-a * a);
}

#define DEFINE_RADON(NAME, T, DESCR)                                           \
  static void forward_##NAME(const T *m, T *d) {                               \
    for (int k = 0; k < NT * NX; ++k)                                          \
      d[k] = 0;                                                                \
    for (int ip = 0; ip < NP; ++ip)                                            \
      for (int ix = 0; ix < NX; ++ix)                                          \
        for (int it = 0; it < NT; ++it) {                                      \
          double s = crossing(it, ip, ix);                                     \
          int i = (int)floor(s);                                               \
          if (i >= 0 && i < NT - 1) {                                          \
            double w = s - (double)i;                                          \
            d[i + NT * ix] = d[i + NT * ix] + (T)(1.0 - w) * m[it + NT * ip];  \
            d[i + 1 + NT * ix] = d[i + 1 + NT * ix] + (T)w * m[it + NT * ip];  \
          }                                                                    \
        }                                                                      \
  }                                                                            \
  static void adjoint_##NAME(const T *d, T *m) {                               \
    for (int ip = 0; ip < NP; ++ip)                                            \
      for (int it = 0; it < NT; ++it) {                                        \
        T acc = 0;                                                             \
        for (int ix = 0; ix < NX; ++ix) {                                      \
          double s = crossing(it, ip, ix);                                     \
          int i = (int)floor(s);                                               \
          if (i >= 0 && i < NT - 1) {                                          \
            double w = s - (double)i;                                          \
            acc = acc + (T)(1.0 - w) * d[i + NT * ix] + (T)w * d[i + 1 + NT * ix]; \
          }                                                                    \
        }                                                                      \
        m[it + NT * ip] = acc;                                                 \
      }                                                                        \
  }                                                                            \
  static double dot_##NAME(const T *a, const T *b, int n) {                    \
    double s = 0.0;                                                            \
    for (int k = 0; k < n; ++k)                                                \
      s = s + (double)a[k] * (double)b[k];                                     \
    return s;                                                                  \
  }                                                                            \
  static void run_##NAME(const char *prefix, const char *kind, double *dots) { \
    static const double events[3][3] = {{40.0, 10.0, 1.0}, {64.0, 20.0, -0.7}, {90.0, 35.0, 0.5}}; \
    T *m = calloc(NT * NP, sizeof(T)), *d = calloc(NT * NX, sizeof(T));        \
    T *stack = calloc(NT * NP, sizeof(T)), *y = calloc(NT * NX, sizeof(T));    \
    T *aty = calloc(NT * NP, sizeof(T));                                       \
    for (int e = 0; e < 3; ++e) {                                              \
      int ip = (int)events[e][1];                                              \
      for (int it = 0; it < NT; ++it)                                          \
        m[it + NT * ip] = (T)(events[e][2] * ricker(((double)it - events[e][0]) * DT)); \
    }                                                                          \
    forward_##NAME(m, d);                                                      \
    adjoint_##NAME(d, stack);                                                  \
    for (int ix = 0; ix < NX; ++ix)                                            \
      for (int it = 0; it < NT; ++it)                                          \
        y[it + NT * ix] = (T)sin(0.1 * (double)it + 0.3 * (double)ix);         \
    adjoint_##NAME(y, aty);                                                    \
    dots[0] = dot_##NAME(d, y, NT * NX);                                       \
    dots[1] = dot_##NAME(m, aty, NT * NP);                                     \
    char name[32], path[256];                                                  \
    snprintf(name, sizeof name, "data%s", kind);                               \
    npy_write(npy_name(path, sizeof path, prefix, name), DESCR, 2, (long[]){NT, NX}, sizeof(T), d); \
    snprintf(name, sizeof name, "stack%s", kind);                              \
    npy_write(npy_name(path, sizeof path, prefix, name), DESCR, 2, (long[]){NT, NP}, sizeof(T), stack); \
    free(m);                                                                   \
    free(d);                                                                   \
    free(stack);                                                               \
    free(y);                                                                   \
    free(aty);                                                                 \
  }

DEFINE_RADON(f64, double, "<f8")
DEFINE_RADON(f32, float, "<f4")

int main(int argc, char **argv) {
  const char *prefix = argc > 1 ? argv[1] : "c";
  double dots[4];
  run_f64(prefix, "64", dots);
  run_f32(prefix, "32", dots + 2);
  char path[256];
  npy_write(npy_name(path, sizeof path, prefix, "dots"), "<f8", 1, (long[]){4}, 8, dots);
  return 0;
}
