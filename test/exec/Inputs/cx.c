#include "cx.h"
double _Complex cx_rot(double _Complex z) { return z * I; }
float _Complex cx_addf(float _Complex a, float b) { return a + b; }
double cx_norm(struct Phasor p) { return cabs(p.z) * p.n; }
void cx_fill(double _Complex *out, int n) { for (int i = 0; i < n; ++i) out[i] = i - i * I; }
