/* hcc2.c --- hcc の検査で別の単位として訳す部分 (docs/stage019-linux.md 12.6)
 *
 * gen_init_cpio が一覧の行を読むのと同じ書式で行を読み，読めた欄の数を返す。
 */
#include <stdio.h>
#include <string.h>
#include "hcc1.h"

int scan_line(const char *line)
{
    char type[8], name[64], target[64];
    unsigned mode, maj, min;
    int uid, gid, end = 0;
    char dev;
    if (sscanf((char *)line, "%7s", type) != 1)
        return -1;
    line += strlen(type) + 1;
    if (strcmp(type, "dir") == 0)
        return sscanf((char *)line, "%63s %o %d %d", name, &mode, &uid, &gid) * 10;
    if (strcmp(type, "nod") == 0)
        return sscanf((char *)line, "%63s %o %d %d %c %u %u", name, &mode, &uid, &gid,
                      &dev, &maj, &min) * 10 + (dev == 'c');
    if (strcmp(type, "file") == 0) {
        int r = sscanf((char *)line, "%63s %63s %o %d %d %n", name, target, &mode, &uid,
                       &gid, &end);
        int more = 0;
        while (r >= 5 && line[end] != '\0') {
            int k = 0;
            if (sscanf((char *)line + end, "%63s %n", name, &k) != 1)
                break;
            end += k;
            more++;
        }
        return r * 10 + more;
    }
    if (strcmp(type, "slink") == 0)
        return sscanf((char *)line, "%63s %63s %o %d %d", name, target, &mode, &uid, &gid)
               * 10 + (int)strlen(target);
    return -2;
}
