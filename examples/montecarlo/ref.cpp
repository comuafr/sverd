// Référence C++ de l'exemple montecarlo : voir README.md.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "npy.h"

namespace {

class Rng {
public:
  explicit Rng(std::uint64_t seed) {
    for (auto &x : s)
      x = splitmix(seed);
  }
  std::uint64_t next() {
    const std::uint64_t result = rotl(s[1] * 5, 7) * 9;
    const std::uint64_t t = s[1] << 17;
    s[2] ^= s[0];
    s[3] ^= s[1];
    s[1] ^= s[2];
    s[0] ^= s[3];
    s[2] ^= t;
    s[3] = rotl(s[3], 45);
    return result;
  }
  double uniform() {
    return (static_cast<double>(next() >> 11) + 0.5) * (1.0 / 9007199254740992.0);
  }
  double normal() {
    const double u1 = uniform();
    const double u2 = uniform();
    return std::sqrt(-2.0 * std::log(u1)) * std::cos(6.283185307179586 * u2);
  }

private:
  static std::uint64_t rotl(std::uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }
  static std::uint64_t splitmix(std::uint64_t &state) {
    std::uint64_t z = (state += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  std::array<std::uint64_t, 4> s;
};

constexpr double S0 = 100.0, Strike = 100.0, Rate = 0.05, Sigma = 0.2, Maturity = 1.0;
constexpr int Steps = 16;

double payoff(Rng &r) {
  const double dt = Maturity / Steps;
  const double drift = (Rate - 0.5 * Sigma * Sigma) * dt;
  const double vol = Sigma * std::sqrt(dt);
  double s = S0, sum = 0.0;
  for (int k = 0; k < Steps; ++k) {
    s = s * std::exp(drift + vol * r.normal());
    sum = sum + s;
  }
  return std::exp(-Rate * Maturity) * std::max(sum / Steps - Strike, 0.0);
}

} // namespace

int main(int argc, char **argv) {
  const std::string prefix = argc > 1 ? argv[1] : "cpp";
  const long paths = argc > 2 ? std::atol(argv[2]) : 20000;
  Rng g(42);
  std::vector<std::uint64_t> draws(16);
  for (auto &d : draws)
    d = g.next();

  Rng r(2026);
  double total = 0.0, squares = 0.0;
  for (long p = 0; p < paths; ++p) {
    const double x = payoff(r);
    total = total + x;
    squares = squares + x * x;
  }
  const double n = static_cast<double>(paths);
  const double price = total / n;
  const double err = std::sqrt((squares / n - price * price) / (n - 1.0));
  const std::array<double, 3> result = {price, err, n};
  const long three[] = {3}, sixteen[] = {16};
  npy_write((prefix + "_result.npy").c_str(), "<f8", 1, three, 8, result.data());
  npy_write((prefix + "_draws.npy").c_str(), "<u8", 1, sixteen, 8, draws.data());
  return 0;
}
