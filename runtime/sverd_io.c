/* The system calls of the IO library (plan §9, M5b, D85). The modules `io`
 * and `io::raw` are written in Sverd over these functions, the only ones
 * that know the system: POSIX, or Windows through the C runtime.
 *
 * What each promises, so that the Sverd side has no undefined behavior:
 *  - a path is given with its length and copied with its zero; one that
 *    holds a zero byte is an error, not a shorter path;
 *  - a failure is returned as the negated code of the error, never left in
 *    `errno`;
 *  - a call interrupted by a signal is made again;
 *  - a count is never larger than what was asked. */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define sv_open _open
#define sv_read _read
#define sv_write _write
#define sv_close _close
#define sv_lseek _lseeki64
#define sv_fsync _commit
#define sv_mkdir(p) _mkdir(p)
#define sv_rmdir _rmdir
#define sv_unlink _unlink
#define sv_stat _stat64
typedef struct _stat64 sv_stat_t;
#define SV_BINARY _O_BINARY
#define SV_ISDIR(m) (((m)&_S_IFMT) == _S_IFDIR)
#define SV_ISREG(m) (((m)&_S_IFMT) == _S_IFREG)
#else
#include <dirent.h>
#include <poll.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#define sv_open open
#define sv_read read
#define sv_write write
#define sv_close close
#define sv_lseek lseek
#define sv_fsync fsync
#define sv_mkdir(p) mkdir(p, 0777)
#define sv_rmdir rmdir
#define sv_unlink unlink
#define sv_stat stat
typedef struct stat sv_stat_t;
#define SV_BINARY 0
#define SV_ISDIR(m) S_ISDIR(m)
#define SV_ISREG(m) S_ISREG(m)
#endif

/* Codes of errors that the system does not have. */
enum { SV_EBADPATH = 100001, SV_EBADFLAGS = 100002, SV_EHOST = 100003 };

/* The kinds of `IoErrorKind`, in the order of the prelude. */
enum {
  K_NOT_FOUND,
  K_PERMISSION_DENIED,
  K_ALREADY_EXISTS,
  K_INVALID_INPUT,
  K_INVALID_PATH,
  K_IS_DIRECTORY,
  K_NOT_DIRECTORY,
  K_NOT_EMPTY,
  K_UNEXPECTED_EOF,
  K_INVALID_DATA,
  K_TIMED_OUT,
  K_CONNECTION_REFUSED,
  K_CONNECTION_LOST,
  K_UNREACHABLE,
  K_CANCELLED,
  K_COMMAND_FAILED,
  K_OTHER
};

int32_t sverd_io_error_kind(int32_t code) {
  switch (code) {
  case ENOENT:
    return K_NOT_FOUND;
  case EACCES:
  case EPERM:
#ifdef EROFS
  case EROFS:
#endif
    return K_PERMISSION_DENIED;
  case EEXIST:
    return K_ALREADY_EXISTS;
  case EINVAL:
  case EBADF:
  case SV_EBADFLAGS:
    return K_INVALID_INPUT;
  case SV_EBADPATH:
  case ENAMETOOLONG:
    return K_INVALID_PATH;
  case EISDIR:
    return K_IS_DIRECTORY;
  case ENOTDIR:
    return K_NOT_DIRECTORY;
  case ENOTEMPTY:
    return K_NOT_EMPTY;
  case ETIMEDOUT:
    return K_TIMED_OUT;
  case ECONNREFUSED:
    return K_CONNECTION_REFUSED;
  case ECONNRESET:
  case ECONNABORTED:
  case EPIPE:
    return K_CONNECTION_LOST;
  case ENETUNREACH:
  case EHOSTUNREACH:
  case EADDRNOTAVAIL:
  case SV_EHOST:
    return K_UNREACHABLE;
  case ECANCELED:
    return K_CANCELLED;
  default:
    return K_OTHER;
  }
}

/* What the system says of the error `code`, in at most `cap` bytes: the
 * number written. */
int64_t sverd_io_error_text(int32_t code, char *buf, int64_t cap) {
  const char *text = code == SV_EBADPATH    ? "the path holds a zero byte"
                     : code == SV_EBADFLAGS ? "invalid flags"
                     : code == SV_EHOST     ? "unknown host"
                                            : strerror(code);
  int64_t n = (int64_t)strlen(text);
  if (n > cap)
    n = cap;
  if (n > 0)
    memcpy(buf, text, (size_t)n);
  return n;
}

/* A copy of the path with its zero, or null with the error in `*err`. */
static char *path_of(const char *p, int64_t len, int *err) {
  if (len < 0 || (len > 0 && memchr(p, 0, (size_t)len))) {
    *err = SV_EBADPATH;
    return 0;
  }
  char *copy = malloc((size_t)len + 1);
  if (!copy) {
    *err = ENOMEM;
    return 0;
  }
  if (len > 0)
    memcpy(copy, p, (size_t)len);
  copy[len] = 0;
  return copy;
}

/* The flags of `io::raw`: READ 1, WRITE 2, CREATE 4, TRUNCATE 8, APPEND
 * 16, EXCLUSIVE 32. Returns the descriptor, or the negated error. */
int32_t sverd_io_open(const char *path, int64_t len, int32_t flags) {
  int mode;
  if ((flags & ~63) || !(flags & 3))
    return -SV_EBADFLAGS;
  mode = (flags & 3) == 3 ? O_RDWR : (flags & 2) ? O_WRONLY : O_RDONLY;
  if (flags & 4)
    mode |= O_CREAT;
  if (flags & 8)
    mode |= O_TRUNC;
  if (flags & 16)
    mode |= O_APPEND;
  if (flags & 32)
    mode |= O_EXCL;
  mode |= SV_BINARY;
#ifdef O_CLOEXEC
  mode |= O_CLOEXEC;
#endif
  int err = 0;
  char *p = path_of(path, len, &err);
  if (!p)
    return -err;
  int fd;
  do
    fd = sv_open(p, mode, 0666);
  while (fd < 0 && errno == EINTR);
  err = errno;
  free(p);
  return fd < 0 ? -err : fd;
}

/* The thread of a stream that is abandoned is waiting in some call: a byte
 * written to the pipe whose other end this variable holds stops the wait, and
 * every one after it, with ECANCELED. -1 in a thread nobody stops. */
#ifndef _WIN32
static _Thread_local int wake_fd = -1;
void sverd_io_set_wake(int32_t fd) { wake_fd = fd; }

/* Waits until `fd` has something to read (or room, if `writing`), at most
 * `ms` milliseconds when that is not negative: 0, or the negated error. */
int32_t sverd_io_poll(int32_t fd, int32_t writing, int64_t ms) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  int64_t end = now.tv_sec * 1000 + now.tv_nsec / 1000000 + ms;
  for (;;) {
    struct pollfd p[2] = {{fd, writing ? POLLOUT : POLLIN, 0},
                          {wake_fd, POLLIN, 0}};
    int64_t left = -1;
    if (ms >= 0) {
      clock_gettime(CLOCK_MONOTONIC, &now);
      left = end - (now.tv_sec * 1000 + now.tv_nsec / 1000000);
      if (left < 0)
        left = 0;
      if (left > 0x3fffffff)
        left = 0x3fffffff;
    }
    int r = poll(p, wake_fd < 0 ? 1 : 2, (int)left);
    if (r < 0 && errno != EINTR)
      return -errno;
    if (r > 0)
      return wake_fd >= 0 && p[1].revents ? -ECANCELED : 0;
    if (r == 0 && left < 0x3fffffff)
      return -ETIMEDOUT;
  }
}

/* The same before a call that waits by itself: nothing to do unless it must
 * end sooner. */
int32_t sverd_io_wait(int32_t fd, int32_t writing, int64_t ms) {
  return wake_fd < 0 && ms < 0 ? 0 : sverd_io_poll(fd, writing, ms);
}
#else
int32_t sverd_io_wait(int32_t fd, int32_t writing, int64_t ms) { return 0; }
#endif

/* At most `n` bytes into `buf`: the number read, 0 at the end of the
 * file, or the negated error. */
int64_t sverd_io_read(int32_t fd, void *buf, int64_t n) {
  if (n < 0)
    return -EINVAL;
  if (n > 0x40000000)
    n = 0x40000000;
  int32_t stopped = sverd_io_wait(fd, 0, -1);
  if (stopped)
    return stopped;
  for (;;) {
    int64_t r = (int64_t)sv_read(fd, buf, (unsigned)n);
    if (r >= 0)
      return r;
    if (errno != EINTR)
      return -errno;
  }
}

#ifndef _WIN32
/* A write to a pipe or a connection that nobody reads is an error for the
 * program, not a signal that ends it: the signal is held during the call, and
 * taken back when the call raised it. */
static int64_t write_quietly(int32_t fd, const void *buf, size_t n) {
  sigset_t pipes, old, pending;
  sigemptyset(&pipes);
  sigaddset(&pipes, SIGPIPE);
  sigpending(&pending);
  int before = sigismember(&pending, SIGPIPE);
  pthread_sigmask(SIG_BLOCK, &pipes, &old);
  int64_t r = (int64_t)write(fd, buf, n);
  int err = errno;
  if (r < 0 && err == EPIPE && !before) {
    int got;
    sigpending(&pending);
    if (sigismember(&pending, SIGPIPE))
      sigwait(&pipes, &got);
  }
  pthread_sigmask(SIG_SETMASK, &old, 0);
  errno = err;
  return r;
}
#else
#define write_quietly(fd, buf, n) ((int64_t)sv_write(fd, buf, (unsigned)(n)))
#endif

/* At most `n` bytes of `buf`: the number written, or the negated error.
 * What `print` left in the buffer of the stream of C goes first, so that
 * the two keep their order. */
int64_t sverd_io_write(int32_t fd, const void *buf, int64_t n) {
  if (n < 0)
    return -EINVAL;
  if (n > 0x40000000)
    n = 0x40000000;
  if (fd == 1)
    fflush(stdout);
  else if (fd == 2)
    fflush(stderr);
  int32_t stopped = sverd_io_wait(fd, 1, -1);
  if (stopped)
    return stopped;
  for (;;) {
    int64_t r = fd > 2 ? write_quietly(fd, buf, (size_t)n)
                       : (int64_t)sv_write(fd, buf, (unsigned)n);
    if (r >= 0)
      return r;
    if (errno != EINTR)
      return -errno;
  }
}

/* `whence`: 0 from the start, 1 from the position, 2 from the end. */
int64_t sverd_io_seek(int32_t fd, int64_t offset, int32_t whence) {
  if (whence < 0 || whence > 2)
    return -EINVAL;
  int64_t r = (int64_t)sv_lseek(
      fd, offset, whence == 0 ? SEEK_SET : whence == 1 ? SEEK_CUR : SEEK_END);
  return r < 0 ? -errno : r;
}

int32_t sverd_io_sync(int32_t fd) {
  int r;
  do
    r = sv_fsync(fd);
  while (r < 0 && errno == EINTR);
  return r < 0 ? -errno : 0;
}

/* Not made again when interrupted: the descriptor is closed all the same. */
int32_t sverd_io_close(int32_t fd) {
  return sv_close(fd) < 0 && errno != EINTR ? -errno : 0;
}

int32_t sverd_io_remove(const char *path, int64_t len) {
  int err = 0;
  char *p = path_of(path, len, &err);
  if (!p)
    return -err;
  int r = sv_unlink(p);
  err = errno;
  free(p);
  return r < 0 ? -err : 0;
}

int32_t sverd_io_mkdir(const char *path, int64_t len) {
  int err = 0;
  char *p = path_of(path, len, &err);
  if (!p)
    return -err;
  int r = sv_mkdir(p);
  err = errno;
  free(p);
  return r < 0 ? -err : 0;
}

int32_t sverd_io_rmdir(const char *path, int64_t len) {
  int err = 0;
  char *p = path_of(path, len, &err);
  if (!p)
    return -err;
  int r = sv_rmdir(p);
  err = errno;
  free(p);
  return r < 0 ? -err : 0;
}

/* What the path names: 0 nothing, 1 a file, 2 a directory, 3 something
 * else; or the negated error. The size of a file goes to `*size`. */
int32_t sverd_io_stat(const char *path, int64_t len, int64_t *size) {
  int err = 0;
  char *p = path_of(path, len, &err);
  if (!p)
    return -err;
  sv_stat_t st;
  int r = sv_stat(p, &st);
  err = errno;
  free(p);
  *size = 0;
  if (r < 0)
    return err == ENOENT || err == ENOTDIR ? 0 : -err;
  *size = (int64_t)st.st_size;
  return SV_ISREG(st.st_mode) ? 1 : SV_ISDIR(st.st_mode) ? 2 : 3;
}

/* The entries of a directory, one name at a time. */
#ifdef _WIN32
struct sv_dir {
  intptr_t handle;
  struct _finddata_t data;
  int has;
};

void *sverd_io_opendir(const char *path, int64_t len, int32_t *error) {
  int err = 0;
  char *p = path_of(path, len, &err);
  *error = err;
  if (!p)
    return 0;
  char *pattern = malloc((size_t)len + 3);
  struct sv_dir *d = malloc(sizeof *d);
  if (!pattern || !d) {
    free(p);
    free(pattern);
    free(d);
    *error = ENOMEM;
    return 0;
  }
  memcpy(pattern, p, (size_t)len);
  memcpy(pattern + len, "\\*", 3);
  free(p);
  d->handle = _findfirst(pattern, &d->data);
  err = errno;
  free(pattern);
  if (d->handle == -1) {
    free(d);
    *error = err;
    return 0;
  }
  d->has = 1;
  return d;
}

int64_t sverd_io_readdir(void *dir, char *buf, int64_t cap) {
  struct sv_dir *d = dir;
  while (d->has) {
    char name[sizeof d->data.name];
    memcpy(name, d->data.name, sizeof name);
    d->has = _findnext(d->handle, &d->data) == 0;
    if (!strcmp(name, ".") || !strcmp(name, ".."))
      continue;
    int64_t n = (int64_t)strlen(name);
    if (n > cap)
      return -ENAMETOOLONG;
    memcpy(buf, name, (size_t)n);
    return n;
  }
  return 0;
}

void sverd_io_closedir(void *dir) {
  struct sv_dir *d = dir;
  _findclose(d->handle);
  free(d);
}
#else
void *sverd_io_opendir(const char *path, int64_t len, int32_t *error) {
  int err = 0;
  char *p = path_of(path, len, &err);
  *error = err;
  if (!p)
    return 0;
  DIR *d = opendir(p);
  *error = d ? 0 : errno;
  free(p);
  return d;
}

/* The next name into `buf`: its length, 0 when there is none left, or the
 * negated error. `.` and `..` are passed over. */
int64_t sverd_io_readdir(void *dir, char *buf, int64_t cap) {
  for (;;) {
    errno = 0;
    struct dirent *e = readdir(dir);
    if (!e)
      return errno ? -errno : 0;
    if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
      continue;
    int64_t n = (int64_t)strlen(e->d_name);
    if (n > cap)
      return -ENAMETOOLONG;
    memcpy(buf, e->d_name, (size_t)n);
    return n;
  }
}

void sverd_io_closedir(void *dir) { closedir(dir); }
#endif

/* Whether paths are those of Windows, where `\` separates too. */
int32_t sverd_io_is_windows(void) {
#ifdef _WIN32
  return 1;
#else
  return 0;
#endif
}

/* The arguments of the program. The C library gives them to the functions
 * it runs before `main` (glibc), or keeps them where they can be asked
 * for (macOS, Windows); elsewhere Linux has them in /proc. */
static int sv_argc;
static char **sv_argv;
#if defined(__APPLE__)
#include <crt_externs.h>
static void sv_args_init(void) {
  sv_argc = *_NSGetArgc();
  sv_argv = *_NSGetArgv();
}
#elif defined(_WIN32)
static void sv_args_init(void) {
  sv_argc = __argc;
  sv_argv = __argv;
}
#else
#if defined(__GLIBC__)
__attribute__((constructor)) static void sv_args_keep(int argc, char **argv) {
  sv_argc = argc;
  sv_argv = argv;
}
#endif
static void sv_args_init(void) {
  if (sv_argv)
    return;
  /* /proc/self/cmdline: the arguments, each ended by a zero. */
  FILE *f = fopen("/proc/self/cmdline", "rb");
  if (!f)
    return;
  size_t cap = 4096, len = 0;
  char *text = malloc(cap);
  while (text) {
    len += fread(text + len, 1, cap - len, f);
    if (len < cap)
      break;
    char *more = realloc(text, cap *= 2);
    if (!more)
      free(text);
    text = more;
  }
  fclose(f);
  if (!text)
    return;
  int count = 0;
  for (size_t i = 0; i < len; ++i)
    count += text[i] == 0;
  char **argv = malloc(((size_t)count + 1) * sizeof *argv);
  if (!argv) {
    free(text);
    return;
  }
  int n = 0;
  for (size_t i = 0, start = 0; i < len; ++i)
    if (text[i] == 0) {
      argv[n++] = text + start;
      start = i + 1;
    }
  argv[n] = 0;
  sv_argc = n;
  sv_argv = argv;
}
#endif

int64_t sverd_args_count(void) {
  sv_args_init();
  return sv_argc;
}

/* The bytes of the argument `i`, without its zero, and their number in
 * `*len`; null when there is none. */
const char *sverd_args_get(int64_t i, int64_t *len) {
  sv_args_init();
  *len = 0;
  if (i < 0 || i >= sv_argc || !sv_argv || !sv_argv[i])
    return 0;
  *len = (int64_t)strlen(sv_argv[i]);
  return sv_argv[i];
}

/* The float that the `n` bytes at `p` write, all of them and nothing
 * around: 1 and the value in `*out`, else 0. */
int32_t sverd_parse_f64(const char *p, int64_t n, double *out) {
  char small[64], *text = small, *end;
  if (n <= 0 || memchr(p, 0, (size_t)n))
    return 0;
  /* strtod passes spaces and reads hexadecimal: neither is a number
   * here. */
  char c = p[0] == '+' || p[0] == '-' ? (n > 1 ? p[1] : 0) : p[0];
  if (!((c >= '0' && c <= '9') || c == '.' || c == 'i' || c == 'I' ||
        c == 'n' || c == 'N'))
    return 0;
  for (int64_t i = 0; i < n; ++i)
    if (p[i] == 'x' || p[i] == 'X' || p[i] == '(')
      return 0;
  if (n >= (int64_t)sizeof small && !(text = malloc((size_t)n + 1)))
    return 0;
  memcpy(text, p, (size_t)n);
  text[n] = 0;
  *out = strtod(text, &end);
  int ok = end == text + n;
  if (text != small)
    free(text);
  return ok;
}
