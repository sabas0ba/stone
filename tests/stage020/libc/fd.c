/* fd の複製の試験 (docs/stage020-cxx.md 2 章)。kernel33 の dup と dup2 が，位置を
 * 共有し，閉じ方と付け替えの順に依らないことを見る */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void show(const char *name)
{
    char b[200];
    int fd = open(name, O_RDONLY), n;
    n = read(fd, b, sizeof b - 1);
    b[n < 0 ? 0 : n] = 0;
    printf("%s: [%s]\n", name, b);
    close(fd);
}

static void say(int fd, const char *s)
{
    if (write(fd, s, strlen(s)) != (int)strlen(s))
        printf("write %d failed\n", fd);
}

int main(void)
{
    int a, b, out, r;
    char c[8];
    a = open("t1", O_RDWR | O_CREAT | O_TRUNC, 0644);
    b = dup(a);
    printf("open %d dup %d\n", a, b);
    say(a, "one ");
    say(b, "two ");
    say(a, "three");
    printf("pos %ld %ld\n", (long)lseek(a, 0, SEEK_CUR), (long)lseek(b, 0, SEEK_CUR));
    lseek(b, 4, SEEK_SET);
    r = read(a, c, 3);
    c[r < 0 ? 0 : r] = 0;
    printf("read %d %s\n", r, c);
    printf("close %d\n", close(a));
    say(b, "!");
    r = write(a, "x", 1);
    printf("closed %d %d\n", r, errno == EBADF);
    close(b);
    show("t1");

    /* 標準出力の付け替えと，元へ戻す手順 */
    fflush(stdout);
    out = dup(1);
    a = open("t2", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    r = dup2(a, 1);
    close(a);
    printf("in the file %d\n", r);
    fflush(stdout);
    say(1, "raw\n");
    r = dup2(out, 1);
    printf("back %d close %d\n", r, close(out));
    show("t2");

    /* 開いている fd の上へ複製すると，先の方は閉じる */
    a = open("t3", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    b = open("t4", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    printf("dup2 %d same %d\n", dup2(a, b) == b, dup2(a, a) == a);
    say(b, "to t3");
    close(a);
    say(b, ".");
    close(b);
    show("t3");
    show("t4");
    r = dup(99);
    printf("bad %d %d\n", r, errno == EBADF);
    r = dup2(99, 5);
    printf("bad %d %d\n", r, errno == EBADF);
    for (r = 0; r < 22; r++) {
        static const int no[] = { 1, 2, 4, 7, 8, 9, 12, 13, 16, 17, 20, 21, 22, 24, 25, 28, 29,
                                  34, 36, 38, 39, 0 };
        printf("%d %s\n", no[r], strerror(no[r]));
    }
    printf("%s\n", strerror(9999));
    return 0;
}
