/* The threads of the streams (plan §9, M5c, D103): the language has none. A
 * worker runs one function of the library; a channel is a bounded queue
 * between two threads. `std/io.sverd` and `std/io/channel.sverd` are over
 * these functions.
 *
 * What each promises:
 *  - a worker is stopped and waited for by the thread that started it, once;
 *  - a slot of a channel belongs to the thread that asked for it until it
 *    says it is done (`commit`, `pop`): the lock is held in between. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>

#ifndef _WIN32
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <unistd.h>

void sverd_io_set_wake(int32_t fd);

/* A pipe that the commands started by the program do not have. */
int sverd_pipe(int p[2]) {
#ifdef __linux__
  return pipe2(p, O_CLOEXEC);
#else
  if (pipe(p))
    return -1;
  fcntl(p[0], F_SETFD, FD_CLOEXEC);
  fcntl(p[1], F_SETFD, FD_CLOEXEC);
  return 0;
#endif
}

struct worker {
  pthread_t thread;
  int wake[2];
  void (*body)(void *);
  void *arg;
};

static void *run(void *p) {
  struct worker *w = p;
  sverd_io_set_wake(w->wake[0]);
  w->body(w->arg);
  return 0;
}

/* A thread that runs `body(arg)`, or null with the error in `*err`: then
 * `arg` was not used. */
void *sverd_worker_start(void (*body)(void *), void *arg, int32_t *err) {
  struct worker *w = malloc(sizeof *w);
  if (!w) {
    *err = ENOMEM;
    return 0;
  }
  if (sverd_pipe(w->wake)) {
    *err = errno;
    free(w);
    return 0;
  }
  w->body = body;
  w->arg = arg;
  /* The signals of the program are for its own thread. */
  sigset_t all, old;
  sigfillset(&all);
  pthread_sigmask(SIG_SETMASK, &all, &old);
  int r = pthread_create(&w->thread, 0, run, w);
  pthread_sigmask(SIG_SETMASK, &old, 0);
  if (r) {
    *err = r;
    close(w->wake[0]);
    close(w->wake[1]);
    free(w);
    return 0;
  }
  *err = 0;
  return w;
}

/* Wakes the worker if it waits, and returns once it has ended. */
void sverd_worker_stop(void *p) {
  struct worker *w = p;
  char one = 1;
  while (write(w->wake[1], &one, 1) < 0 && errno == EINTR)
    ;
  pthread_join(w->thread, 0);
  close(w->wake[0]);
  close(w->wake[1]);
  free(w);
}

struct channel {
  pthread_mutex_t lock;
  pthread_cond_t some, room;
  int64_t capacity, size, first, count, holders;
  int closed;
  _Alignas(64) char slots[];
};

/* A channel of `capacity` values of `size` bytes, with one holder; null
 * when the memory lacks. */
void *sverd_channel_new(int64_t capacity, int64_t size) {
  int64_t bytes;
  if (capacity < 1)
    capacity = 1;
  size = (size + 15) & ~(int64_t)15;
  if (__builtin_mul_overflow(capacity, size, &bytes) ||
      __builtin_add_overflow(bytes, (int64_t)sizeof(struct channel) + 63,
                             &bytes))
    return 0;
  struct channel *c = aligned_alloc(64, (size_t)(bytes & ~(int64_t)63));
  if (!c)
    return 0;
  pthread_mutex_init(&c->lock, 0);
  pthread_cond_init(&c->some, 0);
  pthread_cond_init(&c->room, 0);
  c->capacity = capacity;
  c->size = size;
  c->first = c->count = 0;
  c->holders = 1;
  c->closed = 0;
  return c;
}

void sverd_channel_hold(void *p) {
  struct channel *c = p;
  pthread_mutex_lock(&c->lock);
  ++c->holders;
  pthread_mutex_unlock(&c->lock);
}

/* One holder less: whether it was the last, which empties the channel and
 * frees it. */
int32_t sverd_channel_leave(void *p) {
  struct channel *c = p;
  pthread_mutex_lock(&c->lock);
  int last = --c->holders == 0;
  pthread_mutex_unlock(&c->lock);
  return last;
}

void sverd_channel_free(void *p) {
  struct channel *c = p;
  pthread_cond_destroy(&c->some);
  pthread_cond_destroy(&c->room);
  pthread_mutex_destroy(&c->lock);
  free(c);
}

/* Nothing more is sent; what is in the channel can still be received. */
void sverd_channel_close(void *p) {
  struct channel *c = p;
  pthread_mutex_lock(&c->lock);
  c->closed = 1;
  pthread_cond_broadcast(&c->some);
  pthread_cond_broadcast(&c->room);
  pthread_mutex_unlock(&c->lock);
}

/* The slot of the next value sent, once there is room; null when the channel
 * is closed, or full if `wait` is 0. The lock is held until `commit`. */
void *sverd_channel_reserve(void *p, int32_t wait) {
  struct channel *c = p;
  pthread_mutex_lock(&c->lock);
  while (wait && !c->closed && c->count == c->capacity)
    pthread_cond_wait(&c->room, &c->lock);
  if (c->closed || c->count == c->capacity) {
    pthread_mutex_unlock(&c->lock);
    return 0;
  }
  return c->slots + (c->first + c->count) % c->capacity * c->size;
}

void sverd_channel_commit(void *p) {
  struct channel *c = p;
  ++c->count;
  pthread_cond_signal(&c->some);
  pthread_mutex_unlock(&c->lock);
}

/* The slot of the oldest value, once there is one; null when the channel is
 * empty and closed, or just empty if `wait` is 0. The lock is held until
 * `pop`. */
void *sverd_channel_front(void *p, int32_t wait) {
  struct channel *c = p;
  pthread_mutex_lock(&c->lock);
  while (wait && !c->closed && c->count == 0)
    pthread_cond_wait(&c->some, &c->lock);
  if (c->count == 0) {
    pthread_mutex_unlock(&c->lock);
    return 0;
  }
  return c->slots + c->first * c->size;
}

void sverd_channel_pop(void *p) {
  struct channel *c = p;
  c->first = (c->first + 1) % c->capacity;
  --c->count;
  pthread_cond_signal(&c->room);
  pthread_mutex_unlock(&c->lock);
}
#endif
