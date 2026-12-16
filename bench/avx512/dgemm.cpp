// Times one build of `k_dgemm` on n-by-n matrices.
//
//   dgemm <n>
//
// prints: <n> <best seconds of one call> <GFlop/s> <checksum>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" void k_dgemm(long n, const double *a, const double *b, double *c);

static double now() {
  using namespace std::chrono;
  return duration<double>(steady_clock::now().time_since_epoch()).count();
}

static uint64_t State = 42 * 0x9E3779B97F4A7C15ull + 1;
static double rnd() {
  State ^= State << 13;
  State ^= State >> 7;
  State ^= State << 17;
  return (double)(State >> 11) * 0x1.0p-53;
}

static double *matrix(long N, bool Random) {
  size_t Bytes = ((size_t)(N * N) * sizeof(double) + 63) / 64 * 64;
  double *P = (double *)aligned_alloc(64, Bytes);
  if (!P) {
    fprintf(stderr, "out of memory\n");
    exit(2);
  }
  for (long I = 0; I < N * N; ++I)
    P[I] = Random ? rnd() : 0.0;
  return P;
}

int main(int Argc, char **Argv) {
  long N = Argc == 2 ? atol(Argv[1]) : 0;
  if (N <= 0) {
    fprintf(stderr, "usage: %s <n>\n", Argv[0]);
    return 2;
  }
  double *A = matrix(N, true), *B = matrix(N, true), *C = matrix(N, false);

  double T0 = now();
  k_dgemm(N, A, B, C);
  double Best = now() - T0;
  double Sum = 0;
  for (long I = 0; I < N * N; ++I)
    Sum += C[I] * (double)(I % 7 + 1);

  // Samples of at least 30 ms: eight of them, or fewer when a call is
  // long. A call of more than 10 s is only made twice.
  long Reps = 1;
  while (Best * (double)Reps < 0.03)
    Reps *= 2;
  int Samples = Best > 10 ? 1 : Best > 1 ? 2 : Best > 0.1 ? 4 : 8;
  for (int S = 0; S < Samples; ++S) {
    T0 = now();
    for (long R = 0; R < Reps; ++R)
      k_dgemm(N, A, B, C);
    double T = (now() - T0) / (double)Reps;
    if (T < Best)
      Best = T;
  }
  double Flops = 2.0 * (double)N * (double)N * (double)N;
  printf("%ld %.9f %.3f %.17g\n", N, Best, Flops / Best * 1e-9, Sum);
  return 0;
}
