/* A header of the tests of `import c`: what is mapped, and what is not. */
#ifndef CIMP_H
#define CIMP_H
#include <stddef.h>

#define CIMP_COUNT 4
#define CIMP_MASK 0xFFu
#define CIMP_BIG 5000000000L
#define CIMP_SCALE (-2.5)
#define CIMP_HALF 0.5f
#define CIMP_TWICE(x) ((x) * 2)
#define CIMP_NAME "cimp"

enum cimp_color { CIMP_RED, CIMP_GREEN = 5, CIMP_BLUE };
typedef enum { CIMP_OFF = -1, CIMP_ON = 1, CIMP_DEFAULT = 1 } cimp_switch;
enum { CIMP_ANON_A = 7, CIMP_ANON_B };
enum cimp_color cimp_unused_color(enum cimp_color c, cimp_switch s);

struct cimp_point {
  double x, y;
  int tag;
  unsigned char rgb[3];
};

typedef struct {
  struct cimp_point *first;
  size_t count;
} cimp_span;

typedef int (*cimp_compare)(const void *, const void *);

/* From the C library. */
double hypot(double x, double y);
size_t strlen(const char *s);
void qsort(void *base, size_t n, size_t size, cimp_compare cmp);
int printf(const char *format, ...);
int abs(int x);
void *memset(void *s, int c, size_t n);

/* Structs by value, through thunks: from the C library, and never defined. */
typedef struct { int quot; int rem; } div_t;
typedef struct { long quot; long rem; } ldiv_t;
div_t div(int numer, int denom);
ldiv_t ldiv(long numer, long denom);
struct cimp_point cimp_origin(void);
double cimp_norm(struct cimp_point p);

/* Not expressed yet. */
union cimp_either { int i; float f; };
struct cimp_bits { unsigned a : 3; unsigned b : 5; };
typedef struct { void (*run)(void); } cimp_hooks;
cimp_hooks cimp_get_hooks(void);
long double cimp_wide(long double x);
int cimp_either_tag(union cimp_either *e);
int match(int x);

#endif
