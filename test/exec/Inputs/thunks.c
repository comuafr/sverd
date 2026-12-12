#include "thunks.h"
struct small small_swap(struct small s) { struct small r = {s.b, s.a}; return r; }
double mixed_sum(struct mixed m, int k) { return m.x + m.n + k; }
struct wide wide_scale(struct wide w, double by) {
  for (int i = 0; i < 4; ++i) w.v[i] *= by;
  w.tag += 1;
  return w;
}
struct nested nested_make(int a, int b, float f) { struct nested r = {{a, b}, f}; return r; }
long all_three(struct small s, struct mixed m, struct wide w) {
  return s.a + s.b + (long)m.x + m.n + (long)w.v[3] + w.tag;
}
void small_store(struct small s, struct small *out) { *out = s; }
