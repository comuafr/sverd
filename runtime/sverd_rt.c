/* Sverd runtime: what compiled programs call for a panic (plan §3.12, §7).
 * Linked into every executable by sverdc. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif

/* `-fcore-dump`: the module of `main` defines this variable as 1. */
__attribute__((weak)) int sverd_core_dump = 0;

/* A panic has said what is wrong and where: the process stops by `abort`,
 * without a core dump unless `-fcore-dump` asks for one: on a machine that
 * hands them to a crash reporter, a dump takes seconds per panic. */
static _Noreturn void die(void) {
  fflush(stderr);
#ifdef __linux__
  if (!sverd_core_dump)
    prctl(PR_SET_DUMPABLE, 0);
#endif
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
static void *array_alloc(const int64_t *extents, int64_t rank,
                         int64_t elem_size, const char *file, int64_t line,
                         int64_t col, int64_t *used) {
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
  *used = bytes;
  memset((char *)p + bytes, 0, (size_t)(rounded - bytes));
  return p;
}

/* `extents` is only read and its address is not kept: CodeGen declares it
 * `readonly captures(none)`. */
void *sverd_array_alloc(const int64_t *extents, int64_t rank,
                        int64_t elem_size, const char *file, int64_t line,
                        int64_t col) {
  int64_t bytes;
  void *p = array_alloc(extents, rank, elem_size, file, line, col, &bytes);
  memset(p, 0, (size_t)bytes);
  return p;
}

/* Elements of the copy of an array (`clone`, plan §3.5): those at `src`,
 * which has these extents. `extents` and `src` are only read and their
 * addresses are not kept, as CodeGen declares. */
void *sverd_array_clone(const int64_t *extents, int64_t rank,
                        int64_t elem_size, const void *src, const char *file,
                        int64_t line, int64_t col) {
  int64_t bytes;
  void *p = array_alloc(extents, rank, elem_size, file, line, col, &bytes);
  memcpy(p, src, (size_t)bytes);
  return p;
}

void sverd_array_free(void *data) { free(data); }

/* Debug check of the bounds of a sub-view against the extent. */
_Noreturn void sverd_panic_range(int64_t lo, int64_t hi, int64_t extent,
                                 const char *file, int64_t line, int64_t col) {
  fflush(stdout);
  fprintf(stderr,
          "%s:%lld:%lld: panic: range %lld..%lld is out of bounds for extent "
          "%lld\n",
          file, (long long)line, (long long)col, (long long)lo, (long long)hi,
          (long long)extent);
  die();
}

/* `-fcheck-alias` on two views of rank 1 (plan §3.4): whether the elements
 * a + k*sa (k < na) and b + m*sb (m < nb) have one in common. Addresses in
 * bytes, strides in elements of `size` bytes, positive. The test is exact:
 * interleaved views that share no element do not overlap. */
int sverd_views_overlap(intptr_t a, int64_t sa, int64_t na, intptr_t b,
                        int64_t sb, int64_t nb, int64_t size) {
  if (na <= 0 || nb <= 0 || size <= 0 || sa < 0 || sb < 0)
    return 0;
  /* Elements that are not on a common grid can only overlap in part; that
   * takes pointer casts, and is not reported. */
  if ((b - a) % size != 0)
    return 0;
  __int128 d = (b - a) / size;
  if (sa == 0 || na == 1) {
    sa = 1;
    na = 1;
  }
  if (sb == 0 || nb == 1) {
    sb = 1;
    nb = 1;
  }
  /* Solve k*sa - m*sb = d. */
  int64_t g = sa, h = sb;
  while (h) {
    int64_t t = g % h;
    g = h;
    h = t;
  }
  if (d % g != 0)
    return 0;
  __int128 p = sa / g, q = sb / g, e = d / g;
  /* k = k0 (mod q), with k0 = e * p^-1 (mod q). */
  __int128 inv = 0, r0 = q, r1 = p % q, t0 = 0, t1 = 1;
  while (r1) {
    __int128 quo = r0 / r1, r2 = r0 - quo * r1, t2 = t0 - quo * t1;
    r0 = r1;
    r1 = r2;
    t0 = t1;
    t1 = t2;
  }
  inv = ((t0 % q) + q) % q;
  __int128 k0 = ((((e % q) + q) % q) * inv) % q;
  /* The smallest such k for which m = (k*p - e) / q is not negative. */
  __int128 least = e > 0 ? (e + p - 1) / p : 0;
  if (k0 < least)
    k0 += ((least - k0 + q - 1) / q) * q;
  return k0 < na && (k0 * p - e) / q < nb;
}

/* The memory of the containers of the library (`List`, `String`; plan §9,
 * M5b). One block of `count` values of `size` bytes, never null: a list
 * of values without size still has an address. */
void *sverd_mem_realloc(void *p, int64_t count, int64_t size) {
  int64_t bytes;
  if (count < 0 || size < 0 || __builtin_mul_overflow(count, size, &bytes))
    sverd_panic("the size of a list overflows", "<runtime>", 0, 0);
  void *q = realloc(p, bytes ? (size_t)bytes : 1);
  if (!q)
    sverd_panic("out of memory while growing a list", "<runtime>", 0, 0);
  return q;
}

void sverd_mem_free(void *p) { free(p); }

/* `count` values moved within a block, the two ranges may overlap. */
void sverd_mem_move(void *dst, const void *src, int64_t count, int64_t size) {
  if (count > 0 && size > 0)
    memmove(dst, src, (size_t)count * (size_t)size);
}
