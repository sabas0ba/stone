/* hcc.c --- Kbuild の HOSTCC として呼ぶドライバ (docs/stage019-linux.md 12.6)
 *
 * Linux 5.4 の Kbuild が補助プログラム (scripts/ と usr/ の下で HOSTCC で組む
 * もの) を組むときの gcc の命令行を受け，stone の OS の上の道具を順に起動する。
 *
 *   -E           npp1 (前処理だけ。-o が無ければ標準出力へ)
 *   -c  .c       npp1 → cc15at
 *   それ以外      .c は npp1 → cc15at で .o にし，.o と合わせて ld17 で結合する
 *
 * 前処理は npp1 に -nostdinc と -isystem <置き場>/include を与えて行う。処理系が
 * 前もって定義するマクロは渡さない (libc29 の見出しは要らない)。
 * -Wp,-MMD,<f>・-MD・-MMD・-MF・-MT は npp1 に渡す。依存の目標は gcc と同じく，
 * -c と -E では出力の名前，結合では入力の名前の .o (ディレクトリを除く) と
 * する。-W*・-O*・-f*・-std=・-g などは読み捨てる。-x は c だけを受け，ほかの
 * 言語は誤りにする (gcc-plugin.sh の C++ の試しを失敗させる)。
 *
 * cc15at は 'E' の前置部で組んだ OS のコマンドで，入力の終わりを 004 で知る。
 * そこで npp1 の出力の末尾に 004 を足して渡す。
 *
 * 結合は ld17 で行う。ld17 は標準入力に 'E'・.o の連結・'\0' を受け，渡した
 * ものをすべて組む。そこで <置き場>/obj にある libc29 の 1 揃いと実行時
 * ルーチンを名前の順に先に並べ，命令行の .o と訳した .o を後に並べる
 * (前置部の syscall の入口を jal で呼ぶ部品は前置部から 1 MiB 以内に要る)。
 *
 * 置き場は環境変数 HCC_LIB (既定 /lib/hcc)。その下に npp1・cc15at・ld17・
 * include/・obj/ を置く。
 *
 * 中間のファイルは出力の名前に .hcc.<番号>.i / .hcc.<番号>.o / .hcc.ld を
 * 足した所に置き，終わりに消す。出力が /dev/ の下にある時と出力の無い時は，
 * 作業の場所に hcc-tmp-<番号> の名前で置く。cc15at か ld17 が失敗したら，
 * それが出力に書いた診断を標準エラーへ写し，出力を消す。
 *
 * C89 で書く。cc15as と libc29 で stone の OS 向けに組む (libc29 の spawn で
 * 子を起動する)。
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>

#ifndef HCC_LIB
#define HCC_LIB "/lib/hcc"
#endif

static void die(const char *msg, const char *arg)
{
    fprintf(stderr, "hcc: %s%s%s\n", msg, arg ? ": " : "", arg ? arg : "");
    exit(1);
}

static void *xmalloc(long n)
{
    void *p = malloc((size_t)(n > 0 ? n : 1));
    if (!p)
        die("記憶域が足りない", 0);
    return p;
}

static char *xstrdup(const char *s)
{
    char *p = xmalloc((long)strlen(s) + 1);
    strcpy(p, s);
    return p;
}

static char *cat2(const char *a, const char *b)
{
    char *p = xmalloc((long)strlen(a) + (long)strlen(b) + 1);
    strcpy(p, a);
    strcat(p, b);
    return p;
}

static int has_prefix(const char *s, const char *p)
{
    return strncmp(s, p, strlen(p)) == 0;
}

static int has_suffix(const char *s, const char *x)
{
    long n = (long)strlen(s), m = (long)strlen(x);
    return n >= m && strcmp(s + n - m, x) == 0;
}

/* ---- 文字列の並び (子に渡す argv) ---- */

struct vec {
    char **v;
    int n;
    int cap;
};

static void vadd(struct vec *a, const char *s)
{
    if (a->n + 2 > a->cap) {
        int i;
        char **nv;
        a->cap = a->cap ? a->cap * 2 : 32;
        nv = xmalloc((long)a->cap * (long)sizeof(char *));
        for (i = 0; i < a->n; i++)
            nv[i] = a->v[i];
        free(a->v);
        a->v = nv;
    }
    a->v[a->n++] = xstrdup(s);
    a->v[a->n] = 0;
}

static void vcat(struct vec *a, struct vec *b)
{
    int i;
    for (i = 0; i < b->n; i++)
        vadd(a, b->v[i]);
}

/* ---- 子の起動 ---- */

/* path を argv で起動して終わりを待ち，終了コードを返す。in / out は標準
 * 入出力を結ぶファイルの名前 (0 なら親のものを継ぐ) */
static int run(const char *path, struct vec *argv, const char *in, const char *out)
{
    int r;
    fflush(stdout);
    r = spawn((char *)path, argv->v, (char *)in, (char *)out);
    return r < 0 ? 127 : r;
}

/* 子が失敗したとき，子が出力のファイルに書いた診断 (先頭の 2048 バイト) を
 * 標準エラーへ写す。cc15at と ld17 は診断を標準出力に書くため */
static void show_failure(const char *tool, const char *name)
{
    char buf[2048];
    FILE *r = fopen(name, "r");
    long n = 0;
    if (r) {
        n = (long)fread(buf, 1, sizeof buf, r);
        fclose(r);
    }
    fprintf(stderr, "hcc: %s が失敗した\n", tool);
    if (n > 0) {
        fwrite(buf, 1, (size_t)n, stderr);
        if (buf[n - 1] != '\n')
            fputc('\n', stderr);
    }
}

/* ---- 置き場 ---- */

static char *lib_dir;

static char *under(const char *name)
{
    char *d = cat2(lib_dir, "/");
    char *p = cat2(d, name);
    free(d);
    return p;
}

/* ---- 一時ファイル ---- */

#define NTMP 128
static char *tmps[NTMP];
static int ntmp;

static char *tmpname(const char *out, const char *suffix)
{
    char *p;
    if (ntmp >= NTMP)
        die("中間のファイルが多すぎる", suffix);
    if (out && strncmp(out, "/dev/", 5) != 0)
        p = cat2(out, suffix);
    else {
        char b[64];
        sprintf(b, "hcc-tmp-%d", (int)getpid());
        p = cat2(b, suffix);
    }
    tmps[ntmp++] = p;
    return p;
}

static void cleanup(void)
{
    int i;
    for (i = 0; i < ntmp; i++)
        remove(tmps[i]);
}

static int finish(int rc)
{
    cleanup();
    return rc;
}

/* ---- 命令行 ---- */

#define M_LINK 0
#define M_E 1
#define M_C 2

static int mode = M_LINK;
static char *out;
static int want_deps;                   /* -MD / -MMD (-Wp, の形を含む) */
static char *dep_opt;                   /* 単独で書かれた -MD / -MMD */
static char *dep_file;                  /* -MF の値 */
static struct vec cppargs, inputs;

/* 問合せに答える。答えたら 1 */
static int query(int argc, char **argv)
{
    int i;
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "--version") == 0) {
            printf("hcc (stone) 1\n");
            return 1;
        }
        if (strcmp(a, "-dumpversion") == 0) {
            printf("1\n");
            return 1;
        }
        if (has_prefix(a, "-print-file-name=")) {
            printf("%s\n", a + 17);
            return 1;
        }
        if (strcmp(a, "-v") == 0) {
            fprintf(stderr, "hcc version 1 (stone)\n");
            return 1;
        }
    }
    return 0;
}

static void parse(int argc, char **argv)
{
    int i;
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *next = i + 1 < argc ? argv[i + 1] : 0;
        if (strcmp(a, "-E") == 0)
            mode = M_E;
        else if (strcmp(a, "-c") == 0)
            mode = M_C;
        else if (strcmp(a, "-S") == 0)
            die("-S は受けない", 0);
        else if (strcmp(a, "-o") == 0) {
            if (!next)
                die("-o の後に名前が要る", 0);
            out = xstrdup(next);
            i++;
        } else if (has_prefix(a, "-o"))
            out = xstrdup(a + 2);
        else if (strcmp(a, "-x") == 0) {
            if (!next)
                die("-x の後に言語が要る", 0);
            if (strcmp(next, "c") != 0)
                die("知らない言語", next);
            i++;
        } else if (has_prefix(a, "-x")) {
            if (strcmp(a + 2, "c") != 0)
                die("知らない言語", a + 2);
        } else if (strcmp(a, "-I") == 0 || strcmp(a, "-isystem") == 0 || strcmp(a, "-include") == 0
                   || strcmp(a, "-D") == 0 || strcmp(a, "-U") == 0 || strcmp(a, "-iquote") == 0
                   || strcmp(a, "-MT") == 0) {
            if (!next)
                die("選択肢の後に値が要る", a);
            vadd(&cppargs, a);
            vadd(&cppargs, next);
            i++;
        } else if (has_prefix(a, "-I") || has_prefix(a, "-D") || has_prefix(a, "-U"))
            vadd(&cppargs, a);
        else if (has_prefix(a, "-Wp,-MD,") || has_prefix(a, "-Wp,-MMD,")) {
            /* npp1 は cc1 の形を読む: -Wp,-MMD,<f> は -MMD <f> */
            const char *c = strchr(a + 4, ',');
            char *opt = xmalloc((long)(c - (a + 4)) + 1);
            memcpy(opt, a + 4, (size_t)(c - (a + 4)));
            opt[c - (a + 4)] = 0;
            vadd(&cppargs, opt);
            vadd(&cppargs, c + 1);
            free(opt);
            want_deps = 1;
        } else if (strcmp(a, "-MD") == 0 || strcmp(a, "-MMD") == 0) {
            dep_opt = xstrdup(a);
            want_deps = 1;
        } else if (strcmp(a, "-MF") == 0) {
            if (!next)
                die("-MF の後に名前が要る", 0);
            dep_file = xstrdup(next);
            i++;
        } else if (has_prefix(a, "-l"))
            die("書庫は受けない", a);
        else if (strcmp(a, "-") == 0)
            vadd(&inputs, a);
        else if (a[0] == '-')
            ;                           /* -W*・-O*・-f*・-std=・-g など */
        else
            vadd(&inputs, a);
    }
}

/* -o の無い時の依存の目標と -c の出力。GCC と同じく入力の名前から場所と
 * 拡張子を除いて .o を付ける (標準入力は -) */
static char *base_o(const char *src)
{
    const char *b = strrchr(src, '/');
    char *t, *dot;
    if (strcmp(src, "-") == 0)
        return xstrdup("-");
    t = xmalloc((long)strlen(src) + 3);
    strcpy(t, b ? b + 1 : src);
    dot = strrchr(t, '.');
    if (dot)
        *dot = 0;
    strcat(t, ".o");
    return t;
}

/* -MF の無い -MD / -MMD の記録の名前。GCC と同じく出力の名前の拡張子を .d に
 * 替える (場所は出力のもの) */
static char *dep_default(const char *target)
{
    long n = (long)strlen(target);
    const char *slash = strrchr(target, '/');
    const char *dot = strrchr(target, '.');
    char *r;
    if (dot && (!slash || dot > slash))
        n = (long)(dot - target);
    r = xmalloc(n + 3);
    memcpy(r, target, (size_t)n);
    strcpy(r + n, ".d");
    return r;
}

/* src を前処理して dst へ (dst が 0 なら標準出力へ)。target は依存の目標 */
static int preproc(const char *src, const char *dst, const char *target)
{
    struct vec a;
    char *path = under("npp1");
    char *inc = under("include");
    int rc;
    memset(&a, 0, sizeof a);
    vadd(&a, path);
    vadd(&a, "-P");
    vadd(&a, "-nostdinc");
    vadd(&a, "-isystem");
    vadd(&a, inc);
    vcat(&a, &cppargs);
    if (dep_opt) {
        vadd(&a, dep_opt);
        vadd(&a, dep_file ? dep_file : dep_default(target));
    } else if (dep_file) {
        vadd(&a, "-MF");
        vadd(&a, dep_file);
    }
    /* 依存の印の目標は呼び手が決める (fixdep が読む)。依存を求められた
     * 時だけ付ける */
    if (want_deps) {
        vadd(&a, "-MT");
        vadd(&a, target);
    }
    vadd(&a, "-x");
    vadd(&a, "c");
    vadd(&a, src);
    if (dst) {
        vadd(&a, "-o");
        vadd(&a, dst);
    }
    rc = run(path, &a, 0, 0);
    free(path);
    free(inc);
    return rc;
}

/* .c を .o に訳す */
static int compile(const char *src, const char *ti, const char *dst, const char *target)
{
    struct vec a;
    char *path;
    FILE *f;
    int rc = preproc(src, ti, target);
    if (rc != 0)
        return rc;
    f = fopen(ti, "a");
    if (!f)
        die("中間のファイルに足せない", ti);
    fputc(4, f);
    if (fclose(f) != 0)
        die("中間のファイルに足せない", ti);
    path = under("cc15at");
    memset(&a, 0, sizeof a);
    vadd(&a, path);
    rc = run(path, &a, ti, dst);
    free(path);
    if (rc != 0) {
        show_failure("cc15at", dst);
        remove(dst);
    }
    return rc;
}

/* f の中身を w へ写す */
static void copy_into(FILE *w, const char *name)
{
    static char buf[8192];
    FILE *r = fopen(name, "r");
    long n;
    if (!r)
        die("開けない", name);
    while ((n = (long)fread(buf, 1, sizeof buf, r)) > 0)
        if ((long)fwrite(buf, 1, (size_t)n, w) != n)
            die("結合の入力を書けない", name);
    fclose(r);
}

static int by_name(void *a, void *b)
{
    return strcmp(*(char **)a, *(char **)b);
}

/* <置き場>/obj の .o を名前の順に並べる */
static void lib_objs(struct vec *v)
{
    char *dir = under("obj");
    DIR *d = opendir(dir);
    struct dirent *e;
    int first = v->n;
    if (!d)
        die("libc の置き場を開けない", dir);
    while ((e = readdir(d)) != 0)
        if (has_suffix(e->d_name, ".o")) {
            char *p = cat2(dir, "/");
            char *q = cat2(p, e->d_name);
            vadd(v, q);
            free(p);
            free(q);
        }
    closedir(d);
    free(dir);
    if (v->n == first)
        die("libc の部品が無い", 0);
    qsort(v->v + first, (size_t)(v->n - first), sizeof(char *), by_name);
}

static int link_(struct vec *objs)
{
    struct vec all, a;
    char *tl, *path;
    FILE *w;
    int i, rc;
    memset(&all, 0, sizeof all);
    lib_objs(&all);
    vcat(&all, objs);
    tl = tmpname(out, ".hcc.ld");
    w = fopen(tl, "w");
    if (!w)
        die("結合の入力を作れない", tl);
    fputc('E', w);
    for (i = 0; i < all.n; i++)
        copy_into(w, all.v[i]);
    fputc(0, w);
    if (fclose(w) != 0)
        die("結合の入力を書けない", tl);
    path = under("ld17");
    memset(&a, 0, sizeof a);
    vadd(&a, path);
    rc = run(path, &a, tl, out);
    free(path);
    if (rc != 0) {
        show_failure("ld17", out);
        remove(out);
    }
    return rc;
}

int main(int argc, char **argv)
{
    int i, rc;
    struct vec objs;

    if (query(argc, argv))
        return 0;
    lib_dir = xstrdup(getenv("HCC_LIB") && getenv("HCC_LIB")[0] ? getenv("HCC_LIB") : HCC_LIB);
    parse(argc, argv);
    if (inputs.n == 0)
        die("入力が無い", 0);
    if (mode == M_E) {
        if (inputs.n != 1)
            die("-E の入力は 1 つ", inputs.v[1]);
        return preproc(inputs.v[0], out, out ? out : base_o(inputs.v[0]));
    }
    if (mode == M_C) {
        char *o;
        if (inputs.n != 1)
            die("-c の入力は 1 つ", inputs.v[1]);
        if (!has_suffix(inputs.v[0], ".c"))
            die("-c は .c だけ", inputs.v[0]);
        o = out ? out : base_o(inputs.v[0]);
        return finish(compile(inputs.v[0], tmpname(o, ".hcc.0.i"), o, o));
    }
    if (!out)
        die("結合に -o が無い", 0);
    memset(&objs, 0, sizeof objs);
    for (i = 0; i < inputs.n; i++) {
        const char *s = inputs.v[i];
        if (has_suffix(s, ".c")) {
            char sfx[32];
            char *ti, *to;
            sprintf(sfx, ".hcc.%d.i", i);
            ti = tmpname(out, sfx);
            sprintf(sfx, ".hcc.%d.o", i);
            to = tmpname(out, sfx);
            /* 依存の目標は gcc と同じく入力の名前の .o (ディレクトリを除く) */
            rc = compile(s, ti, to, base_o(s));
            if (rc != 0)
                return finish(rc);
            vadd(&objs, to);
        } else if (has_suffix(s, ".o"))
            vadd(&objs, s);
        else
            return finish((fprintf(stderr, "hcc: 知らない入力: %s\n", s), 1));
    }
    return finish(link_(&objs));
}
