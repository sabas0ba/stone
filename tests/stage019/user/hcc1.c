/* hcc1.c --- hcc で組む検査のプログラムの本体 (docs/stage019-linux.md 12.6)
 *
 * hcc2.c と別々に訳してリンクする。sscanf の書式 (gen_init_cpio が使う形
 * を含む)・vprintf・stdint.h の値を標準出力に 1 行ずつ書く。期待はホストの
 * glibc で組んで走らせた出力 (hcc1.want) である。
 */
#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <inttypes.h>
#include "hcc1.h"

static void say(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vprintf((char *)fmt, ap);
    va_end(ap);
}

int main(void)
{
    static const char *lines[] = {
        "dir /dev 0755 0 0",
        "nod /dev/console 0600 0 0 c 5 1",
        "file /init usr/init 0755 0 0 /alt1 /alt2",
        "slink /bin/sh busybox 0777 0 0",
        "dir /broken 0755 x 0",
        "nod /dev/null 0666 0 0 c 1",
        0
    };
    int i;
    char a[16], b[16];
    int x, y, z, n;
    unsigned u;
    long l;
    short h;

    for (i = 0; lines[i]; i++)
        say("line %d rc %d\n", i, scan_line(lines[i]));
    n = sscanf("1.2.3", "%d.%d.%d", &x, &y, &z);
    say("ver %d %d %d %d\n", n, x, y, z);
    n = sscanf("0x1f 017 -9 +4", "%i %i %i %u", &x, &y, &z, &u);
    say("int %d %d %d %d %u\n", n, x, y, z, u);
    n = sscanf("ff 123456789 -7", "%x %ld %hd", &x, &l, &h);
    say("len %d %d %ld %d\n", n, x, l, (int)h);
    n = sscanf("abcdefgh", "%3s%2c%n", a, b, &x);
    b[2] = '\0';
    say("width %d %s %s %d\n", n, a, b, x);
    n = sscanf("key=value;rest", "%15[^=]=%15[^;]", a, b);
    say("set %d %s %s\n", n, a, b);
    n = sscanf("10%20", "%d%%%d", &x, &y);
    say("pct %d %d %d\n", n, x, y);
    n = sscanf("   ", "%d", &x);
    say("eof %d\n", n);
    n = sscanf("12 x", "%*d %d", &x);
    say("skip %d\n", n);
    say("stdint %d %d %d %d\n", (int)sizeof(int8_t), (int)sizeof(int16_t),
        (int)sizeof(int32_t), (int)sizeof(int64_t));
    say("max %d %u %d\n", INT8_MAX, (unsigned)UINT16_MAX, INT32_MAX);
    say("min %d %d\n", INT8_MIN, INT16_MIN);
    say("u64 %lu\n", (unsigned long)(UINT64_MAX >> 40));
    return 0;
}
