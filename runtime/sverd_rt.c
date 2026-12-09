/* Sverd runtime: what compiled programs call for a panic (plan §3.12, §7).
 * Linked into every executable by sverdc. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static _Noreturn void die(void) {
  fflush(stderr);
  abort();
}

/* `panic(msg)`, a failed `assert`, and the debug checks other than bounds. */
_Noreturn void sverd_panic(const char *msg, const char *file, int64_t line,
                           int64_t col) {
  fflush(stdout);
  fprintf(stderr, "%s:%lld:%lld: panic: %s\n", file, (long long)line,
          (long long)col, msg);
  die();
}

/* Debug check of an index against the extent of its dimension. */
_Noreturn void sverd_panic_bounds(int64_t index, int64_t extent,
                                  const char *file, int64_t line, int64_t col) {
  fflush(stdout);
  fprintf(stderr,
          "%s:%lld:%lld: panic: index %lld is out of bounds for extent %lld\n",
          file, (long long)line, (long long)col, (long long)index,
          (long long)extent);
  die();
}

/* Elements of an `Array<T, R>` (plan §3.6): `rank` extents, `elem_size`
 * bytes each, aligned on 64 bytes and zeroed. A negative extent, a size that
 * does not fit or a failed allocation is a panic. Never returns null. */
void *sverd_array_alloc(const int64_t *extents, int64_t rank,
                        int64_t elem_size, const char *file, int64_t line,
                        int64_t col) {
  int64_t bytes = elem_size;
  for (int64_t d = 0; d < rank; ++d) {
    if (extents[d] < 0) {
      fflush(stdout);
      fprintf(stderr, "%s:%lld:%lld: panic: extent %lld of an array is negative\n",
              file, (long long)line, (long long)col, (long long)extents[d]);
      die();
    }
    if (__builtin_mul_overflow(bytes, extents[d], &bytes))
      sverd_panic("the size of an array overflows", file, line, col);
  }
  /* aligned_alloc wants a multiple of the alignment, and at least one block
   * keeps the pointer non-null for an empty array. */
  int64_t rounded;
  if (__builtin_add_overflow(bytes, 63, &rounded))
    sverd_panic("the size of an array overflows", file, line, col);
  rounded &= ~(int64_t)63;
  if (rounded == 0)
    rounded = 64;
  void *p = aligned_alloc(64, (size_t)rounded);
  if (!p)
    sverd_panic("out of memory while allocating an array", file, line, col);
  memset(p, 0, (size_t)rounded);
  return p;
}

void sverd_array_free(void *data) { free(data); }
