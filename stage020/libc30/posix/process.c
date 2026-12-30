/* process.c --- spawnv などの実装 (第 30 世代。include/process.h) */
#include <errno.h>
#include <process.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>

extern char **environ;

int spawnve(int mode, const char *path, char *const argv[], char *const envp[])
{
  int r;
  if (mode != P_WAIT) {
    errno = EINVAL;
    return -1;
  }
  r = spawne(path, (char **)argv, 0, 0, 0, (char **)envp);
  return r < 0 ? -1 : r << 8;
}

int spawnv(int mode, const char *path, char *const argv[])
{
  return spawnve(mode, path, argv, environ);
}

int spawnvpe(int mode, const char *path, char *const argv[], char *const envp[])
{
  const char *p = getenv("PATH");
  struct stat st;
  char *b;
  int n, r;
  if (strchr(path, '/'))
    return spawnve(mode, path, argv, envp);
  if (!p || !*p)
    p = "/";
  b = malloc(strlen(p) + strlen(path) + 2);
  if (!b) {
    errno = ENOMEM;
    return -1;
  }
  for (;;) {
    for (n = 0; p[n] && p[n] != ':'; n++)
      b[n] = p[n];
    if (n && b[n - 1] != '/')
      b[n++] = '/';
    strcpy(b + n, path);
    if (stat(b, &st) == 0 && S_ISREG(st.st_mode)) {
      r = spawnve(mode, b, argv, envp);
      free(b);
      return r;
    }
    p = strchr(p, ':');
    if (!p)
      break;
    p++;
  }
  free(b);
  errno = ENOENT;
  return -1;
}

int spawnvp(int mode, const char *path, char *const argv[])
{
  return spawnvpe(mode, path, argv, environ);
}

#define SYS_DUP 23
#define SYS_DUP3 24

extern int sys_ecall(int n, int a, int b, int c);

/* fd の複製 (kernel33)。持たないカーネルの上では ENOSYS になる */
int dup(int fd)
{
  int r = sys_ecall(SYS_DUP, fd, 0, 0);
  if (r < 0) {
    errno = -r;
    return -1;
  }
  return r;
}

/* 同じ fd どうしなら，開いていればそのまま返す (POSIX)。dup3 は EINVAL にする */
int dup2(int from, int to)
{
  int r = sys_ecall(SYS_DUP3, from, to, 0);
  if (r == -EINVAL && from == to)
    return to;
  if (r < 0) {
    errno = -r;
    return -1;
  }
  return r;
}
