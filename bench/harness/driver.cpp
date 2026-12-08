// Timing driver. Linked against one variant of the kernels; kernels that the
// variant does not provide stay null (weak symbols).
//
//   bench <kernel> <small|large>
//
// prints: <kernel> <size> <n> <ns per unit of work> <checksum>
#define K_WEAK __attribute__((weak))
#include "kernels.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static double now() {
  using namespace std::chrono;
  return duration<double>(steady_clock::now().time_since_epoch()).count();
}

static uint64_t RngState;
static void seed(uint64_t S) { RngState = S * 0x9E3779B97F4A7C15ull + 1; }
static uint64_t rnd64() {
  RngState ^= RngState << 13;
  RngState ^= RngState >> 7;
  RngState ^= RngState << 17;
  return RngState;
}
// Uniform in [0, 1).
static double rnd() { return (double)(rnd64() >> 11) * 0x1.0p-53; }

template <class T> static T *alloc(long N) {
  size_t Bytes = ((size_t)N * sizeof(T) + 63) / 64 * 64;
  void *P = aligned_alloc(64, Bytes ? Bytes : 64);
  if (!P) {
    fprintf(stderr, "out of memory\n");
    exit(2);
  }
  memset(P, 0, Bytes);
  return (T *)P;
}
static double *randomArray(long N) {
  double *P = alloc<double>(N);
  for (long I = 0; I < N; ++I)
    P[I] = rnd();
  return P;
}
static double sum(const double *P, long N) {
  double S = 0;
  for (long I = 0; I < N; ++I)
    S += P[I];
  return S;
}

static volatile double Sink;

// Best time of one call to F, in seconds.
template <class F> static double bestTime(F &&Fn) {
  long Reps = 1;
  double T;
  for (;;) {
    double T0 = now();
    for (long R = 0; R < Reps; ++R)
      Fn();
    T = now() - T0;
    if (T >= 0.03)
      break;
    Reps = T < 0.003 ? Reps * 10 : Reps * 2;
  }
  int Samples = T > 0.5 ? 3 : 9;
  double Best = T;
  for (int S = 0; S < Samples; ++S) {
    double T0 = now();
    for (long R = 0; R < Reps; ++R)
      Fn();
    double D = now() - T0;
    if (D < Best)
      Best = D;
  }
  return Best / (double)Reps;
}

struct Result {
  double Units;    // amount of work in one call
  double Seconds;  // best time of one call
  double Checksum; // result of the first call on fresh data
};

static Result runDaxpy(long N) {
  double *X = randomArray(N), *Y = randomArray(N);
  k_daxpy(N, 0.5, X, Y);
  double C = sum(Y, N);
  double T = bestTime([&] { k_daxpy(N, 1e-9, X, Y); });
  return {(double)N, T, C};
}
static Result runDot(long N) {
  double *X = randomArray(N), *Y = randomArray(N);
  double C = k_dot(N, X, Y);
  double T = bestTime([&] { Sink = k_dot(N, X, Y); });
  return {(double)N, T, C};
}
static Result runNorm(long N) {
  double *X = randomArray(N);
  double C = k_norm(N, X);
  double T = bestTime([&] { Sink = k_norm(N, X); });
  return {(double)N, T, C};
}
static Result runExpsum(long N) {
  double *X = randomArray(N);
  double C = k_expsum(N, X);
  double T = bestTime([&] { Sink = k_expsum(N, X); });
  return {(double)N, T, C};
}
static Result runPrefix(long N) {
  double *X = randomArray(N), *Out = alloc<double>(N);
  k_prefix(N, X, Out);
  double C = sum(Out, N) / (double)N;
  double T = bestTime([&] { k_prefix(N, X, Out); });
  return {(double)N, T, C};
}
static Result runStencil(long N) {
  const long Sweeps = 8;
  double *A = randomArray(N * N), *B = alloc<double>(N * N);
  memcpy(B, A, (size_t)(N * N) * sizeof(double));
  k_stencil(N, N, A, B, Sweeps);
  double C = sum(A, N * N) + 2 * sum(B, N * N);
  double T = bestTime([&] { k_stencil(N, N, A, B, Sweeps); });
  return {(double)(N * N) * 2 * Sweeps, T, C};
}
static Result runDgemm(long N) {
  double *A = randomArray(N * N), *B = randomArray(N * N);
  double *Cm = alloc<double>(N * N);
  k_dgemm(N, A, B, Cm);
  double C = 0;
  for (long I = 0; I < N * N; ++I)
    C += Cm[I] * (double)(I % 7 + 1);
  double T = bestTime([&] { k_dgemm(N, A, B, Cm); });
  return {(double)N * N * N, T, C};
}
static Result runSpmv(long N) {
  // 8 entries per row: a band of 6 around the diagonal and 2 anywhere.
  const long PerRow = 8;
  int *RowPtr = alloc<int>(N + 1), *Col = alloc<int>(N * PerRow);
  double *Val = randomArray(N * PerRow), *X = randomArray(N);
  double *Y = alloc<double>(N);
  for (long I = 0; I < N; ++I) {
    RowPtr[I] = (int)(I * PerRow);
    for (long K = 0; K < 6; ++K)
      Col[I * PerRow + K] = (int)((I + K - 3 + N) % N);
    for (long K = 6; K < PerRow; ++K)
      Col[I * PerRow + K] = (int)(rnd64() % (uint64_t)N);
  }
  RowPtr[N] = (int)(N * PerRow);
  k_spmv(N, RowPtr, Col, Val, X, Y);
  double C = sum(Y, N);
  double T = bestTime([&] { k_spmv(N, RowPtr, Col, Val, X, Y); });
  return {(double)(N * PerRow), T, C};
}
static Result runNbody(long N) {
  double *X = randomArray(N), *Y = randomArray(N), *Z = randomArray(N);
  double *M = randomArray(N);
  double *Ax = alloc<double>(N), *Ay = alloc<double>(N), *Az = alloc<double>(N);
  k_nbody(N, X, Y, Z, M, Ax, Ay, Az);
  double C = 0;
  for (long I = 0; I < N; ++I)
    C += std::fabs(Ax[I]) + 2 * std::fabs(Ay[I]) + 3 * std::fabs(Az[I]);
  double T = bestTime([&] { k_nbody(N, X, Y, Z, M, Ax, Ay, Az); });
  return {(double)N * N, T, C};
}
static Result runIntegrate(long N) {
  double C = k_integrate(0.0, 1.0, N, 2.0);
  double T = bestTime([&] { Sink = k_integrate(0.0, 1.0, N, 2.0); });
  return {(double)N, T, C};
}
static Result runTranspose(long N) {
  double *A = randomArray(N * N), *B = alloc<double>(N * N);
  k_transpose(N, A, B);
  double C = 0;
  for (long I = 0; I < N * N; ++I)
    C += B[I] * (double)(I % 7 + 1);
  double T = bestTime([&] { k_transpose(N, A, B); });
  return {(double)N * N, T, C};
}

struct Kernel {
  const char *Name;
  bool Present;
  long Small, Large;
  Result (*Run)(long);
};

int main(int Argc, char **Argv) {
  // "Small" fits in a 32 KiB L1; "large" exceeds a 16 MiB L3 where the
  // algorithm allows it (n-body and integrate are compute-bound).
  const Kernel Kernels[] = {
      {"daxpy", k_daxpy != nullptr, 1000, 8000000, runDaxpy},
      {"dot", k_dot != nullptr, 1000, 8000000, runDot},
      {"norm", k_norm != nullptr, 2000, 16000000, runNorm},
      {"expsum", k_expsum != nullptr, 2000, 16000000, runExpsum},
      {"prefix", k_prefix != nullptr, 1000, 8000000, runPrefix},
      {"stencil", k_stencil != nullptr, 40, 2000, runStencil},
      {"dgemm", k_dgemm != nullptr, 32, 1000, runDgemm},
      {"spmv", k_spmv != nullptr, 200, 2000000, runSpmv},
      {"nbody", k_nbody != nullptr, 256, 4096, runNbody},
      {"integrate", k_integrate != nullptr, 1000, 10000000, runIntegrate},
      {"transpose", k_transpose != nullptr, 40, 4000, runTranspose},
  };
  if (Argc != 3) {
    fprintf(stderr, "usage: %s <kernel> <small|large>\n", Argv[0]);
    return 2;
  }
  bool Large = strcmp(Argv[2], "large") == 0;
  for (const Kernel &K : Kernels) {
    if (strcmp(K.Name, Argv[1]) != 0)
      continue;
    if (!K.Present)
      return 3; // not provided by this variant
    seed(42);
    long N = Large ? K.Large : K.Small;
    Result R = K.Run(N);
    printf("%s %s %ld %.6f %.17g\n", K.Name, Argv[2], N,
           R.Seconds / R.Units * 1e9, R.Checksum);
    return 0;
  }
  fprintf(stderr, "unknown kernel %s\n", Argv[1]);
  return 2;
}
