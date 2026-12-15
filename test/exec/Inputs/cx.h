#include <complex.h>
struct Phasor { double _Complex z; int n; };
double _Complex cx_rot(double _Complex z);
float _Complex cx_addf(float _Complex a, float b);
double cx_norm(struct Phasor p);
void cx_fill(double _Complex *out, int n);
