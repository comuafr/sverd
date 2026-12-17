/* Commands (plan §9, M5c, D103): the module `process` is over these
 * functions. POSIX only.
 *
 * What each promises: a command is started with no descriptor of the program
 * but its own three, with the signals of a new program; it is waited for
 * once, by the value that started it. */
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;
int sverd_pipe(int p[2]);
int32_t sverd_io_wait(int32_t fd, int32_t writing, int64_t ms);

/* Starts the command of `count` words, each followed by a zero in `words`.
 * `mode`: 0, the streams of the program; 1, its output is read through
 * `*fd`, its input is empty; 2, its input is written through `*fd`. The
 * number of the process, or the negated error. */
int64_t sverd_process_start(const char *words, int64_t len, int64_t count,
                            int32_t mode, int32_t *fd) {
  int64_t zeros = 0;
  for (int64_t i = 0; i < len; ++i)
    zeros += words[i] == 0;
  if (count < 1 || zeros != count)
    return -EINVAL; /* a word holds a zero */
  char **argv = malloc((size_t)(count + 1) * sizeof *argv);
  if (!argv)
    return -ENOMEM;
  const char *w = words;
  for (int64_t i = 0; i < count; ++i, w += strlen(w) + 1)
    argv[i] = (char *)w;
  argv[count] = 0;

  int p[2] = {-1, -1};
  if (mode != 0 && sverd_pipe(p)) {
    int err = errno;
    free(argv);
    return -err;
  }
  posix_spawn_file_actions_t files;
  posix_spawnattr_t how;
  posix_spawn_file_actions_init(&files);
  posix_spawnattr_init(&how);
  if (mode == 1) {
    posix_spawn_file_actions_addopen(&files, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&files, p[1], 1);
  } else if (mode == 2) {
    posix_spawn_file_actions_adddup2(&files, p[0], 0);
  }
  sigset_t none, pipes;
  sigemptyset(&none);
  sigemptyset(&pipes);
  sigaddset(&pipes, SIGPIPE);
  posix_spawnattr_setsigmask(&how, &none);
  posix_spawnattr_setsigdefault(&how, &pipes);
  posix_spawnattr_setflags(&how, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
  pid_t pid;
  int err = posix_spawnp(&pid, argv[0], &files, &how, argv, environ);
  posix_spawn_file_actions_destroy(&files);
  posix_spawnattr_destroy(&how);
  free(argv);
  if (mode != 0) {
    close(p[mode == 1 ? 1 : 0]);
    *fd = p[mode == 1 ? 0 : 1];
    if (err) {
      close(*fd);
      *fd = -1;
    }
  }
  return err ? -err : (int64_t)pid;
}

static int32_t status_of(int s) {
  return WIFEXITED(s) ? WEXITSTATUS(s) : 128 + WTERMSIG(s);
}

/* Waits for the end of the command: its status, 128 and the signal when one
 * ended it; or the negated error, -ECANCELED when the thread is stopped. */
int32_t sverd_process_wait(int64_t pid) {
  int s;
  int64_t ms = 1;
  for (;;) {
    pid_t r = waitpid((pid_t)pid, &s, WNOHANG);
    if (r > 0)
      return status_of(s);
    if (r < 0 && errno != EINTR)
      return -errno;
    /* Nothing to read here: this sleeps, and wakes if the thread must. */
    int32_t w = sverd_io_wait(-1, 0, ms);
    if (w && w != -ETIMEDOUT)
      return w;
    if (ms < 20)
      ms *= 2;
  }
}

/* Ends a command that nobody reads any more: asked first, then forced. */
void sverd_process_end(int64_t pid) {
  int s;
  kill((pid_t)pid, SIGTERM);
  for (int i = 0; i < 100; ++i) {
    pid_t r = waitpid((pid_t)pid, &s, WNOHANG);
    if (r > 0 || (r < 0 && errno != EINTR))
      return;
    struct timespec t = {0, 2000000};
    nanosleep(&t, 0);
  }
  kill((pid_t)pid, SIGKILL);
  while (waitpid((pid_t)pid, &s, 0) < 0 && errno == EINTR)
    ;
}
#endif
