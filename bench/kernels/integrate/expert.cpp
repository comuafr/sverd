template <class F>
static inline __attribute__((always_inline)) double integrate(F f, double a,
                                                              double b, long n) {
  double h = (b - a) / static_cast<double>(n);
  double s = 0.0;
#pragma omp simd reduction(+ : s)
  for (long i = 0; i < n; ++i)
    s += f(a + (static_cast<double>(i) + 0.5) * h) * h;
  return s;
}

extern "C" __attribute__((const)) double k_integrate(double a, double b, long n,
                                                     double k) {
  return integrate([k](double x) { return k * x * x; }, a, b, n);
}
