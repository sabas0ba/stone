/* l29y.c --- libc29 の rename・popen・pclose・mmap の検査
 * (docs/stage019-linux.md 12 章)。
 *
 * 期待 (l29y.want) はホストの glibc で走らせた出力である。libc29 が断る
 * MAP_SHARED は glibc と違うので，ここでは使わない。stone では
 * kernel32 の rename (507) と，/bin/sh に置いた sh6 を使う。作業用の
 * ファイルは今いるディレクトリに作り，最後に消す */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/mman.h>

static const char *ename(int e)
{
    switch (e) {
    case 0: return "0";
    case ENOENT: return "ENOENT";
    case EISDIR: return "EISDIR";
    case ENOTDIR: return "ENOTDIR";
    case EINVAL: return "EINVAL";
    case ENOTEMPTY: return "ENOTEMPTY";
    case EBUSY: return "EBUSY";
    }
    return "other";
}

static void put(const char *path, const char *s)
{
    FILE *f = fopen((char *)path, "w");
    fputs((char *)s, f);
    fclose(f);
}

static void show(const char *path)
{
    char buf[64];
    FILE *f = fopen((char *)path, "r");
    size_t n;
    if (f == NULL) {
        printf("  %s: none\n", path);
        return;
    }
    n = fread(buf, 1, sizeof(buf) - 1, f);
    buf[n] = 0;
    fclose(f);
    printf("  %s: [%s]\n", path, buf);
}

static void ren(const char *a, const char *b)
{
    int r;
    errno = 0;
    r = rename((char *)a, (char *)b);
    printf("rename %s %s -> %d %s\n", a, b, r, ename(r < 0 ? errno : 0));
}

int main(void)
{
    FILE *p;
    char buf[64];
    size_t n;
    int fd;
    int st;
    char *m;
    char *z;
    char c;

    /* rename */
    mkdir("t29", 0777);
    chdir("t29");
    put("a", "alpha");
    ren("a", "b");
    show("a");
    show("b");
    put("c", "gamma");
    ren("b", "c");
    show("b");
    show("c");
    ren("c", "c");
    show("c");
    ren("nosuch", "x");
    ren("c", "nodir/x");
    mkdir("d", 0777);
    mkdir("e", 0777);
    put("e/f", "phi");
    ren("c", "d");
    ren("d", "c");
    ren("d", "d/sub");
    ren("d", "e");
    ren("c", "d/c2");
    show("d/c2");
    ren("d/c2", "c");
    mkdir("g", 0777);
    ren("d", "g");
    ren("g", "h");
    ren("e", "h/e");
    show("h/e/f");
    ren("h/e", "e");
    show("e/f");
    /* 開いたまま置き換えられたファイルは，その記述子から元の中身が読める */
    put("old", "kept");
    fd = open("old", O_RDONLY);
    put("new", "fresh");
    ren("new", "old");
    n = read(fd, buf, sizeof(buf) - 1);
    buf[n] = 0;
    close(fd);
    printf("open fd [%s]\n", buf);
    show("old");

    /* popen "r": 標準出力を読む。pclose は終了コードを 256 倍で返す */
    fflush(stdout);
    p = popen("echo one; echo two; exit 3", "r");
    n = fread(buf, 1, sizeof(buf) - 1, p);
    buf[n] = 0;
    st = pclose(p);
    printf("popen r [%s] %d\n", buf, st);
    p = popen("true", "r");
    printf("popen r empty %d", fgetc(p));
    printf(" %d\n", pclose(p));
    /* popen "w": 書いたものが命令の標準入力になる */
    p = popen("cat > wout; exit 5", "w");
    fputs("to cat\n", p);
    st = pclose(p);
    printf("popen w %d\n", st);
    show("wout");
    errno = 0;
    p = popen("true", "x");
    printf("popen bad mode %s %s\n", p == NULL ? "NULL" : "FILE", ename(errno));

    /* mmap: MAP_PRIVATE の写しは書いてもファイルを変えず，位置を動かさない */
    put("mm", "0123456789");
    fd = open("mm", O_RDONLY);
    read(fd, &c, 1);
    m = mmap(NULL, 10, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
    printf("mmap %s [%.10s]\n", m == MAP_FAILED ? "failed" : "ok", m);
    m[0] = 'X';
    printf("mmap written [%.10s]\n", m);
    read(fd, &c, 1);
    printf("file pos after mmap: next %c\n", c);
    munmap(m, 10);
    /* ファイルより長く写すと，終わりより先は 0 である */
    m = mmap(NULL, 16, PROT_READ, MAP_PRIVATE, fd, 0);
    printf("mmap long [%.10s] %d %d\n", m, m[10], m[15]);
    munmap(m, 16);
    /* 位置はページの倍数でなければならない */
    errno = 0;
    m = mmap(NULL, 8, PROT_READ, MAP_PRIVATE, fd, 4);
    printf("mmap off 4 %s %s\n", m == MAP_FAILED ? "failed" : "ok", ename(errno));
    close(fd);
    show("mm");
    z = mmap(NULL, 16, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    printf("mmap anon %d %d\n", z[0], z[15]);
    munmap(z, 16);

    /* 片づけ */
    unlink("c");
    unlink("old");
    unlink("wout");
    unlink("mm");
    unlink("e/f");
    rmdir("e");
    rmdir("h");
    chdir("..");
    rmdir("t29");
    return 0;
}
