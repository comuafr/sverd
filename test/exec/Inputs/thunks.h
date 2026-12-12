/* Structs by value in both directions, of several sizes and classes. */
struct small { int a; int b; };            /* in one register */
struct mixed { double x; int n; };         /* one SSE, one integer */
struct wide { double v[4]; long tag; };    /* in memory */
struct nested { struct small s; float f; };

struct small small_swap(struct small s);
double mixed_sum(struct mixed m, int k);
struct wide wide_scale(struct wide w, double by);
struct nested nested_make(int a, int b, float f);
long all_three(struct small s, struct mixed m, struct wide w);
void small_store(struct small s, struct small *out);
