/* TCP (plan §9, M5c, D103): the module `net` is over these functions. POSIX
 * only.
 *
 * A socket never blocks in the system: what waits is `sverd_io_poll`, which
 * knows the time limit of the caller and whether its thread is stopped. The
 * one exception is the resolution of a name, which the C library does as it
 * wants. A failure is the negated code of the error. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifndef _WIN32
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

int32_t sverd_io_poll(int32_t fd, int32_t writing, int64_t ms);
enum { SV_EHOST = 100003 }; /* sverd_io.c */

static void prepare(int fd) {
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
  fcntl(fd, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
  int one = 1;
  setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
}

static void no_delay(int fd) {
  int one = 1;
  setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
}

static int64_t now_ms(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static int find(const char *host, int64_t len, int64_t port, int flags,
                struct addrinfo **out) {
  char name[256], service[8];
  if (len < 0 || len > 255 || memchr(host, 0, (size_t)len) || port < 0 ||
      port > 65535)
    return -EINVAL;
  memcpy(name, host, (size_t)len);
  name[len] = 0;
  snprintf(service, sizeof service, "%d", (int)port);
  struct addrinfo want;
  memset(&want, 0, sizeof want);
  want.ai_socktype = SOCK_STREAM;
  want.ai_flags = flags | AI_NUMERICSERV;
  return getaddrinfo(len ? name : 0, service, &want, out) ? -SV_EHOST : 0;
}

/* A connection to `host`, each of its addresses being tried, within `ms`
 * milliseconds when that is not negative. */
int32_t sverd_net_connect(const char *host, int64_t len, int64_t port,
                          int64_t ms) {
  struct addrinfo *all;
  int err = len == 0 ? -EINVAL : find(host, len, port, 0, &all);
  if (err)
    return err;
  int64_t end = now_ms() + ms;
  err = -SV_EHOST;
  for (struct addrinfo *a = all; a; a = a->ai_next) {
    int fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
    if (fd < 0) {
      err = -errno;
      continue;
    }
    prepare(fd);
    err = 0;
    if (connect(fd, a->ai_addr, a->ai_addrlen)) {
      err = -errno;
      if (err == -EINPROGRESS || err == -EINTR) {
        int64_t left = ms < 0 ? -1 : end - now_ms();
        err = sverd_io_poll(fd, 1, ms >= 0 && left < 0 ? 0 : left);
        if (!err) {
          int e = 0;
          socklen_t size = sizeof e;
          getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &size);
          err = -e;
        }
      }
    }
    if (!err) {
      no_delay(fd);
      freeaddrinfo(all);
      return fd;
    }
    close(fd);
    if (err == -ECANCELED || err == -ETIMEDOUT)
      break;
  }
  freeaddrinfo(all);
  return err;
}

/* A socket that listens at `host`, every address of the machine when its
 * name is empty; a port the system chooses for 0. */
int32_t sverd_net_listen(const char *host, int64_t len, int64_t port) {
  struct addrinfo *all;
  int err = find(host, len, port, AI_PASSIVE, &all);
  if (err)
    return err;
  err = -SV_EHOST;
  for (struct addrinfo *a = all; a; a = a->ai_next) {
    int fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
    if (fd < 0) {
      err = -errno;
      continue;
    }
    prepare(fd);
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (!bind(fd, a->ai_addr, a->ai_addrlen) && !listen(fd, 128)) {
      freeaddrinfo(all);
      return fd;
    }
    err = -errno;
    close(fd);
  }
  freeaddrinfo(all);
  return err;
}

int32_t sverd_net_port(int32_t fd) {
  struct sockaddr_storage a;
  socklen_t size = sizeof a;
  if (getsockname(fd, (struct sockaddr *)&a, &size))
    return -errno;
  return ntohs(a.ss_family == AF_INET6 ? ((struct sockaddr_in6 *)&a)->sin6_port
                                       : ((struct sockaddr_in *)&a)->sin_port);
}

int32_t sverd_net_accept(int32_t fd, int64_t ms) {
  for (;;) {
    int c = accept(fd, 0, 0);
    if (c >= 0) {
      prepare(c);
      no_delay(c);
      return c;
    }
    if (errno == EINTR || errno == ECONNABORTED)
      continue;
    if (errno != EAGAIN && errno != EWOULDBLOCK)
      return -errno;
    int32_t err = sverd_io_poll(fd, 0, ms);
    if (err)
      return err;
  }
}

/* At most `n` bytes into `buf`, after waiting at most `ms` milliseconds for
 * the first: the number read, 0 when the other side has finished. */
int64_t sverd_net_read(int32_t fd, void *buf, int64_t n, int64_t ms) {
  if (n < 0)
    return -EINVAL;
  for (;;) {
    ssize_t r = recv(fd, buf, (size_t)n, 0);
    if (r >= 0)
      return r;
    if (errno == EINTR)
      continue;
    if (errno != EAGAIN && errno != EWOULDBLOCK)
      return -errno;
    int32_t err = sverd_io_poll(fd, 0, ms);
    if (err)
      return err;
  }
}

/* At most `n` bytes of `buf`, after waiting at most `ms` milliseconds for
 * room: the number written. */
int64_t sverd_net_write(int32_t fd, const void *buf, int64_t n, int64_t ms) {
  if (n < 0)
    return -EINVAL;
  for (;;) {
    ssize_t r = send(fd, buf, (size_t)n, MSG_NOSIGNAL);
    if (r >= 0)
      return r;
    if (errno == EINTR)
      continue;
    if (errno != EAGAIN && errno != EWOULDBLOCK)
      return -errno;
    int32_t err = sverd_io_poll(fd, 1, ms);
    if (err)
      return err;
  }
}

/* Nothing more will be written; the other side reads its end. */
int32_t sverd_net_finish(int32_t fd) {
  return shutdown(fd, SHUT_WR) ? -errno : 0;
}

/* The same connection under another descriptor. */
int32_t sverd_net_share(int32_t fd) {
  int r = fcntl(fd, F_DUPFD_CLOEXEC, 3);
  return r < 0 ? -errno : r;
}

void sverd_net_close(int32_t fd) { close(fd); }
#endif
