/* Sverd runtime: what compiled programs call for a panic (plan §3.12, §7).
 * Linked into every executable by sverdc. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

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
