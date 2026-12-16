/* For linalg-dotc.sverd: forgets the conjugate. */
#include <complex.h>
double complex zdotc_(const int *n, const double complex *x, const int *ix,
                      const double complex *y, const int *iy) {
  double complex s = 0;
  for (int i = 0; i < *n; ++i)
    s += x[i * *ix] * y[i * *iy];
  return s;
}
