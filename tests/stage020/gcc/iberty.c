/* GCC 7.5.0 の libiberty を ncc2 で組んだものの試験 (docs/stage020-cxx.md 6 章の
 * G0)。生成器が使う部品を呼び，ホストの gcc で組んだものと出力を比べる */
#include "ansidecl.h"
#include "libiberty.h"
#include "hashtab.h"
#include "obstack.h"
#include "md5.h"
#include "safe-ctype.h"
#include "fnmatch.h"
#include "getopt.h"
#include "xregex.h"
#include "filenames.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define obstack_chunk_alloc xmalloc
#define obstack_chunk_free free

static hashval_t hstr(const void *p) { return htab_hash_string(p); }
static int eqstr(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b) == 0; }
static int walk(void **slot, void *info)
{
    *(unsigned *)info += htab_hash_string(*slot);
    return 1;
}

static void tables(void)
{
    htab_t t = htab_create(10, hstr, eqstr, free);
    unsigned sum = 0;
    int i;
    for (i = 0; i < 3000; i++) {
        char *s = xasprintf("key%d", i % 1700);
        void **slot = htab_find_slot(t, s, INSERT);
        if (*slot)
            free(s);
        else
            *slot = s;
        if (i % 5 == 0) {
            char *k = concat("key", i % 10 ? "7" : "11", (char *)0);
            if (htab_find(t, k))    /* 無いものを消すと上流の実装は落ちる */
                htab_remove_elt(t, k);
            free(k);
        }
    }
    htab_traverse(t, walk, &sum);
    printf("htab %d %08x %d %d\n", (int)htab_elements(t), sum, htab_find(t, "key7") != 0,
           htab_find(t, "key1699") != 0);
    printf("iter %08x\n", iterative_hash("abcdefghijklmnopq", 17, 5));
    htab_delete(t);
}

static void stacks(void)
{
    struct obstack ob;
    char *first, *p;
    int i;
    obstack_init(&ob);
    first = (char *)obstack_copy0(&ob, "first", 5);
    for (i = 0; i < 2000; i++)
        obstack_grow(&ob, "0123456789", i % 11);
    obstack_1grow(&ob, 0);
    printf("obstack %d", (int)obstack_object_size(&ob));
    p = (char *)obstack_finish(&ob);
    printf(" %d %s %.12s\n", (int)strlen(p), first, p + 100);
    obstack_free(&ob, p);
    obstack_free(&ob, NULL);
}

static void digests(void)
{
    unsigned char d[16];
    char *buf = XNEWVEC(char, 10000);
    int i;
    for (i = 0; i < 10000; i++)
        buf[i] = (char)(i * 7);
    md5_buffer(buf, 10000, d);
    for (i = 0; i < 16; i++)
        printf("%02x", d[i]);
    md5_buffer("", 0, d);
    printf(" %02x%02x\n", d[0], d[15]);
    free(buf);
}

static void patterns(void)
{
    static const char *re[] = { "^a\\(b*\\)c$", "[[:digit:]]\\{2,\\}", "x\\|yz", 0 };
    static const char *s[] = { "abbbc", "ac", "no 1234 yes", "wxyz", "" };
    regex_t r;
    regmatch_t m[2];
    int i, j;
    for (i = 0; re[i]; i++) {
        printf("re %d:", regcomp(&r, re[i], 0));
        for (j = 0; j < 5; j++) {
            if (regexec(&r, s[j], 2, m, 0) == 0)
                printf(" %d-%d,%d", (int)m[0].rm_so, (int)m[0].rm_eo, (int)m[1].rm_so);
            else
                printf(" -");
        }
        printf("\n");
        regfree(&r);
    }
    printf("fn %d %d %d\n", fnmatch("a*[0-9]?", "abc5x", 0) == 0, fnmatch("a*b", "aXc", 0) == 0,
           fnmatch("[!a]z", "bz", 0) == 0);
}

static void options(int argc, char **argv)
{
    static const struct option lo[] = {
        { "verbose", no_argument, 0, 'v' }, { "out", required_argument, 0, 'o' }, { 0, 0, 0, 0 }
    };
    int c;
    while ((c = getopt_long(argc, argv, "vo:", lo, 0)) != -1)
        printf("opt %c %s\n", c, c == 'o' ? optarg : "");
    printf("rest %s\n", argv[optind]);
}

int main(void)
{
    static char *av[] = { "t", "--out=file", "x1", "-v", "-o", "f2", 0 };
    tables();
    stacks();
    digests();
    patterns();
    options(6, av);
    printf("%s %s %d %c\n", lbasename("/a/b.c"), xstrndup("hello", 3), filename_cmp("x", "x"), TOUPPER('q'));
    return 0;
}
