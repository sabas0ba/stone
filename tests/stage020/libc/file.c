/* libc30 の試験: 緩衝を持つファイルの入出力 (docs/stage020-cxx.md 5 章) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void show(const char *path)
{
    FILE *f = fopen(path, "r");
    int c, n = 0;
    unsigned h = 0;
    while ((c = getc(f)) != EOF) {
        h = h * 31 + (unsigned)c;
        n++;
        if (n <= 40)
            printf(c == '\n' ? "$" : "%c", c);
    }
    printf(" (%d %08x eof %d err %d)\n", n, h, feof(f) != 0, ferror(f) != 0);
    fclose(f);
}

int main(void)
{
    FILE *f, *g;
    char b[9000];
    int i, n, x = -1, y = -1, c;
    char w[20], s[20];
    /* 緩衝の境をまたぐ書き込みと，大きな塊 */
    f = fopen("a.txt", "w");
    for (i = 0; i < 3000; i++)
        fprintf(f, "%d,", i);
    memset(b, 'B', sizeof b);
    printf("fwrite %d\n", (int)fwrite(b, 3, 3000, f));
    fputs("end\n", f);
    printf("tell %ld\n", ftell(f));
    /* 戻って上書き */
    fseek(f, 5, SEEK_SET);
    fputc('#', f);
    fseek(f, -2, SEEK_END);
    fputc('!', f);
    printf("close %d\n", fclose(f));
    show("a.txt");
    /* 追記 */
    f = fopen("a.txt", "a");
    fprintf(f, "more");
    fclose(f);
    show("a.txt");
    /* 読みの途中の位置・押し戻し・fread・fgets */
    f = fopen("a.txt", "r");
    n = (int)fread(b, 1, 10, f);
    b[n] = 0;
    c = getc(f);
    ungetc(c, f);
    printf("%s %c %ld", b, c, ftell(f));
    fseek(f, 4090, SEEK_CUR);
    printf(" %ld", ftell(f));
    printf(" %c", getc(f));
    fseek(f, -8, SEEK_END);
    printf(" [%s]", fgets(b, 100, f));
    printf("[%s]", fgets(b, 100, f));
    printf(" %d %d\n", fgets(b, 100, f) == 0, feof(f) != 0);
    rewind(f);
    printf("%d %c\n", feof(f) != 0, getc(f));
    fclose(f);
    /* fscanf */
    f = fopen("b.txt", "w+");
    fputs("12 -7 0x1f ff word @end rest\n  next", f);
    fseek(f, 0, SEEK_SET);
    n = fscanf(f, "%d %d %i %x %19s", &x, &y, &i, (unsigned *)&c, w);
    printf("%d: %d %d %d %d %s\n", n, x, y, i, c, w);
    n = fscanf(f, "%*[^@]");
    printf("%d", n);
    n = fscanf(f, "@%3[^ \n]", s);
    printf(" %d %s", n, s);
    n = fscanf(f, "%d", &x);
    printf(" %d", n);
    n = fscanf(f, "%2c%s", w, s);
    printf(" %d %c%c %s", n, w[0], w[1], s);
    n = fscanf(f, "%s%n", s, &i);
    printf(" %d %s", n, s);
    n = fscanf(f, "%s", s);
    printf(" %d\n", n);
    fclose(f);
    /* 同時に多くの流れ */
    f = fopen("c.txt", "w");
    g = fopen("d.txt", "w");
    for (i = 0; i < 20000; i++) {
        putc('a' + i % 26, f);
        if (i % 3 == 0)
            putc('0' + i % 10, g);
    }
    fclose(g);
    fclose(f);
    show("c.txt");
    show("d.txt");
    printf("remove %d", remove("c.txt"));
    printf(" rename %d", rename("d.txt", "e.txt"));
    printf(" open %d %d\n", fopen("c.txt", "r") == 0, fopen("d.txt", "r") == 0);
    show("e.txt");
    /* 閉じずに終わる: exit が出す */
    f = fopen("f.txt", "w");
    fputs("unflushed", f);
    f = freopen("g.txt", "w", stdout);
    printf("to g\n");
    return f == 0 || fclose(stdout) != 0;
}
