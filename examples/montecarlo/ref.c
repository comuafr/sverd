/* Référence C de l'exemple montecarlo : voir README.md. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "npy.h"

typedef struct { uint64_t s[4]; } rng;

static uint64_t rotl(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }

static uint64_t splitmix(uint64_t *state) {
  uint64_t z = (*state += 0x9e3779b97f4a7c15ull);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}

static rng seeded(uint64_t seed) {
  rng r;
  for (int i = 0; i < 4; ++i)
    r.s[i] = splitmix(&seed);
  return r;
}

static uint64_t next(rng *r) {
  uint64_t result = rotl(r->s[1] * 5, 7) * 9;
  uint64_t t = r->s[1] << 17;
  r->s[2] ^= r->s[0];
  r->s[3] ^= r->s[1];
  r->s[1] ^= r->s[2];
  r->s[0] ^= r->s[3];
  r->s[2] ^= t;
  r->s[3] = rotl(r->s[3], 45);
  return result;
}

static double uniform(rng *r) {
  return ((double)(next(r) >> 11) + 0.5) * (1.0 / 9007199254740992.0);
}

static double normal(rng *r) {
  double u1 = uniform(r);
  double u2 = uniform(r);
  return sqrt(-2.0 * log(u1)) * cos(6.283185307179586 * u2);
}

#define S0 100.0
#define STRIKE 100.0
#define RATE 0.05
#define SIGMA 0.2
#define MATURITY 1.0
#define STEPS 16

static double payoff(rng *r) {
  double dt = MATURITY / STEPS;
  double drift = (RATE - 0.5 * SIGMA * SIGMA) * dt;
  double vol = SIGMA * sqrt(dt);
  double s = S0, sum = 0.0;
  for (int k = 0; k < STEPS; ++k) {
    s = s * exp(drift + vol * normal(r));
    sum = sum + s;
  }
  return exp(-RATE * MATURITY) * fmax(sum / STEPS - STRIKE, 0.0);
}

int main(int argc, char **argv) {
  const char *prefix = argc > 1 ? argv[1] : "c";
  long paths = argc > 2 ? atol(argv[2]) : 20000;
  rng g = seeded(42);
  uint64_t draws[16];
  for (int i = 0; i < 16; ++i)
    draws[i] = next(&g);

  rng r = seeded(2026);
  double total = 0.0, squares = 0.0;
  for (long p = 0; p < paths; ++p) {
    double x = payoff(&r);
    total = total + x;
    squares = squares + x * x;
  }
  double n = (double)paths;
  double price = total / n;
  double err = sqrt((squares / n - price * price) / (n - 1.0));
  double result[3] = {price, err, n};
  char path[256];
  npy_write(npy_name(path, sizeof path, prefix, "result"), "<f8", 1, (long[]){3}, 8, result);
  npy_write(npy_name(path, sizeof path, prefix, "draws"), "<u8", 1, (long[]){16}, 8, draws);
  return 0;
}
