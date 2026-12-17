/* A library that calls the program back from a thread of its own. */
#include <pthread.h>
#include <stdint.h>
typedef void (*on_value)(int64_t n, double x, void *user);
static on_value Call;
static void *User;
static pthread_t Thread;
static void *run(void *p) {
  for (int64_t i = 0; i < 1000; ++i)
    Call(i, 0.5 * i, User);
  Call(-1, 0, User);
  return p;
}
void feed_start(on_value call, void *user) {
  Call = call;
  User = user;
  pthread_create(&Thread, 0, run, 0);
}
void feed_join(void) { pthread_join(Thread, 0); }
