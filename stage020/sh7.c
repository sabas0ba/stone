/* sh7.c --- POSIX 部分集合のシェルの第 7 世代 (docs/stage020-cxx.md 2 章)
 *
 * stage019/sh6.c の複製に，GCC の configure (autoconf) が使う形を足す。
 *
 *   - 単引用符の中の \ を普通の文字として読む。sh6 は '...\' の終わりの引用符を
 *     飛ばし，そこから先の引用の内と外が入れ替わっていた
 *   - fd 3〜9 の付け替え (exec 5>>log，cmd >&5，exec 7<&0，exec 6>&-)。0〜2 と
 *     同じく行き先を名前で持つ (struct strm)
 *
 *   - 語の分割を IFS で行う。sh6 は空白・タブ・改行だけで切った。"$*" を 1 語にし，
 *     "$@" の空の引数を残す
 *   - 算術展開 $(( ))
 *   - case と ${V#...} ${V%...} のパターンを展開し，引用した字はそのものに合わせる
 *   - break と continue (段数つき)
 *   - here-doc の本文と ` ... ` の中の \ を POSIX のとおりに読む
 *   - 道具に ls・rmdir・sleep・uniq・od を足し，cp と mv がディレクトリ宛てと複数の元を
 *     受ける。grep の選択肢 (-c -l -i -n -F -e など) を読む。知らない
 *     選択肢は誤りにする (sh6 は黙って捨てた)
 *   - 道具の名前で呼ばれたら，その道具として働く
 *   - test を式として読む (-a・-o・! と括弧)。種別は stat で見る。sh6 の -f は
 *     開ければ真で，ディレクトリと装置も通した
 *
 * 以下は sh6 の註である。
 *
 * stage017/sh5.c の複製に，Linux の Kbuild が make 経由で呼ぶ形を足して
 * いく。11.3 節の第 1 段で足したのは次の 3 つである。
 *
 *   -c 文字列   `sh -c 'cmd' [名前 [引数...]]`。make はレシピをこの形で
 *               渡す (mk21 の $(SHELL) -c)。一時ファイルを経ない
 *   環境        起動時に environ を読み込み，輸出の印 (exp) を付ける。
 *               外部コマンドへは輸出された変数だけを spawnf で渡す
 *   export      export NAME[=値] と export -p。unset は変数を本当に消す
 *
 * 前置の代入 (`VAR=値 cmd`) は，sh5 では恒久の代入だった。sh6 では
 * POSIX どおり**そのコマンドの間だけ**有効で，輸出される。特殊組込み
 * (: eval exit export set shift unset) の前と，コマンドが無い行では
 * これまでどおり恒久である。
 *
 * SH_HOST を定義するとホストの cc でも組める (11.3)。spawnf を fork と
 * execve で置き換えるだけで，振舞いは stone の上と同じにしてある。
 *
 * 第 2 段 (11.5) で入出力のつなぎ替えを直した。libc28 の spawnf
 * (kernel32 の spawn4) で外部コマンドへ追記と fd 1・2 の入替えを渡す。
 *
 *   - つなぎ替えた先は，つなぎ替えた時に作るか切り詰め，その後は追記で
 *     書く。`{ cmd; echo; } > f` で外部コマンドの出力が残り，`: > f`
 *     でファイルができる
 *   - `2>&1` と `>&2` を区別し，組込みにも外部コマンドにも効かせる。
 *     sh5 はどちらも「標準エラーを標準出力へ」と読み，標準出力が端末の
 *     ときは何もしなかった
 *   - `2>>` を受ける。{ } や関数・if などの複合命令に付いた 2> と
 *     2>&1 も効かせる (sh5 は < > >> だけを当てていた)
 *
 * 第 2 段 b (11.7) で Kbuild のレシピと scripts の下の台本が使う構文を足した。
 *
 *   - $$・trap (EXIT と信号名)・kill (自分自身だけ)・set -e/-f・return・
 *     .・exec・( ) の分離 (変数・関数・位置引数・cwd・trap を戻す)・
 *     printf・cmp・getconf・${x+} ${x-} ${x=} ${x?} ${#x} ${10}
 *   - here-doc の本文は改行を読んだ後で集める (同じ行の後ろのリダイレクトが
 *     効く)。終端子を引用すれば本文を展開しない。<<- を受ける
 *   - 構文木・語・リダイレクト・変数・関数・位置引数・展開の器・文字列の
 *     置き場を伸びる表にした (sh5 は固定の大きさで，超えると黙って切った)
 *
 * 第 3 段 (12.7) で Kconfig の $(shell) と scripts の下の台本が使う形を
 * 足した。kconf1 は $(shell) を popen で /bin/sh -c に渡す。
 *
 *   - command [-v]・env・tail・mktemp と tr の範囲 (a-z)
 *   - ELF でないファイルを名前で呼べば台本として走らせる。先頭が #! なら
 *     その解釈系で，そうでなければ /bin/sh で読む (カーネルは #! を見ない)
 *   - stone の上の一時ファイルの名前にプロセス番号を入れる。台本から呼んだ
 *     入れ子の sh6 と名前が重ならない。here-doc の一時ファイルは
 *     つなぎ替えを戻すときに消す
 *
 * 第 4 段 (12.8) で，組込みと道具に無く斜線を含まない名前を stone の上
 * でも PATH から探すようにした (PATH が無ければ /bin)。探した経路を
 * spawn に渡し，argv[0] は名前のままにする。
 *
 * 第 5 段 (12.9) で Kbuild の台本が呼ぶ cut・sha1sum・date・find を道具に
 * 足した (mkcompile_h・check-atomics.sh・gen_initramfs_list.sh・
 * firmware_loader の Makefile)。
 *
 * 以下は sh5 の註である。
 *
 * `sh4` との差は 1 つ —— **経路展開 (glob) を持つ**。
 *
 * `sh2` は「`*` は case のパターンとパラメータ展開にしか出ない」と
 * 判断して経路展開を持たなかった。tcc の `configure` ではそのとおり
 * だったが，GCC の `Makefile` と `configure` は `*.c` や
 * `<星>/Makefile.in` を使う (註の中に閉じ記号を書けないので星と書く)。**無いと落ちるのではなく，語がそのまま残って進む** ——
 * このビルドチェーンで何度も遭遇した「動くが違う」形である。
 *
 * 引用の印 (eqf) を 1 文字ごとに持っているので，**引用されたメタ文字は
 * 展開しない**ことを正しく決められる ("*" と \* は字そのもの)。
 *
 * 以下は sh4 から引き継いだ註である。**正規表現機構は `re2`** で，
 * `grep -E` が使え，`grep` と `expr` が組の中へ後戻りできる。照合の
 * 手数が上限に当たったときは黙って進まず診断を出す。
 *
 * 以下は sh2 から引き継いだ設計の註である。
 *
 * 設計は docs/stage016-os.md 10 章。完了条件は tcc の configure
 * (768 行) がそのまま走ることである (9.1)。
 *
 * 設計は docs/stage016-os.md 10 章。完了条件は tcc の configure
 * (768 行) がそのまま走ることである (9.1)。
 *
 * stage013/sh.c (73 行) とは別物で，複製ではなく新規に書いた。あちらは
 * 「語に分割して spawn」しかせず，構文という概念を持っていない。
 *
 * 作り: 単純な再帰下降で**構文木を作ってから歩く**。こうすると eval と
 * 関数がどちらも「文字列を構文木にして歩く」だけになる (10.2)。
 *
 * 持たないもの (要らないと確かめた。10.1):
 *   算術展開 $(( ))   configure に現れない
 *   ジョブ制御・& 　  同上
 *
 * パイプとコマンド置換は**一時ファイルで中継する** (9.3)。カーネルは
 * プロセスを一度に 1 つしか走らせないので，本物のパイプは作れない。
 * 左を流し切ってから右を始めるので「左が終わらないと右が始まらない」
 * が，configure にはその形が現れない。
 */
#include "re2.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/times.h>
#include <unistd.h>

/* 外部コマンドの名前を経路にする (12.8)。斜線を含む名前は実行できれば
 * そのまま，含まない名前は環境 envp の PATH の各ディレクトリから探す
 * (POSIX 2.9.1.1。空の項目は今のディレクトリ)。PATH が無ければ
 * ホストでは /usr/bin:/bin，stone では /bin を探す。見つからなければ 0 */
#ifdef SH_HOST
#define DEFPATH "/usr/bin:/bin"
#else
#define DEFPATH "/bin"
#endif
#define MAXFOUND 4096
static char foundpath[MAXFOUND];

static char *pathfind(char *name, char **envp) {
  char *pth;
  char **e;
  int nl;
  if (strchr(name, '/') != 0) {
    if (access(name, X_OK) == 0) return name;
    return 0;
  }
  pth = DEFPATH;
  for (e = envp; *e != 0; e = e + 1)
    if (strncmp(*e, "PATH=", 5) == 0) { pth = *e + 5; break; }
  nl = (int)strlen(name);
  while (*pth) {
    char *end;
    int dl;
    end = strchr(pth, ':');
    if (end != 0) dl = (int)(end - pth);
    else dl = (int)strlen(pth);
    if (dl == 0) { foundpath[0] = '.'; dl = 1; }
    else if (dl < MAXFOUND) memcpy(foundpath, pth, (size_t)dl);
    if (dl + 1 + nl + 1 <= MAXFOUND) {
      foundpath[dl] = '/';
      strcpy(foundpath + dl + 1, name);
      if (access(foundpath, X_OK) == 0) return foundpath;
    }
    if (end == 0) break;
    pth = end + 1;
  }
  return 0;
}

#ifdef SH_HOST
/* ホストで組むときの spawnf (11.3・11.5)。stone の libc28 と同じ受け方を
 * する: in・out・err はファイル名で，0 なら受け継ぎ，名前なら開き直す
 * (out と err は flags に SPAWN_OAPP・SPAWN_EAPP があれば追記，無ければ
 * 切り詰め)。SPAWN_O2・SPAWN_E1 は名前の無い fd 1・2 を親の fd 2・1 に
 * する。子が終わるのを待って終了状態を返し，起動できなければ -1 を返す。
 *
 * 斜線を含まない名前は pathfind で PATH から探す (stone の上でも同じ。
 * 12.8) */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
extern char **environ;

#define SPAWN_OAPP 1
#define SPAWN_EAPP 2
#define SPAWN_E1   4
#define SPAWN_O2   8

static void hostredir(char *name, int fd, int flags) {
  int nf;
  if (name == 0) return;
  nf = open(name, flags, 0666);
  if (nf < 0) { perror(name); _exit(127); }
  if (nf != fd) { dup2(nf, fd); close(nf); }
}

static int spawnf(char *path, char **argv, char *in, char *out, char *err,
                  char **envp, int flags) {
  pid_t pid;
  int stt;
  char *full;
  if (envp == 0) envp = environ;
  full = pathfind(path, envp);
  if (full == 0) return -1;
  pid = fork();
  if (pid < 0) return -1;
  if (pid == 0) {
    int o1;
    int o2;
    o1 = dup(1);
    o2 = dup(2);
    if ((flags & SPAWN_O2) && out == 0) dup2(o2, 1);
    if ((flags & SPAWN_E1) && err == 0) dup2(o1, 2);
    close(o1);
    close(o2);
    hostredir(in, 0, O_RDONLY);
    hostredir(out, 1, O_WRONLY | O_CREAT
              | ((flags & SPAWN_OAPP) ? O_APPEND : O_TRUNC));
    hostredir(err, 2, O_WRONLY | O_CREAT
              | ((flags & SPAWN_EAPP) ? O_APPEND : O_TRUNC));
    execve(full, argv, envp);
    if (errno == ENOEXEC) {
      /* stone と同じく，ELF でも #! でもないファイルは /bin/sh で読む */
      int k;
      char **sv;
      for (k = 0; argv[k] != 0; k = k + 1) ;
      sv = (char **)malloc(((size_t)k + 2) * sizeof *sv);
      if (sv != 0) {
        sv[0] = "/bin/sh";
        sv[1] = full;
        for (k = 1; argv[k] != 0; k = k + 1) sv[k + 1] = argv[k];
        sv[k + 1] = 0;
        execve("/bin/sh", sv, envp);
      }
    }
    _exit(127);
  }
  if (waitpid(pid, &stt, 0) < 0) return -1;
  if (WIFEXITED(stt)) return WEXITSTATUS(stt);
  return 128 + WTERMSIG(stt);
}
#endif

/* ---- 器 ----
 *
 * sh5 までは表をすべて固定の大きさの配列で持っていた (語数 256・位置
 * パラメータ 64・展開の器 8 KiB・文字列の置き場 256 KiB など)。Kbuild
 * の命令行は gcc で 210 語になり (11.1)，ld や ar はそれより長くなり
 * うるので，sh6 の第 2 段で表をすべて伸びる形にした (11.7)。
 *
 * 表は grow() で倍々に伸ばす。伸ばすと番地が変わるので，**表の要素を
 * 指す番地を，表を伸ばしうる呼出し (構文解析・展開・実行) を跨いで
 * 持たない**。nd[n].a = p_list() のような代入は，右辺の中で nd が
 * 動くと左辺の番地が古くなりうるので SETND を使う。
 *
 * 文字列の置き場 (sarena) は塊を足していく。一度渡した文字列の番地は
 * 動かない */
#define SCHUNK 65536            /* 文字列の置き場の 1 塊 */

/* 表を伸ばす。*cap が need 未満なら倍にして realloc する */
static void *grow(void *p, int *cap, int need, int size) {
  int nc;
  if (need <= *cap) return p;
  nc = (*cap > 0) ? *cap : 16;
  while (nc < need) nc = nc * 2;
  p = realloc(p, (size_t)nc * (size_t)size);
  if (p == 0) { fputs("sh7: out of memory\n", stderr); exit(2); }
  *cap = nc;
  return p;
}

/* 長さの分からない文字列を積む器 (ファイルの中身・here-doc の本文) */
struct gbuf {
  char *p;
  int n;
  int cap;
};

static void gput(struct gbuf *b, char *s, int n) {
  b->p = (char *)grow(b->p, &b->cap, b->n + n + 1, 1);
  if (n > 0) memcpy(b->p + b->n, s, (size_t)n);
  b->n = b->n + n;
  b->p[b->n] = 0;
}

/* fd の残りをすべて読んで b へ足す */
static void gread(struct gbuf *b, int fd) {
  char t[4096];
  int r;
  gput(b, "", 0);
  for (;;) {
    r = (int)read(fd, t, sizeof t);
    if (r <= 0) break;
    gput(b, t, r);
  }
}

/* ---- 節の種類 ---- */
#define N_SIMPLE 1
#define N_PIPE   2
#define N_AND    3
#define N_OR     4
#define N_SEQ    5
#define N_IF     6
#define N_WHILE  7
#define N_UNTIL  8
#define N_FOR    9
#define N_CASE   10
#define N_GROUP  11
#define N_FUNC   12
#define N_NOT    13
#define N_CASEIT 14             /* case の 1 項 (パターン列 + 本体) */
#define N_SUBSHELL 15           /* ( ) (sh6。sh5 は { } と同じに扱った) */

/* ---- リダイレクトの種類 ---- */
#define R_IN     1              /* < */
#define R_OUT    2              /* > */
#define R_APP    3              /* >> */
#define R_HERE   4              /* << (本文は word に入れてある) */
#define R_DUP    5              /* >&N / <&N */
#define R_ERR    6              /* 2>file (標準エラーのつなぎ替え) */
#define R_ERRAPP 7              /* 2>>file (sh6。sh5 は 2> と同じに扱った) */
#define R_HEREQ  8              /* 終端子を引用した << (本文を展開しない。sh6) */

struct node {
  int kind;
  int a, b, c;                  /* 子の節 (-1 = 無し) */
  int w0, wn;                   /* 語表の [w0, w0+wn) */
  int r0, rn;                   /* リダイレクト表の [r0, r0+rn) */
  int next;                     /* 並びの次 (case の項・for の本体列) */
};

struct rdir {
  int type;
  int fd;                       /* 左辺の fd (既定は種類で決まる) */
  char *word;
};

struct var {
  char *name;
  char *val;
  int mark;                     /* local の境界を戻すための丈 */
  int exp;                      /* 1 なら輸出する (環境として子へ渡す) */
};

struct fun {
  char *name;
  int body;                     /* 節の索引 */
};

static char *src;
static int srclen;
static struct node *nd;
static int nnd, cnd;
static char **wtab;
static int nwt, cwt;
static char *sarena;            /* いまの塊 */
static int nsa, csa;
static struct rdir *rdt;
static int nrd, crd;
static struct var *vars;
static int nvar, cvar;
static struct fun *funs;
static int nfun, cfun;
static int nfundef;             /* 関数を定義した回数 (runstr が節を返してよいか) */

#define SETND(n, f, v) do { int t_ = (v); nd[n].f = t_; } while (0)

/* local の退避。関数に入るときの丈を覚え，出るときにここまで戻す。
 *
 * **変数表の丈を切り詰めるだけでは駄目である。** 関数の中の代入は
 * POSIX では既定で大域なので，local と宣言されたものだけを戻す
 * (configure の assign_opt が関数の中で大域変数を作る) */
struct loc {
  char *name;
  char *old;
  int existed;
  int exp;
};
static struct loc *locs;
static int nloc, cloc;

/* 位置パラメータ。pos[0] が $0，pos[1..nposn] が $1.. である。
 * set -- と関数の呼出しは新しい配列を作って差し替える (呼び手の配列は
 * そのまま残るので，戻すときは番地を戻すだけでよい) */
static char **pos;
static int nposn;               /* $# */
static int lastst;              /* $? */
static int tmpseq;              /* 一時ファイルの通し番号 */
static int exiting;             /* exit が呼ばれた */
static int exitst;
static int returning;           /* return が呼ばれた (関数か . を抜ける) */
static int retst;
static int infunc;              /* 関数と . の入れ子の深さ */
static int noexittrap;          /* exec とシグナルで終わるときは EXIT の trap を走らせない */
static int opt_e;               /* set -e */
static int opt_f;               /* set -f (経路展開をしない) */
static int opt_x;               /* set -x (簡単コマンドを展開後に標準エラーへ写す) */
static int noerr;               /* 0 より大きければ条件の中 (set -e を効かせない) */
static int lastsub;             /* 最後のコマンド置換の終了状態 */

/* break と continue (sh7)。loopskip は，まだ抜けていない繰返しの数である。
 * loopcont なら，最後の繰返しは抜けずに次の回へ進む */
static int loopdepth;           /* いま入っている繰返しの数 */
static int loopskip;
static int loopcont;

/* exit・return・break・continue で，いまの並びを走らせるのをやめる */
#define STOPPED (exiting || returning || loopskip)

/* 繰返しの本体を 1 回走らせた後に呼ぶ。繰返しを抜けるなら 1 */
static int loopend(void) {
  if (exiting || returning) return 1;
  if (loopskip == 0) return 0;
  loopskip = loopskip - 1;
  if (loopskip > 0) return 1;
  if (loopcont) { loopcont = 0; return 0; }
  return 1;
}

/* trap。添字はシグナルの番号 (Linux の番号。0 は EXIT)。0 は既定の
 * 動作，"" は無視，それ以外は動作の文字列 */
#define NSIG_ 32
static char *traps[NSIG_];

/* ---- 文字列の置き場 ---- */

static char *sdup(char *s, int n) {
  char *p;
  if (sarena == 0 || nsa + n + 1 > csa) {
    csa = (n + 1 > SCHUNK) ? n + 1 : SCHUNK;
    sarena = (char *)malloc((size_t)csa);
    if (sarena == 0) { fputs("sh7: out of memory\n", stderr); exit(2); }
    nsa = 0;
  }
  p = sarena + nsa;
  memcpy(p, s, (size_t)n);
  p[n] = 0;
  nsa = nsa + n + 1;
  return p;
}

static char *sdup0(char *s) { return sdup(s, (int)strlen(s)); }

/* ---- 変数 ---- */

static struct var *vfind(char *name) {
  int i;
  for (i = nvar - 1; i >= 0; i = i - 1)
    if (strcmp(vars[i].name, name) == 0) return &vars[i];
  return 0;
}

static char *vget(char *name) {
  struct var *v;
  v = vfind(name);
  if (v == 0 || v->val == 0) return "";
  return v->val;
}

static void vset(char *name, char *val) {
  struct var *v;
  v = vfind(name);
  if (v != 0) { v->val = sdup0(val); return; }
  vars = (struct var *)grow(vars, &cvar, nvar + 1, (int)sizeof *vars);
  vars[nvar].name = sdup0(name);
  vars[nvar].val = sdup0(val);
  vars[nvar].mark = 0;
  vars[nvar].exp = 0;
  nvar = nvar + 1;
}

/* 変数を消す。sh5 までは値を空にするだけだったが，それでは輸出の印が
 * 残り，空の値が環境として子へ渡ってしまう。**表から取り除く** */
static void vunset(char *name) {
  int i;
  for (i = nvar - 1; i >= 0; i = i - 1)
    if (strcmp(vars[i].name, name) == 0) break;
  if (i < 0) return;
  for (; i + 1 < nvar; i = i + 1) vars[i] = vars[i + 1];
  nvar = nvar - 1;
}

/* 輸出の印を付ける。値の無い名前は「値が無いまま輸出の印だけ持つ」
 * (val == 0)。値が入ったときに環境へ出る (POSIX の export NAME) */
static void vexport(char *name) {
  struct var *v;
  v = vfind(name);
  if (v == 0) {
    vset(name, "");
    v = vfind(name);
    v->val = 0;
  }
  v->exp = 1;
}

/* 退避しておいた状態へ戻す (local と前置の代入が使う) */
static void vrestore(char *name, int existed, char *val, int exp) {
  struct var *v;
  if (!existed) { vunset(name); return; }
  v = vfind(name);
  if (v == 0) { vset(name, ""); v = vfind(name); }
  v->val = val;
  v->exp = exp;
}

/* ---- 環境 ----
 *
 * 子へ渡す環境 ("NAME=値" の並び) を作る。器はカーネル (kernel31) の
 * 上限と同じ 32 KiB / 1024 語にしてある。argv と環境は同じ器を分け合う
 * ので，ここで収まっても spawn が E2BIG を返すことはありうる。
 * 文字列の置き場 (sarena) を使わないのは，外部コマンドを呼ぶたびに
 * 環境ぶんずつ減っていくからである */
#define NENVB 32768
#define NENVV 1024
static char envbuf[NENVB];
static char *envvec[NENVV + 1];

static char **buildenv(void) {
  int i;
  int n;
  int k;
  n = 0;
  k = 0;
  for (i = 0; i < nvar; i = i + 1) {
    int ln;
    int lv;
    if (!vars[i].exp || vars[i].val == 0) continue;
    ln = (int)strlen(vars[i].name);
    lv = (int)strlen(vars[i].val);
    if (k >= NENVV || n + ln + lv + 2 > NENVB) {
      fputs("sh7: environment too large\n", stderr);
      break;
    }
    envvec[k] = envbuf + n;
    memcpy(envbuf + n, vars[i].name, (size_t)ln);
    envbuf[n + ln] = '=';
    memcpy(envbuf + n + ln + 1, vars[i].val, (size_t)lv + 1);
    n = n + ln + lv + 2;
    k = k + 1;
  }
  envvec[k] = 0;
  return envvec;
}

/* 起動時に environ を変数表へ読み込み，輸出の印を付ける。
 * 名前として正しくないもの (例えば "1=x") は読み飛ばす */
static void importenv(void) {
  char **e;
  for (e = environ; e != 0 && *e != 0; e = e + 1) {
    char *eq;
    char *q;
    int ok;
    eq = strchr(*e, '=');
    if (eq == 0 || eq == *e) continue;
    ok = 1;
    for (q = *e; q < eq; q = q + 1) {
      int c;
      c = (int)(unsigned char)*q;
      if (!(c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
            || (q > *e && c >= '0' && c <= '9'))) { ok = 0; break; }
    }
    if (!ok) continue;
    {
      char *name;
      name = sdup(*e, (int)(eq - *e));
      vset(name, eq + 1);
      vfind(name)->exp = 1;
    }
  }
}

/* ---- 字句 ----
 *
 * 語は**引用符を付けたまま**切り出す。展開のときに引用の状態を追う
 * 必要があるからである (10.3)。
 */
static char *ip;                /* いま読んでいる位置 */
static char *tok;               /* 直前の語 (語のときだけ) */
static int toktype;             /* 0 = 語, それ以外は下の T_* */

#define T_WORD  0
#define T_EOF   1
#define T_SEMI  2               /* ; */
#define T_NL    3               /* 改行 */
#define T_PIPE  4               /* | */
#define T_ANDIF 5               /* && */
#define T_ORIF  6               /* || */
#define T_LP    7               /* ( */
#define T_RP    8               /* ) */
#define T_LB    9               /* { */
#define T_RB    10              /* } */
#define T_LT    11              /* < */
#define T_GT    12              /* > */
#define T_APP   13              /* >> */
#define T_HERE  14              /* << */
#define T_DSEMI 15              /* ;; */
#define T_IONUM 16              /* 数字の直後に < か > が来た */

static int ionum;

/* here-doc の本文は << を含む行の改行の後ろから読む (POSIX 2.7.4)。
 * << を読んだ時点では待ちに積み，字句が改行に来たところで積んだ順に
 * 本文を集めて rdt の語へ入れる。これで同じ行の後ろの語やリダイレクト
 * (`cat <<X > f`) も読める */
#define NHP 16
static int hprd[NHP];           /* 待っている here-doc の rdt の位置 */
static char *hpdelim[NHP];      /* その終端子 (引用を外したもの) */
static int hptab[NHP];          /* <<- なら 1 (行頭のタブを除く) */
static int nhp;

static int isblank2(int c) { return c == ' ' || c == '\t'; }

static int isname1(int c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}
static int isnamec(int c) { return isname1(c) || (c >= '0' && c <= '9'); }

/* here-doc の本文を 1 つ集める。ip は本文の頭にあり，終端子の行の
 * 後ろへ進める */
static char *heretext(char *delim, int tabs) {
  struct gbuf b;
  char *st;
  int n;
  int dl;
  b.p = 0; b.n = 0; b.cap = 0;
  gput(&b, "", 0);
  dl = (int)strlen(delim);
  for (;;) {
    if (*ip == 0) break;                    /* 終端子が見つからないまま尽きた */
    if (tabs) while (*ip == '\t') ip = ip + 1;
    st = ip;
    while (*ip && *ip != '\n') ip = ip + 1;
    n = (int)(ip - st);
    if (*ip == '\n') ip = ip + 1;
    if (n == dl && strncmp(st, delim, (size_t)dl) == 0) break;
    gput(&b, st, n);
    gput(&b, "\n", 1);
  }
  return b.p;
}

static void addrd(int type, int fd, char *w);

/* 改行を読んだ直後に，待っている here-doc の本文を集める */
static void herebodies(void) {
  int i;
  for (i = 0; i < nhp; i = i + 1) rdt[hprd[i]].word = heretext(hpdelim[i], hptab[i]);
  nhp = 0;
}

/* 次の語 / 記号を取る */
static void lex(void) {
  char *st;
  int q;
  int c;

  for (;;) {
    while (isblank2(*ip)) ip = ip + 1;
    if (*ip == '\\' && ip[1] == '\n') { ip = ip + 2; continue; }
    if (*ip == '#') { while (*ip && *ip != '\n') ip = ip + 1; continue; }
    break;
  }
  if (*ip == 0) { toktype = T_EOF; return; }
  c = *ip;
  if (c == '\n') { ip = ip + 1; if (nhp > 0) herebodies(); toktype = T_NL; return; }
  if (c == ';') {
    if (ip[1] == ';') { ip = ip + 2; toktype = T_DSEMI; return; }
    ip = ip + 1; toktype = T_SEMI; return;
  }
  if (c == '|') {
    if (ip[1] == '|') { ip = ip + 2; toktype = T_ORIF; return; }
    ip = ip + 1; toktype = T_PIPE; return;
  }
  if (c == '&') {
    if (ip[1] == '&') { ip = ip + 2; toktype = T_ANDIF; return; }
    ip = ip + 1; toktype = T_SEMI; return;      /* 単独の & は ; と同じ */
  }
  if (c == '(') { ip = ip + 1; toktype = T_LP; return; }
  if (c == ')') { ip = ip + 1; toktype = T_RP; return; }
  if (c == '<') { ip = ip + 1; toktype = T_LT; return; }
  if (c == '>') {
    if (ip[1] == '>') { ip = ip + 2; toktype = T_APP; return; }
    ip = ip + 1; toktype = T_GT; return;
  }

  /* 語。引用符は付けたまま取り込む */
  st = ip;
  q = 0;
  for (;;) {
    c = *ip;
    if (c == 0) break;
    if (q == 0) {
      if (isblank2(c) || c == '\n' || c == ';' || c == '&' || c == '|'
          || c == '<' || c == '>' || c == '(' || c == ')') break;
    }
    if (c == '\\' && ip[1] && q != '\'') { ip = ip + 2; continue; }
    if (q == 0 && (c == '\'' || c == '"')) { q = c; ip = ip + 1; continue; }
    if (q != 0 && c == q) { q = 0; ip = ip + 1; continue; }
    /* $( ... ) と ` ... ` の中は括弧の対応を数えてまとめて取る */
    if (q != '\'' && c == '$' && ip[1] == '(') {
      int d;
      d = 0;
      ip = ip + 1;
      for (;;) {
        if (*ip == 0) break;
        if (*ip == '(') d = d + 1;
        if (*ip == ')') { d = d - 1; if (d == 0) { ip = ip + 1; break; } }
        ip = ip + 1;
      }
      continue;
    }
    if (q != '\'' && c == '`') {
      ip = ip + 1;
      while (*ip && *ip != '`') {
        if (*ip == '\\' && ip[1]) ip = ip + 1;
        ip = ip + 1;
      }
      if (*ip) ip = ip + 1;
      continue;
    }
    if (q != '\'' && c == '$' && ip[1] == '{') {
      int d;
      d = 0;
      ip = ip + 1;
      for (;;) {
        if (*ip == 0) break;
        if (*ip == '{') d = d + 1;
        if (*ip == '}') { d = d - 1; if (d == 0) { ip = ip + 1; break; } }
        ip = ip + 1;
      }
      continue;
    }
    ip = ip + 1;
  }
  tok = sdup(st, (int)(ip - st));
  toktype = T_WORD;
  /* "2>" のような fd 付きリダイレクト */
  if ((*ip == '>' || *ip == '<') && tok[0] >= '0' && tok[0] <= '9'
      && tok[1] == 0) {
    ionum = tok[0] - '0';
    toktype = T_IONUM;
  }
}

/* 先読み 1 個ぶんの巻き戻し */
static char *savedip;
static char *savedtok;
static int savedtype;
static int savednhp;
/* 先読みが改行で here-doc の本文を集めていても，巻き戻せば待ちに戻り，
 * 次にその改行を読んだときに同じ本文を集め直す */
static void lmark(void) { savedip = ip; savedtok = tok; savedtype = toktype; savednhp = nhp; }
static void lback(void) { ip = savedip; tok = savedtok; toktype = savedtype; nhp = savednhp; }

/* ---- 構文解析 (再帰下降) ----
 *
 * list     := and_or ((';' | '\n') and_or)*
 * and_or   := pipeline (('&&' | '||') pipeline)*
 * pipeline := command ('|' command)*
 * command  := simple | if | while | until | for | case | '{' list '}' | funcdef
 */

static int p_list(void);

static int newnode(int kind) {
  int n;
  nd = (struct node *)grow(nd, &cnd, nnd + 1, (int)sizeof *nd);
  n = nnd;
  nnd = nnd + 1;
  nd[n].kind = kind;
  nd[n].a = -1; nd[n].b = -1; nd[n].c = -1;
  nd[n].w0 = nwt; nd[n].wn = 0;
  nd[n].r0 = nrd; nd[n].rn = 0;
  nd[n].next = -1;
  return n;
}

static void addword(char *w) {
  wtab = (char **)grow(wtab, &cwt, nwt + 1, (int)sizeof *wtab);
  wtab[nwt] = w;
  nwt = nwt + 1;
}

static void addrd(int type, int fd, char *w) {
  rdt = (struct rdir *)grow(rdt, &crd, nrd + 1, (int)sizeof *rdt);
  rdt[nrd].type = type;
  rdt[nrd].fd = fd;
  rdt[nrd].word = w;
  nrd = nrd + 1;
}

/* 改行と ; を読み飛ばす */
static void skipnl(void) {
  while (toktype == T_NL || toktype == T_SEMI) lex();
}

static int iskw(char *s) {
  return toktype == T_WORD && strcmp(tok, s) == 0;
}

/* 「並びを終わらせる語」。**if / while / for / case は入らない** ——
 * それらは命令を**始める**語なので，並びの途中に出てきたら次の命令で
 * ある。ここを混ぜると for opt do ... case ... esac ... done の case で
 * 並びが切れて "expected done" になる (実際になった) */
static int isterm(char *s) {
  return strcmp(s, "then") == 0 || strcmp(s, "elif") == 0
      || strcmp(s, "else") == 0 || strcmp(s, "fi") == 0
      || strcmp(s, "do") == 0 || strcmp(s, "done") == 0
      || strcmp(s, "esac") == 0 || strcmp(s, "}") == 0
      || strcmp(s, "in") == 0;
}

/* 「命令の名前にはならない語」。始める語も終わらせる語も含む */
static int isreserved(char *s) {
  return strcmp(s, "if") == 0 || strcmp(s, "then") == 0
      || strcmp(s, "elif") == 0 || strcmp(s, "else") == 0
      || strcmp(s, "fi") == 0 || strcmp(s, "while") == 0
      || strcmp(s, "until") == 0 || strcmp(s, "do") == 0
      || strcmp(s, "done") == 0 || strcmp(s, "for") == 0
      || strcmp(s, "in") == 0 || strcmp(s, "case") == 0
      || strcmp(s, "esac") == 0 || strcmp(s, "}") == 0;
}

/* 誤りの位置を行番号で出す。ip が脚本の中にあるときだけ数える
 * (eval や関数の本体は別の器なので数えられない) */
static int curline(void) {
  char *q;
  int n;
  if (src == 0 || ip < src || ip > src + srclen) return 0;
  n = 1;
  for (q = src; q < ip && *q; q = q + 1) if (*q == '\n') n = n + 1;
  return n;
}

static void syerr(char *what) {
  int ln;
  ln = curline();
  if (ln > 0) fprintf(stderr, "sh2: %d: syntax error: %s\n", ln, what);
  else fprintf(stderr, "sh2: syntax error: %s\n", what);
  if (toktype == T_WORD) fprintf(stderr, "sh2:   near word '%s'\n", tok);
  exit(2);
}

static void expect(char *s) {
  if (!iskw(s)) {
    char b[64];
    sprintf(b, "expected %s", s);
    syerr(b);
  }
  lex();
}

/* リダイレクトを 1 つ読む。読んだら 1 */
static int p_redir(int *rn) {
  int fd;
  int type;
  fd = -1;
  if (toktype == T_IONUM) { fd = ionum; lex(); }
  if (toktype == T_LT) {
    if (ip[0] == '<') {         /* << (字句が < を 2 つに割っている) */
      int tabs;
      int quoted;
      char *d;
      char *o;
      char *w;
      ip = ip + 1;
      tabs = 0;
      if (*ip == '-') { tabs = 1; ip = ip + 1; }
      lex();
      if (toktype != T_WORD) syerr("here-doc delimiter");
      /* 終端子の引用を外す。どこかが引用されていれば本文を展開しない */
      quoted = 0;
      d = sdup0(tok);
      o = d;
      for (w = tok; *w; w = w + 1) {
        if (*w == '\'' || *w == '"') { quoted = 1; continue; }
        if (*w == '\\' && w[1]) { quoted = 1; w = w + 1; }
        *o = *w;
        o = o + 1;
      }
      *o = 0;
      if (nhp >= NHP) syerr("too many here-docs");
      hprd[nhp] = nrd;
      hpdelim[nhp] = d;
      hptab[nhp] = tabs;
      nhp = nhp + 1;
      addrd(quoted ? R_HEREQ : R_HERE, fd < 0 ? 0 : fd, sdup0(""));
      lex();
      *rn = *rn + 1;
      return 1;
    }
    type = R_IN;
  } else if (toktype == T_GT) {
    type = R_OUT;
  } else if (toktype == T_APP) {
    type = R_APP;
  } else {
    if (fd >= 0) syerr("redirect fd");
    return 0;
  }
  /* N>&M / N<&M。lex は単独の & を T_SEMI にするので，字句より前の
   * 生の文字を見て判断する */
  if (*ip == '&') {
    ip = ip + 1;
    lex();
    if (fd < 0) fd = (type == R_IN) ? 0 : 1;
    addrd(R_DUP, fd, (toktype == T_WORD) ? tok : sdup0("1"));
    lex();
    *rn = *rn + 1;
    return 1;
  }
  lex();
  if (toktype != T_WORD) syerr("redirect target");
  if (fd < 0) fd = (type == R_IN) ? 0 : 1;
  /* 2>file は標準エラーのつなぎ替えである。kernel21 の spawn2 が
   * これを受ける (docs/stage016-os.md 10.5) */
  if (fd == 2 && type == R_OUT) addrd(R_ERR, 2, tok);
  else if (fd == 2 && type == R_APP) addrd(R_ERRAPP, 2, tok);
  else addrd(type, fd, tok);
  lex();
  *rn = *rn + 1;
  return 1;
}

static int p_simple(void) {
  int n;
  int rn;
  n = newnode(N_SIMPLE);
  rn = 0;
  for (;;) {
    if (p_redir(&rn)) continue;
    if (toktype != T_WORD) break;
    if (nd[n].wn == 0 && isreserved(tok)) break;
    addword(tok);
    nd[n].wn = nd[n].wn + 1;
    lex();
  }
  nd[n].rn = rn;
  if (nd[n].wn == 0 && rn == 0) return -1;
  return n;
}

static int p_if(void) {
  int n;
  int c;
  n = newnode(N_IF);
  lex();                        /* if */
  SETND(n, a, p_list());           /* 条件 */
  expect("then");
  SETND(n, b, p_list());           /* then 側 */
  if (iskw("elif")) {
    /* elif は「else の中に if がある」ものとして扱う */
    SETND(n, c, p_if());
    return n;
  }
  if (iskw("else")) {
    lex();
    SETND(n, c, p_list());
  }
  if (iskw("fi")) { lex(); return n; }
  /* elif から来た場合は fi を親が食う */
  c = 0;
  (void)c;
  return n;
}

static int p_while(int kind) {
  int n;
  n = newnode(kind);
  lex();                        /* while / until */
  SETND(n, a, p_list());
  expect("do");
  SETND(n, b, p_list());
  expect("done");
  return n;
}

static int p_for(void) {
  int n;
  n = newnode(N_FOR);
  lex();                        /* for */
  if (toktype != T_WORD) syerr("for");
  addword(tok);                 /* 変数名 (w0) */
  nd[n].wn = 1;
  lex();
  skipnl();
  if (iskw("in")) {
    lex();
    while (toktype == T_WORD && !isreserved(tok)) {
      addword(tok);
      nd[n].wn = nd[n].wn + 1;
      lex();
    }
  } else {
    /* in が無ければ位置パラメータを回す。"$@" を 1 語として入れておく */
    addword(sdup0("\"$@\""));
    nd[n].wn = nd[n].wn + 1;
  }
  skipnl();
  expect("do");
  SETND(n, b, p_list());
  expect("done");
  return n;
}

static int p_case(void) {
  int n;
  int it;
  int prev;
  n = newnode(N_CASE);
  lex();                        /* case */
  if (toktype != T_WORD) syerr("case");
  addword(tok);                 /* 対象の語 */
  nd[n].wn = 1;
  lex();
  skipnl();
  expect("in");
  skipnl();
  prev = -1;
  while (!iskw("esac") && toktype != T_EOF) {
    it = newnode(N_CASEIT);
    if (toktype == T_LP) lex();         /* 省略できる ( */
    for (;;) {
      if (toktype != T_WORD) break;
      addword(tok);
      nd[it].wn = nd[it].wn + 1;
      lex();
      if (toktype == T_PIPE) { lex(); continue; }
      break;
    }
    if (toktype != T_RP) syerr("case pattern");
    lex();
    skipnl();
    if (!iskw("esac") && toktype != T_DSEMI)
      SETND(it, a, p_list());
    if (toktype == T_DSEMI) lex();
    skipnl();
    if (prev < 0) nd[n].a = it; else nd[prev].next = it;
    prev = it;
  }
  expect("esac");
  return n;
}

/* 複合コマンドの後ろに付くリダイレクトを読み取る。
 * **case や if にも付く** —— configure の 611 行目が
 *   case $source_path in ... esac >>config.mak
 * である。簡単コマンドだけ見ていると，ここの出力が端末へ漏れる
 * (実際に TOPSRC= の行が config.mak に入らなかった) */
static void trailrd(int n) {
  int rn;
  int r0;
  r0 = nrd;
  rn = 0;
  while (p_redir(&rn)) ;
  if (rn > 0) { nd[n].r0 = r0; nd[n].rn = rn; }
}

static int p_command(void) {
  int n;
  int rn;

  skipnl();
  if (toktype == T_EOF) return -1;
  if (iskw("if")) { n = p_if(); trailrd(n); return n; }
  if (iskw("while")) { n = p_while(N_WHILE); trailrd(n); return n; }
  if (iskw("until")) { n = p_while(N_UNTIL); trailrd(n); return n; }
  if (iskw("for")) { n = p_for(); trailrd(n); return n; }
  if (iskw("case")) { n = p_case(); trailrd(n); return n; }
  if (iskw("!")) { lex(); n = newnode(N_NOT); SETND(n, a, p_command()); return n; }
  if (toktype == T_WORD && strcmp(tok, "{") == 0) {
    lex();
    n = newnode(N_GROUP);
    SETND(n, a, p_list());
    expect("}");
    /* 本体のリダイレクトが先に表へ積まれるので，r0 は本体を読んだ後で
     * 決める (sh5 は newnode の時の r0 のままで，本体の最初のリダイレクト
     * を群のものとして当てていた) */
    trailrd(n);
    return n;
  }
  if (toktype == T_LP) {
    /* サブシェル。中の変数・cd・exit などを外へ漏らさない (runsub) */
    lex();
    n = newnode(N_SUBSHELL);
    SETND(n, a, p_list());
    if (toktype != T_RP) syerr(")");
    lex();
    trailrd(n);
    return n;
  }
  /* 関数定義か? name () { ... } */
  if (toktype == T_WORD && isname1((int)(unsigned char)tok[0])) {
    lmark();
    {
      char *nm;
      nm = tok;
      lex();
      if (toktype == T_LP) {
        lex();
        if (toktype == T_RP) {
          lex();
          skipnl();
          n = newnode(N_FUNC);
          addword(nm);
          nd[n].wn = 1;
          SETND(n, a, p_command());
          return n;
        }
      }
      lback();
    }
  }
  return p_simple();
}

static int p_pipeline(void) {
  int n;
  int l;
  l = p_command();
  if (l < 0) return -1;
  while (toktype == T_PIPE) {
    lex();
    skipnl();
    n = newnode(N_PIPE);
    nd[n].a = l;
    SETND(n, b, p_command());
    l = n;
  }
  return l;
}

static int p_andor(void) {
  int n;
  int l;
  l = p_pipeline();
  if (l < 0) return -1;
  for (;;) {
    if (toktype == T_ANDIF) {
      lex(); skipnl();
      n = newnode(N_AND);
    } else if (toktype == T_ORIF) {
      lex(); skipnl();
      n = newnode(N_OR);
    } else {
      break;
    }
    nd[n].a = l;
    SETND(n, b, p_pipeline());
    l = n;
  }
  return l;
}

static int p_list(void) {
  int n;
  int l;
  skipnl();
  l = p_andor();
  if (l < 0) return -1;
  for (;;) {
    if (toktype != T_SEMI && toktype != T_NL) break;
    while (toktype == T_SEMI || toktype == T_NL) lex();
    if (toktype == T_EOF) break;
    if (toktype == T_WORD && isterm(tok)) break;
    if (toktype == T_RP || toktype == T_DSEMI) break;
    n = newnode(N_SEQ);
    nd[n].a = l;
    SETND(n, b, p_andor());
    if (nd[n].b < 0) { nnd = nnd - 1; break; }
    l = n;
  }
  return l;
}

/* ---- 語の展開 ----
 *
 * POSIX の順序を守る (10.3)。
 *   1. パラメータ展開  2. コマンド置換  3. 語分割  4. 引用の除去
 *
 * 3 が適用されるのは**引用の外から来た部分だけ**である。"$1" は切らないが
 * $1 は切る。したがって展開しながら「この文字は引用の中から来たか」を
 * 対で持ち歩く (ebuf と eqf)。
 */
/* here-doc の本文を展開するときは，引用符を**文字として**扱う。
 * POSIX では終端子が引用されていなければ $ と ` と \ だけが特別で，
 * ' と " は素の文字である */
static int noquote;

/* この語に引用が現れたか。**引用のあった空語は 1 個の空引数になる。**
 * "$CC" で CC が未設定なら「空の引数が 1 つ」であって「引数なし」では
 * ない。ここを落とすと test -n "$CC" が test -n になり，引数 1 個の
 * test として**真になってしまう** (configure 57 行目でこれに遭遇した) */
static int wquoted;

/* この語で "$@" を展開したか。**"$@" は位置パラメータが無ければ
 * 0 個の語になる** (POSIX の特例)。"$X" が空なら 1 個の空語なので，
 * 両者を分けて扱う必要がある */
static int sawat;

static char *ebuf;
/* 1 文字ごとの出所 (sh7)。Q_EXP は引用の外の展開で，IFS で切る。Q_WORD は引用の外に
 * 直に書かれた字で，切らないがメタ文字としては働く。Q_ARG と Q_ARGQ は $@ の
 * 引数の間で，必ず切る。Q_ARGQ ("$@") は空の引数も 1 語にする */
#define Q_EXP   0
#define Q_QUOTE 1
#define Q_WORD  2
#define Q_ARG   3
#define Q_ARGQ  4
static char *eqf;
static int elen, cbuf;

static char **argv_;
static int argc_, carg;

/* argv_ の終わりに 1 語足す */
static void argpush(char *w) {
  argv_ = (char **)grow(argv_, &carg, argc_ + 2, (int)sizeof *argv_);
  argv_[argc_] = w;
  argc_ = argc_ + 1;
}

static int runtree(int n);      /* 前方宣言 */
static int runstr(char *s);
static int patmatch(char *pat, char *s);
static void expandfrag(char *w, int q0);
static int tool(int ac, char **av, int *st);
static int builtin(int ac, char **av, int *st);
static int isknown(char *c);

/* IFS の値。未設定なら空白・タブ・改行 */
static char *getifs(void) {
  struct var *v;
  v = vfind("IFS");
  return v == 0 || v->val == 0 ? " \t\n" : v->val;
}

static void eput(int c, int q) {
  if (elen + 2 > cbuf) {
    int c2;
    c2 = cbuf;
    ebuf = (char *)grow(ebuf, &c2, elen + 2, 1);
    eqf = (char *)grow(eqf, &cbuf, elen + 2, 1);
  }
  ebuf[elen] = (char)c;
  eqf[elen] = (char)q;
  elen = elen + 1;
}

static void eputs(char *s, int q) {
  while (*s) { eput((int)(unsigned char)*s, q); s = s + 1; }
}

/* 一時ファイルの名前を作る */
/* 一時ファイルの名前。stone では根に，ホストでは /tmp に置く (ホストでは
 * 根に書けるとは限らない)。どちらもプロセス番号を入れ，台本から呼んだ
 * 入れ子の sh6 と名前が重ならないようにする */
static void tmpname(char *out) {
  tmpseq = tmpseq + 1;
#ifdef SH_HOST
  sprintf(out, "/tmp/sh6.%d.%d", (int)getpid(), tmpseq);
#else
  sprintf(out, "/tmp.sh6.%d.%d", getpid(), tmpseq);
#endif
}

/* 中身をすべて読んで返す (末尾の改行は落とす) */
static char *slurpfile(char *path, int strip) {
  int fd;
  struct gbuf b;
  fd = open(path, O_RDONLY);
  if (fd < 0) return sdup0("");
  b.p = 0; b.n = 0; b.cap = 0;
  gread(&b, fd);
  close(fd);
  if (strip) while (b.n > 0 && b.p[b.n - 1] == '\n') b.n = b.n - 1;
  b.p[b.n] = 0;
  return b.p;
}

/* 入出力の行き先。**カーネルに dup2 が無い**ので，fd を差し替える代わりに
 * 「いまの行き先」を保持する。
 *
 * 外部コマンドは spawnf(path, argv, in, out, err, envp, flags) がファイル名
 * を受けるのでそのまま渡せる。組込みは outs()・errs() を通して書き，ここを
 * 見て振り分ける。
 *
 * 標準出力と標準エラーの行き先は，つなぎ替えた先の名前か，シェル自身の
 * fd 1・fd 2 (継いだもの) のどちらかである (sh6。11.5)。`2>&1` は標準
 * エラーを標準出力と同じ先にし，`>&2` はその逆である。
 *
 * **つなぎ替えた先は，つなぎ替えた時に作るか切り詰めておき，その後は
 * 追記だけで書く。** 外部コマンドにも追記 (SPAWN_OAPP・SPAWN_EAPP) で渡す。
 * sh5 は「最初に書いた者が切り詰める」としていたので，`{ cmd; echo; } > f`
 * のように外部コマンドが先に書くと組込みが切り詰め直し，`: > f` では
 * ファイルが作られなかった。同じ名前を out と err に渡しても，書くたびに
 * 終わりへ足すので混ざらない (> f 2>&1) */
static char *curout;            /* 0 なら curofd (継いだ fd) */
static int curofd = 1;          /* curout が 0 のとき，1 か 2 */
static char *curin;             /* 0 なら標準入力 */
/* curin のどこまでを read が読んだか。つなぎ替えのたびに新しい器を
 * 作り，iosave・iorestore は器の番地を戻す (値は戻さない)。
 * `while read l; do ...; done < f` では 1 回当てたつなぎ替えの器を
 * 中の read が順に進めるので，行ごとに先へ進む */
static long *curinpos;
/* 組込みの誤り出力の行き先。**外部コマンドは spawn2 が受けるが，
 * 組込みは自分で振り分けないと 2>/dev/null が有効にならない** (実際に
 * cat の「開けない」が漏れた) */
static char *curerr;            /* 0 なら curefd (継いだ fd) */
static int curefd = 2;          /* curerr が 0 のとき，1 か 2 */

/* 入力を name につなぎ替え，読んだ位置を 0 から数え直す */
static void setin(char *name) {
  curin = name;
  curinpos = (long *)malloc(sizeof *curinpos);
  if (curinpos == 0) { fputs("sh7: out of memory\n", stderr); exit(2); }
  *curinpos = 0;
}

/* fd 3〜9 の行き先 (sh7)。kind は 0 が閉じている，1 が入力，2 が出力。ほかは
 * fd 0〜2 の変数と同じ意味である (名前が 0 なら継いだ fd) */
struct strm {
  int kind;
  char *name;
  int ofd;                      /* 出力で name が 0 のとき，1 か 2 */
  long *inpos;
};
static struct strm xfd[10];

/* 行き先の退避と復元。リダイレクトは付いた命令の間だけ有効である */
struct iost {
  char *in;
  long *inpos;
  char *out;
  int ofd;
  char *err;
  int efd;
  struct strm x[10];
  int nhd;                      /* 退避した時の here-doc の一時ファイルの数 */
};

/* here-doc の本文を置いた一時ファイル。つなぎ替えを戻す時 (iorestore) に，
 * 退避した後に作ったものを消す */
static char **hdtab;
static int nhd, chd;

static void hdpush(char *name) {
  hdtab = (char **)grow(hdtab, &chd, nhd + 1, (int)sizeof *hdtab);
  hdtab[nhd] = name;
  nhd = nhd + 1;
}

static void iosave(struct iost *t) {
  t->in = curin; t->inpos = curinpos; t->out = curout; t->ofd = curofd;
  t->err = curerr; t->efd = curefd;
  memcpy(t->x, xfd, sizeof xfd);
  t->nhd = nhd;
}

/* mask に桁の立つ fd だけを戻す (sh7)。命令に付いた付け替えが触れた fd だけを戻せば，
 * 中の exec が替えたほかの fd は残る (Unix のシェルと同じ) */
static void iorestorem(struct iost *t, int mask) {
  int i;
  if (mask & 1) { curin = t->in; curinpos = t->inpos; }
  if (mask & 2) { curout = t->out; curofd = t->ofd; }
  if (mask & 4) { curerr = t->err; curefd = t->efd; }
  for (i = 3; i < 10; i = i + 1) if (mask & (1 << i)) xfd[i] = t->x[i];
  while (nhd > t->nhd) {
    nhd = nhd - 1;
    unlink(hdtab[nhd]);
  }
}

static void iorestore(struct iost *t) { iorestorem(t, 1023); }

/* 付け替えの並びが触れる fd */
static int rdmask(int r0, int rn) {
  int i;
  int m;
  m = 0;
  for (i = 0; i < rn; i = i + 1) m = m | (1 << rdt[r0 + i].fd);
  return m;
}

/* つなぎ替えの先を作る (app が 0 なら切り詰める)。作れなければ -1 */
static int prepout(char *name, int app) {
  int fd;
  fd = open(name, O_WRONLY | O_CREAT | (app ? 0 : O_TRUNC), 0666);
  if (fd < 0) return -1;
  close(fd);
  return 0;
}

/* 名前のファイルの終わりへ n バイト足す */
static void appendto(char *name, char *s, int n) {
  int fd;
  fd = open(name, O_WRONLY | O_CREAT, 0666);
  if (fd < 0) return;
  lseek(fd, 0, 2);
  write(fd, s, (size_t)n);
  close(fd);
}

/* シェル自身の fd 1・fd 2 へ書く。fd 2 へ書く前に標準出力を流しておく
 * (同じ先を指していると順序が入れ替わる) */
static void tofd(int fd, char *s, int n) {
  if (fd == 1) { fwrite(s, 1, (size_t)n, stdout); return; }
  fflush(stdout);
  fwrite(s, 1, (size_t)n, stderr);
}

/* 組込みの出力 (長さつき) */
static void outsn(char *s, int n) {
  if (curout == 0) tofd(curofd, s, n);
  else appendto(curout, s, n);
}

/* 組込みの出力 */
static void outs(char *s) {
  outsn(s, (int)strlen(s));
}

/* 組込みの誤り出力 */
static void errs(char *s) {
  if (curerr == 0) tofd(curefd, s, (int)strlen(s));
  else appendto(curerr, s, (int)strlen(s));
}

/* ---- サブシェル (11.7) ----
 *
 * カーネルは fork を持たないので，( ) と $( ) は同じプロセスの中で
 * 走らせ，抜けるときにシェルの状態を入る前へ戻す。戻すのは変数・
 * 関数・local の退避・位置パラメータ・set の選択肢・trap・作業
 * ディレクトリ・入出力の行き先である。中の exit と return はサブ
 * シェルだけを終える。$$ は親と同じ値のままである (POSIX)。
 *
 * trap は無視 ('') でないものを既定へ戻して入る。サブシェルの中で
 * 置いた EXIT の trap は，サブシェルを抜けるときに走る */
struct shst {
  struct var *vars;
  int nvar;
  struct fun *funs;
  int nfun;
  struct loc *locs;
  int nloc;
  char **pos;
  int nposn;
  int opt_e;
  int opt_x;
  int opt_f;
  char *traps[NSIG_];
  char cwd[1024];
  int cwdok;
  struct iost io;
};

static void subenter(struct shst *t);
static int subleave(struct shst *t, int st);

/* コマンド置換: 中身を一時ファイルへ流して読み戻す (9.3)。
 *
 * **展開の途中から実行へ降りるので，展開の器を退避する。** ebuf は
 * 呼び手 (expand1) が組み立てている最中であり，argv_ も呼び手
 * (runsimple) が積んでいる最中である。中で走るコマンドがそれらを
 * 使い回すので，保存しないと外側の語が壊れる。
 *
 * 最初これを忘れて `echo cmd=$(echo sub)` が "sub subsub" になった。 */
static char *cmdsub(char *body) {
  char tn[64];
  char *sbuf;
  char *sqf;
  char **sav;
  char *res;
  struct iost io;
  int sl;
  int sac;
  int svnq;
  int svwq;
  int svat;
  int i;

  /* here-doc の本文の中の置換でも，命令の側は普通に引用を読む */
  svnq = noquote;
  svwq = wquoted;
  svat = sawat;
  noquote = 0;
  /* 展開の器を退避 */
  sl = elen;
  sbuf = (char *)malloc((size_t)sl + 1);
  sqf = (char *)malloc((size_t)sl + 1);
  sac = argc_;
  sav = (char **)malloc(((size_t)sac + 1) * sizeof *sav);
  if (sbuf == 0 || sqf == 0 || sav == 0) { fputs("sh7: out of memory\n", stderr); exit(2); }
  for (i = 0; i < sl; i = i + 1) { sbuf[i] = ebuf[i]; sqf[i] = eqf[i]; }
  for (i = 0; i < sac; i = i + 1) sav[i] = argv_[i];

  tmpname(tn);
  iosave(&io);
  prepout(tn, 0);
  curout = sdup0(tn);
  {
    /* 中はサブシェルである (11.7)。中の exit や代入は外へ漏れない */
    struct shst t;
    int st;
    subenter(&t);
    st = runstr(body);
    lastsub = subleave(&t, st);
  }
  iorestore(&io);
  res = slurpfile(tn, 1);
  unlink(tn);

  /* 戻す */
  noquote = svnq;
  wquoted = svwq;
  sawat = svat;
  elen = 0;
  for (i = 0; i < sl; i = i + 1) eput((int)(unsigned char)sbuf[i], sqf[i]);
  argc_ = 0;
  for (i = 0; i < sac; i = i + 1) argpush(sav[i]);
  free(sbuf);
  free(sqf);
  free(sav);
  return res;
}

/* w をパターンとして展開する (case と ${V#...} など)。引用した字と，引用の中の展開から
 * 来た字は，そのものにだけ合うように \\ を前に置く。展開の器は呼ぶ前のまま残す */
static char *expandpat(char *w) {
  char *sb;
  char *sq;
  char *o;
  int sl;
  int i;
  int n;
  int swq;
  int sat;
  sl = elen;
  sb = sdup(ebuf, sl);
  sq = sdup(eqf, sl);
  swq = wquoted;
  sat = sawat;
  elen = 0;
  expandfrag(w, 2);
  o = (char *)malloc((size_t)elen * 2 + 1);
  if (o == 0) { fputs("sh7: out of memory\n", stderr); exit(2); }
  n = 0;
  for (i = 0; i < elen; i = i + 1) {
    if (eqf[i] == Q_QUOTE && strchr("*?[]\\", ebuf[i]) != 0) { o[n] = '\\'; n = n + 1; }
    o[n] = ebuf[i];
    n = n + 1;
  }
  o[n] = 0;
  elen = 0;
  for (i = 0; i < sl; i = i + 1) eput((int)(unsigned char)sb[i], sq[i]);
  wquoted = swq;
  sawat = sat;
  return o;
}

/* ${NAME} の中身を処理する。s は '{' の次から '}' の手前まで */
static char *itos(int v);

static void expandbrace(char *s, int n, int q) {
  char name[128];
  int i;
  int op;
  int opl;
  char *val;
  char *arg;
  char *e;

  int colon;                    /* :- のように : が付いた (空も無いとみなす) */
  int isset;                    /* 名前に値があるか (空でもよい) */
  int len;                      /* ${#名前} */

  /* ${#名前} は長さ。${#} だけなら $# である */
  len = 0;
  if (n >= 2 && s[0] == '#'
      && (isnamec((int)(unsigned char)s[1]) || s[1] == '@' || s[1] == '*'
          || s[1] == '?' || s[1] == '$' || s[1] == '#')) {
    len = 1;
    s = s + 1;
    n = n - 1;
  }

  /* 演算子 (#, ##, %, %%, -, =, ?, +，と : の付いた形) を探す。名前は
   * 英数字と _ か，特殊パラメータ 1 文字 (# ? * @ $) */
  i = 0;
  if (n > 0 && (s[0] == '#' || s[0] == '?' || s[0] == '*' || s[0] == '@'
                || s[0] == '$')) {
    i = 1;
  } else {
    while (i < n && isnamec((int)(unsigned char)s[i])) i = i + 1;
  }
  if (i > 127) i = 127;
  memcpy(name, s, (size_t)i);
  name[i] = 0;

  op = 0;
  opl = 0;
  colon = 0;
  arg = "";
  if (i < n && !len) {
    if (s[i] == ':' && i + 1 < n && strchr("-=?+", s[i + 1]) != 0) {
      op = s[i + 1]; opl = 2; colon = 1;
    }
    else if (strchr("-=?+", s[i]) != 0) { op = s[i]; opl = 1; }
    else if (s[i] == '#' && i + 1 < n && s[i + 1] == '#') { op = 'H'; opl = 2; }
    else if (s[i] == '%' && i + 1 < n && s[i + 1] == '%') { op = 'P'; opl = 2; }
    else if (s[i] == '#') { op = 'h'; opl = 1; }
    else if (s[i] == '%') { op = 'p'; opl = 1; }
    if (op != 0) {
      arg = sdup(s + i + opl, n - i - opl);
    }
  }

  /* 名前の値を取る */
  isset = 1;
  if (strcmp(name, "$") == 0) {
    val = itos((int)getpid());
  } else if (strcmp(name, "#") == 0) {
    char nb[16];
    sprintf(nb, "%d", nposn);
    val = sdup0(nb);
  } else if (strcmp(name, "?") == 0) {
    char nb[16];
    sprintf(nb, "%d", lastst);
    val = sdup0(nb);
  } else if (name[0] >= '0' && name[0] <= '9') {
    int k;
    k = atoi(name);
    isset = (k <= nposn && pos[k] != 0);
    val = isset ? pos[k] : "";
  } else if (strcmp(name, "*") == 0 || strcmp(name, "@") == 0) {
    isset = nposn > 0;
    val = "";
  } else {
    struct var *v;
    v = vfind(name);
    isset = (v != 0 && v->val != 0);
    val = isset ? v->val : "";
  }

  if (len) {
    if (strcmp(name, "*") == 0 || strcmp(name, "@") == 0) val = itos(nposn);
    else val = itos((int)strlen(val));
    eputs(val, q);
    return;
  }

  /* 演算子を当てる。: が付けば「空」も「無い」とみなす */
  if (op == '-') {              /* ${V-既定} ${V:-既定} */
    /* 既定は名前ではなく**語**である。$(...) や ${...} が入れ子で
     * 現れうるので断片として展開する (configure 69 行目の
     * ${2:-${1%%=*}} がこれ) */
    if (!isset || (colon && val[0] == 0)) { expandfrag(arg, q); return; }
  } else if (op == '+') {       /* ${V+代わり} ${V:+代わり} */
    if (isset && !(colon && val[0] == 0)) expandfrag(arg, q);
    return;
  } else if (op == '?') {       /* ${V?誤り} ${V:?誤り} */
    if (!isset || (colon && val[0] == 0)) {
      char *msg;
      int sl;
      char *sb;
      char *sq;
      int i2;
      sl = elen;
      sb = sdup(ebuf, sl);
      sq = sdup(eqf, sl);
      elen = 0;
      expandfrag(arg, 0);
      msg = sdup(ebuf, elen);
      elen = 0;
      for (i2 = 0; i2 < sl; i2 = i2 + 1) eput((int)(unsigned char)sb[i2], sq[i2]);
      if (msg[0] == 0) msg = colon ? "parameter null or not set" : "parameter not set";
      errs("sh7: ");
      errs(name);
      errs(": ");
      errs(msg);
      errs("\n");
      exiting = 1;
      exitst = 2;
      return;
    }
  } else if (op == '=') {       /* ${V=既定} ${V:=既定} */
    if (!isset || (colon && val[0] == 0)) {
      int sl;
      int i2;
      char *sb;
      char *sq;
      sl = elen;
      sb = sdup(ebuf, sl);
      sq = sdup(eqf, sl);
      elen = 0;
      expandfrag(arg, 0);
      eput(0, 1);
      vset(name, ebuf);
      elen = 0;
      for (i2 = 0; i2 < sl; i2 = i2 + 1) eput((int)(unsigned char)sb[i2], sq[i2]);
      val = vget(name);
    }
  } else if (op == 'h' || op == 'H') {          /* # / ## 前を落とす */
    arg = expandpat(arg);
    {
      int vl;
      int k;
      int st;
      vl = (int)strlen(val);
      st = -1;
      for (k = (op == 'h') ? 0 : vl; (op == 'h') ? k <= vl : k >= 0;
           k = (op == 'h') ? k + 1 : k - 1) {
        char sav;
        sav = val[k];
        val[k] = 0;
        if (patmatch(arg, val)) st = k;
        val[k] = sav;
        if (st >= 0) break;
      }
      if (st >= 0) val = val + st;
    }
  } else if (op == 'p' || op == 'P') {          /* % / %% 後ろを落とす */
    int vl;
    int k;
    int cut;
    arg = expandpat(arg);
    vl = (int)strlen(val);
    cut = -1;
    for (k = (op == 'p') ? vl : 0; (op == 'p') ? k >= 0 : k <= vl;
         k = (op == 'p') ? k - 1 : k + 1) {
      if (patmatch(arg, val + k)) { cut = k; break; }
    }
    if (cut >= 0) {
      val = sdup(val, cut);
    }
  }

  /* $* と $@ は位置パラメータを並べる */
  if (strcmp(name, "*") == 0 || strcmp(name, "@") == 0) {
    int k;
    if (name[0] == '@') sawat = 1;
    for (k = 1; k <= nposn; k = k + 1) {
      if (k > 1) {
        if (q && name[0] == '*') {
          /* "$*" は 1 語で，間に IFS の最初の字を入れる */
          char *f = getifs();
          if (*f) eput((int)(unsigned char)*f, Q_QUOTE);
        } else
          eput(' ', q ? Q_ARGQ : Q_ARG);
      }
      eputs(pos[k] ? pos[k] : "", q);
    }
    return;
  }
  e = val;
  eputs(e, q);
}

/* ` ... ` の中身から \ を外す。$ と ` と \ の前だけが特別で，二重引用符の中では " の
 * 前も外す (POSIX 2.6.3) */
static char *bqunesc(char *st, int n, int dq) {
  char *o;
  int i;
  int m;
  o = sdup(st, n);
  m = 0;
  for (i = 0; i < n; i = i + 1) {
    if (st[i] == '\\' && i + 1 < n
        && (st[i + 1] == '$' || st[i + 1] == '`' || st[i + 1] == '\\'
            || (dq && st[i + 1] == '"')))
      i = i + 1;
    o[m] = st[i];
    m = m + 1;
  }
  o[m] = 0;
  return o;
}

/* $(( の中身 s の終わり (")) " の 1 つめの括弧) を返す。)) で終わらなければ 0 で，
 * その時は $( ( ... ) ) の形のサブシェルである */
static char *arithend(char *s) {
  int d;
  d = 0;
  for (; *s; s = s + 1) {
    if (*s == '(') d = d + 1;
    if (*s == ')') {
      if (d == 0) return s[1] == ')' ? s : 0;
      d = d - 1;
    }
  }
  return 0;
}

/* 算術展開 (sh7。POSIX 2.6.4)。中の $ と ` を展開してから，C と同じ優先順位の式として
 * 読む。名前は変数で，未設定と空は 0。代入 (= += など) も受ける */
static char *ap;
static long aassign(void);

static void askip(void) { while (isblank2(*ap) || *ap == '\n') ap = ap + 1; }

static long avar(char *n) {
  struct var *v;
  char *e;
  v = vfind(n);
  if (v == 0 || v->val == 0 || v->val[0] == 0) return 0;
  return strtol(v->val, &e, 0);
}

static void aerr(void) {
  if (!exiting) { errs("sh7: arithmetic syntax error\n"); exiting = 1; exitst = 2; }
  ap = "";
}

static long aprim(void) {
  long v;
  askip();
  if (*ap == '(') {
    ap = ap + 1;
    v = aassign();
    askip();
    if (*ap == ')') ap = ap + 1;
    else aerr();
    return v;
  }
  if (*ap == '-') { ap = ap + 1; return -aprim(); }
  if (*ap == '+') { ap = ap + 1; return aprim(); }
  if (*ap == '!') { ap = ap + 1; return !aprim(); }
  if (*ap == '~') { ap = ap + 1; return ~aprim(); }
  if (*ap >= '0' && *ap <= '9') return strtol(ap, &ap, 0);
  if (isname1((int)(unsigned char)*ap)) {
    char *st;
    st = ap;
    while (isnamec((int)(unsigned char)*ap)) ap = ap + 1;
    return avar(sdup(st, (int)(ap - st)));
  }
  aerr();
  return 0;
}

/* 2 項の演算子。優先順位を返し，*op に番号，*len に長さを置く。無ければ 0 */
static int abin(int *op, int *len) {
  static struct { char *s; int pr; } t[] = {
    { "||", 1 }, { "&&", 2 }, { "==", 6 }, { "!=", 6 }, { "<=", 7 }, { ">=", 7 },
    { "<<", 8 }, { ">>", 8 }, { "|", 3 }, { "^", 4 }, { "&", 5 }, { "<", 7 }, { ">", 7 },
    { "+", 9 }, { "-", 9 }, { "*", 10 }, { "/", 10 }, { "%", 10 }, { 0, 0 }
  };
  int k;
  askip();
  for (k = 0; t[k].s != 0; k = k + 1) {
    int n;
    n = (int)strlen(t[k].s);
    if (strncmp(ap, t[k].s, (size_t)n) == 0) { *op = k; *len = n; return t[k].pr; }
  }
  return 0;
}

static long aexpr(int min) {
  long a;
  long b;
  int op;
  int n;
  int pr;
  a = aprim();
  while ((pr = abin(&op, &n)) >= min && pr != 0) {
    ap = ap + n;
    b = aexpr(pr + 1);
    if ((op == 16 || op == 17) && b == 0) { errs("sh7: division by zero\n"); aerr(); return 0; }
    if (op == 0) a = a || b;
    else if (op == 1) a = a && b;
    else if (op == 2) a = a == b;
    else if (op == 3) a = a != b;
    else if (op == 4) a = a <= b;
    else if (op == 5) a = a >= b;
    else if (op == 6) a = (long)((unsigned long)a << b);
    else if (op == 7) a = a >> b;
    else if (op == 8) a = a | b;
    else if (op == 9) a = a ^ b;
    else if (op == 10) a = a & b;
    else if (op == 11) a = a < b;
    else if (op == 12) a = a > b;
    else if (op == 13) a = a + b;
    else if (op == 14) a = a - b;
    else if (op == 15) a = a * b;
    else if (op == 16) a = a / b;
    else a = a % b;
  }
  return a;
}

static long aassign(void) {
  long v;
  char *st;
  askip();
  st = ap;
  if (isname1((int)(unsigned char)*ap)) {
    char *n;
    char *q;
    int c;
    while (isnamec((int)(unsigned char)*ap)) ap = ap + 1;
    n = sdup(st, (int)(ap - st));
    askip();
    c = *ap;
    q = strchr("+-*/%", c) != 0 && c != 0 && ap[1] == '=' ? ap + 1 : ap;
    if (*q == '=' && q[1] != '=') {
      char b[32];
      long old;
      ap = q + 1;
      v = aassign();
      old = avar(n);
      if (q > st && q[-1] == '+' && c == '+') v = old + v;
      else if (c == '-') v = old - v;
      else if (c == '*') v = old * v;
      else if ((c == '/' || c == '%') && v == 0) { aerr(); return 0; }
      else if (c == '/') v = old / v;
      else if (c == '%') v = old % v;
      sprintf(b, "%ld", v);
      vset(n, sdup0(b));
      return v;
    }
    ap = st;
  }
  v = aexpr(1);
  askip();
  if (*ap == '?') {
    long a;
    long b;
    ap = ap + 1;
    a = aassign();
    askip();
    if (*ap != ':') { aerr(); return 0; }
    ap = ap + 1;
    b = aassign();
    return v ? a : b;
  }
  return v;
}

static long arith(char *s) {
  char *b;
  char *q;
  int sl;
  long v;
  sl = elen;
  expandfrag(s, 1);             /* 引用の中と同じに展開する */
  b = sdup(ebuf + sl, elen - sl);
  elen = sl;
  for (q = b; *q; q = q + 1) if (*q == '"') *q = ' ';
  ap = b;
  v = aassign();
  askip();
  if (*ap) aerr();
  return v;
}

/* 断片を展開して ebuf/eqf へ**足す** (器は初期化しない)。
 * ${V:-既定} の既定側がこれを使う —— 既定は名前ではなく語なので，
 * $(...) や ${...} が入れ子で現れうる */
static void expandfrag(char *w, int q0) {
  int lit;                      /* 引用の外の字の印 */
  int q;                        /* 0 = 素, '\'' か '"' */
  char *p;
  lit = q0 == 2 ? Q_WORD : Q_EXP;
  if (q0 == 2) q0 = 0;
  q = q0 ? '"' : 0;             /* 引用の中から呼ばれたら引用として扱う */
  p = w;
  while (*p) {
    int c;
    c = (int)(unsigned char)*p;
    if (c == '\\' && p[1] == '\n' && q != '\'') {
      /* 逆斜線 + 改行は**行の継続**である。何も出さずに飲む。
       * here-doc の中で長い行を折る書き方に出てくる (config.h の
       * #if の行がこれで，飲まないと 2 行に割れる) */
      p = p + 2;
      continue;
    }
    if (c == '\\' && p[1] && q != '\'') {
      /* 二重引用符の中では $ ` " \\ と改行の前だけが特別である (POSIX)。
       * それ以外は**逆斜線をそのまま残す** —— "\n" を tr に渡す形が
       * configure に出てくるので，ここで落とすと壊れる */
      if ((q == '"' || noquote) && p[1] != '$' && p[1] != '`'
          && (p[1] != '"' || noquote) && p[1] != '\\' && p[1] != '\n') {
        eput('\\', 1);
        eput((int)(unsigned char)p[1], 1);
        p = p + 2;
        continue;
      }
      eput((int)(unsigned char)p[1], 1);
      p = p + 2;
      continue;
    }
    if (!noquote && q == 0 && (c == '\'' || c == '"')) {
      q = c; wquoted = 1; p = p + 1; continue;
    }
    if (!noquote && q != 0 && c == q) { q = 0; p = p + 1; continue; }
    if (q != '\'' && c == '`') {
      char *st;
      p = p + 1;
      st = p;
      while (*p && *p != '`') {
        if (*p == '\\' && p[1]) p = p + 1;
        p = p + 1;
      }
      eputs(cmdsub(bqunesc(st, (int)(p - st), q == '"')), q ? 1 : 0);
      if (*p) p = p + 1;
      continue;
    }
    if (q != '\'' && c == '$' && p[1] == '(' && p[2] == '(' && arithend(p + 3) != 0) {
      char *en;
      char nb[32];
      en = arithend(p + 3);
      sprintf(nb, "%ld", arith(sdup(p + 3, (int)(en - p - 3))));
      eputs(nb, q ? 1 : 0);
      p = en + 2;
      continue;
    }
    if (q != '\'' && c == '$' && p[1] == '(') {
      char *st;
      int d;
      p = p + 2;
      st = p;
      d = 1;
      while (*p) {
        if (*p == '(') d = d + 1;
        if (*p == ')') { d = d - 1; if (d == 0) break; }
        p = p + 1;
      }
      eputs(cmdsub(sdup(st, (int)(p - st))), q ? 1 : 0);
      if (*p) p = p + 1;
      continue;
    }
    if (q != '\'' && c == '$' && p[1] == '{') {
      char *st;
      int d;
      p = p + 2;
      st = p;
      d = 1;
      while (*p) {
        if (*p == '{') d = d + 1;
        if (*p == '}') { d = d - 1; if (d == 0) break; }
        p = p + 1;
      }
      expandbrace(st, (int)(p - st), q ? 1 : 0);
      if (*p) p = p + 1;
      continue;
    }
    if (q != '\'' && c == '$' && p[1]) {
      char nm[128];
      int k;
      p = p + 1;
      k = 0;
      if (*p == '#' || *p == '?' || *p == '*' || *p == '@' || *p == '$'
          || (*p >= '0' && *p <= '9')) {
        nm[0] = *p; nm[1] = 0; p = p + 1;
      } else if (isname1((int)(unsigned char)*p)) {
        while (isnamec((int)(unsigned char)*p) && k < 127) {
          nm[k] = *p; k = k + 1; p = p + 1;
        }
        nm[k] = 0;
      } else {
        eput('$', q ? Q_QUOTE : lit);
        continue;
      }
      expandbrace(nm, (int)strlen(nm), q ? 1 : 0);
      continue;
    }
    eput(c, q ? Q_QUOTE : lit);
    p = p + 1;
  }
}

/* 1 語を展開して ebuf/eqf へ置く。分割はしない */
static void expand1(char *w) {
  elen = 0;
  wquoted = 0;
  sawat = 0;
  expandfrag(w, 2);             /* 直に書かれた語 */
}


/* ---- 経路展開 (glob。docs/stage017-gcc.md 5.9) ----
 *
 * 引用されていないメタ文字 (`*` `?` `[`) を含む語だけが対象である。
 * 引用されたメタ文字は **逆斜線で守った形**にしてから照合器へ渡す ——
 * 引用の印は 1 文字ごとに持っているので (eqf)，ここで落とさずに済む。
 *
 * 合うものが 1 つも無ければ**語をそのまま残す** (POSIX)。これが
 * 「見つからないと落ちる」ではなく「そのまま進む」の由来である。
 */
#define GMAXPATH 1024

static char gpath[GMAXPATH];
static int gplen;
static char **ghit;
static int gcnt, cghit;
static int gsawmeta;

/* 引用の印つきの語から，照合器へ渡すパターンを作る。
 * 引用された字は逆斜線で守る。**引用されていないメタ文字があったか**を
 * gsawmeta へ置く —— 無ければ経路展開そのものを行わない */
static int gpattern(int st, int n, char *out, int max) {
  int i;
  int m;
  int c;
  m = 0;
  gsawmeta = 0;
  for (i = 0; i < n; i = i + 1) {
    c = (unsigned char)ebuf[st + i];
    if (eqf[st + i] != Q_QUOTE && (c == '*' || c == '?' || c == '[')) gsawmeta = 1;
    if (eqf[st + i] == Q_QUOTE
        && (c == '*' || c == '?' || c == '[' || c == ']' || c == '\\')) {
      if (m + 2 >= max) return -1;
      out[m] = '\\';
      m = m + 1;
    }
    if (m + 1 >= max) return -1;
    out[m] = (char)c;
    m = m + 1;
  }
  out[m] = 0;
  return m;
}

/* 1 つの名前との照合。patmatch と別に持つのは**逆斜線を読む**ためで
 * ある (case のパターンは引用が先に落ちているので逆斜線が来ない) */
static int gmatch(char *p, char *s) {
  for (;;) {
    if (*p == 0) return *s == 0;
    if (*p == '\\' && p[1]) {
      if (*s != p[1]) return 0;
      p = p + 2;
      s = s + 1;
      continue;
    }
    if (*p == '*') {
      p = p + 1;
      if (*p == 0) return 1;
      while (*s) {
        if (gmatch(p, s)) return 1;
        s = s + 1;
      }
      return gmatch(p, s);
    }
    if (*s == 0) return 0;
    if (*p == '?') { p = p + 1; s = s + 1; continue; }
    if (*p == '[') {
      char *q;
      int neg;
      int hit;
      int c;
      int prev;
      q = p + 1;
      neg = 0;
      if (*q == '!' || *q == '^') { neg = 1; q = q + 1; }
      /* 閉じていない [ は字そのものである (POSIX) */
      {
        char *r;
        r = q;
        if (*r == ']') r = r + 1;
        while (*r && *r != ']') r = r + 1;
        if (*r != ']') {
          if (*s != '[') return 0;
          p = p + 1;
          s = s + 1;
          continue;
        }
      }
      hit = 0;
      prev = -1;
      if (*q == ']') { if (*s == ']') hit = 1; prev = ']'; q = q + 1; }
      while (*q && *q != ']') {
        if (*q == '-' && prev >= 0 && q[1] && q[1] != ']') {
          c = (unsigned char)q[1];
          if ((unsigned char)*s >= prev && (unsigned char)*s <= c) hit = 1;
          prev = -1;
          q = q + 2;
          continue;
        }
        c = (unsigned char)*q;
        if ((unsigned char)*s == c) hit = 1;
        prev = c;
        q = q + 1;
      }
      if (neg) hit = !hit;
      if (!hit) return 0;
      p = q + 1;
      s = s + 1;
      continue;
    }
    if (*p != *s) return 0;
    p = p + 1;
    s = s + 1;
  }
}

/* その経路が実在するか。**開けるかどうかで見る** —— 我々の libc には
 * stat が無く，ディレクトリも開くことはできる (読むと EISDIR) */
static int gexists(char *p) {
  int fd;
  fd = open(p, O_RDONLY);
  if (fd < 0) return 0;
  close(fd);
  return 1;
}

static int gadd(char *s) {
  ghit = (char **)grow(ghit, &cghit, gcnt + 1, (int)sizeof *ghit);
  ghit[gcnt] = sdup0(s);
  gcnt = gcnt + 1;
  return 0;
}

/* gpath (組み立て中の経路) の下で pat を展開する。成分ごとに降りる */
static void gwalk(char *pat) {
  char comp[GMAXPATH];
  char *p;
  char *rest;
  int n;
  int meta;
  int save;
  int i;
  DIR *d;
  struct dirent *e;
  /* **出来上がった経路は実在しなければならない** (POSIX)。メタ文字の
   * 無い成分は一覧を通らずに積まれるので，ここで確かめないと
   * `<星>/y.c` が「y.c を持たないディレクトリ」まで並べてしまう */
  if (*pat == 0) { if (gexists(gpath)) gadd(gpath); return; }
  if (*pat == '/') {
    if (gplen + 1 >= GMAXPATH) return;
    gpath[gplen] = '/';
    gplen = gplen + 1;
    gpath[gplen] = 0;
    gwalk(pat + 1);
    gplen = gplen - 1;
    gpath[gplen] = 0;
    return;
  }
  n = 0;
  meta = 0;
  p = pat;
  while (*p && *p != '/') {
    if (*p == '\\' && p[1]) {
      if (n + 2 >= GMAXPATH) return;
      comp[n] = '\\';
      comp[n + 1] = p[1];
      n = n + 2;
      p = p + 2;
      continue;
    }
    if (*p == '*' || *p == '?' || *p == '[') meta = 1;
    if (n + 1 >= GMAXPATH) return;
    comp[n] = *p;
    n = n + 1;
    p = p + 1;
  }
  comp[n] = 0;
  rest = p;
  if (!meta) {
    /* メタ文字の無い成分。逆斜線を外して足すだけで，**在るかどうかは
     * 確かめない** —— 確かめるのはメタ文字のある成分だけである */
    save = gplen;
    i = 0;
    while (comp[i]) {
      if (comp[i] == '\\' && comp[i + 1]) i = i + 1;
      if (gplen + 1 >= GMAXPATH) { gplen = save; gpath[gplen] = 0; return; }
      gpath[gplen] = comp[i];
      gplen = gplen + 1;
      i = i + 1;
    }
    gpath[gplen] = 0;
    gwalk(rest);
    gplen = save;
    gpath[gplen] = 0;
    return;
  }
  d = opendir(gplen == 0 ? "." : gpath);
  if (d == 0) return;
  while ((e = readdir(d)) != 0) {
    /* 先頭の . は明に書いたときだけ合う (POSIX) */
    if (e->d_name[0] == '.' && comp[0] != '.') continue;
    if (!gmatch(comp, e->d_name)) continue;
    n = (int)strlen(e->d_name);
    save = gplen;
    if (gplen + n + 1 >= GMAXPATH) continue;
    memcpy(gpath + gplen, e->d_name, (size_t)n);
    gplen = gplen + n;
    gpath[gplen] = 0;
    gwalk(rest);
    gplen = save;
    gpath[gplen] = 0;
  }
  closedir(d);
}

/* 語 [st, st+n) を経路展開して argv_ へ積む。積んだら 1 を返す */
static int globadd(int st, int n) {
  char pat[GMAXPATH];
  int i;
  int j;
  char *t;
  if (opt_f) return 0;          /* set -f */
  if (gpattern(st, n, pat, GMAXPATH) < 0) return 0;
  if (!gsawmeta) return 0;
  gcnt = 0;
  gplen = 0;
  gpath[0] = 0;
  gwalk(pat);
  if (gcnt == 0) return 0;
  /* POSIX は並びを整えることを求める */
  for (i = 1; i < gcnt; i = i + 1) {
    t = ghit[i];
    j = i - 1;
    while (j >= 0 && strcmp(ghit[j], t) > 0) { ghit[j + 1] = ghit[j]; j = j - 1; }
    ghit[j + 1] = t;
  }
  for (i = 0; i < gcnt; i = i + 1) argpush(ghit[i]);
  return 1;
}

/* ebuf の i 文字目が語の切れ目か。0 = 違う，1 = 並びを 1 つと数える (IFS の空白と $@
 * の間)，2 = 1 つずつ数える (IFS の空白でない字と "$@" の間) */
static int septype(int i, char *ifs) {
  int c;
  if (eqf[i] == Q_ARG) return 1;
  if (eqf[i] == Q_ARGQ) return 2;
  c = (int)(unsigned char)ebuf[i];
  if (eqf[i] != Q_EXP || strchr(ifs, c) == 0) return 0;
  return (c == ' ' || c == '\t' || c == '\n') ? 1 : 2;
}

/* 展開した ebuf を IFS で切って argv_ へ積む (POSIX 2.6.5)。引用の中から来た字と，
 * 直に書かれた字では切らない */
static void splitadd(void) {
  char *ifs;
  int i;
  int st;
  int got;
  got = 0;
  ifs = getifs();
  i = 0;
  while (i < elen && septype(i, ifs) == 1) i = i + 1;
  while (i < elen) {
    st = i;
    while (i < elen && septype(i, ifs) == 0) i = i + 1;
    /* **経路展開はここで行う** —— 分割した後の 1 語ごとで，かつ
     * 引用の印がまだ生きている位置である。合うものが無ければ語を
     * そのまま置く (POSIX) */
    if (i == st || !globadd(st, i - st)) argpush(sdup(ebuf + st, i - st));
    got = 1;
    while (i < elen && septype(i, ifs) == 1) i = i + 1;
    if (i < elen && septype(i, ifs) == 2) {
      int last;
      last = eqf[i] == Q_ARGQ;
      i = i + 1;
      while (i < elen && septype(i, ifs) == 1) i = i + 1;
      /* "$@" の最後の引数が空のとき */
      if (i >= elen && last) argpush(sdup0(""));
    }
  }
  /* 引用があったのに何も出なかったら，空の引数を 1 つ置く。ただし "$@" だけは
   * 例外で，位置パラメータが無ければ 0 個である */
  if (!got && wquoted && (!sawat || nposn > 0)) {
    argpush(sdup0(""));
  }
}

/* 語を 1 つ展開して argv_ へ足す (分割あり) */
static void addarg(char *w) {
  expand1(w);
  splitadd();
}

/* 語を 1 つ展開して 1 語のまま返す (リダイレクトの先など) */
static char *expandone(char *w) {
  expand1(w);
  return sdup(ebuf, elen);
}

/* ---- パターン照合 (case と ${V#...} が使う) ----
 *
 * 経路展開は要らない (10.1) ので，**文字列に対する照合だけ**でよい。
 * * があるので後戻りが要る。単純に再帰で書く。
 */
static int patmatch(char *pat, char *s) {
  for (;;) {
    if (*pat == 0) return *s == 0;
    if (*pat == '*') {
      pat = pat + 1;
      if (*pat == 0) return 1;
      while (*s) {
        if (patmatch(pat, s)) return 1;
        s = s + 1;
      }
      return patmatch(pat, s);
    }
    if (*s == 0) return 0;
    if (*pat == '?') { pat = pat + 1; s = s + 1; continue; }
    if (*pat == '[') {
      int neg;
      int hit;
      char *q;
      q = pat + 1;
      neg = 0;
      if (*q == '!' || *q == '^') { neg = 1; q = q + 1; }
      hit = 0;
      for (;;) {
        if (*q == 0) return 0;                  /* 閉じない [ */
        if (*q == ']' && q != pat + 1 + neg) break;
        if (q[1] == '-' && q[2] && q[2] != ']') {
          if (*s >= q[0] && *s <= q[2]) hit = 1;
          q = q + 3;
        } else {
          if (*s == *q) hit = 1;
          q = q + 1;
        }
      }
      if (neg) hit = !hit;
      if (!hit) return 0;
      pat = q + 1;
      s = s + 1;
      continue;
    }
    if (*pat == '\\' && pat[1]) pat = pat + 1;
    if (*pat != *s) return 0;
    pat = pat + 1;
    s = s + 1;
  }
}

/* ---- 組込み ---- */


static int b_test(int ac, char **av);

/* 数を文字列にして返す */
static char *itos(int v) {
  char b[16];
  sprintf(b, "%d", v);
  return sdup0(b);
}

static int b_echo(int ac, char **av) {
  int i;
  int nl;
  i = 1;
  nl = 1;
  if (i < ac && strcmp(av[i], "-n") == 0) { nl = 0; i = i + 1; }
  for (; i < ac; i = i + 1) {
    outs(av[i]);
    if (i + 1 < ac) outs(" ");
  }
  if (nl) outs("\n");
  return 0;
}

static int b_cd(int ac, char **av) {
  char *d;
  d = (ac > 1) ? av[1] : vget("HOME");
  if (d[0] == 0) d = "/";
  if (chdir(d) < 0) { fputs("cd: no such directory\n", stderr); return 1; }
  return 0;
}

static int b_pwd(int ac, char **av) {
  char b[512];
  (void)ac; (void)av;
  if (getcwd(b, 512) == 0) return 1;
  outs(b);
  outs("\n");
  return 0;
}

static int b_shift(int ac, char **av) {
  int n;
  int i;
  n = (ac > 1) ? atoi(av[1]) : 1;
  if (n > nposn) return 1;
  for (i = 1; i + n <= nposn; i = i + 1) pos[i] = pos[i + n];
  nposn = nposn - n;
  return 0;
}

static int b_unset(int ac, char **av) {
  int i;
  for (i = 1; i < ac; i = i + 1) vunset(av[i]);
  return 0;
}

/* export NAME[=値]... / export -p。-p (と引数なし) は輸出された変数を
 * 「export NAME='値'」の形で並べる。値の ' は '\'' と書く */
static int b_export(int ac, char **av) {
  int i;
  if (ac == 1 || (ac == 2 && strcmp(av[1], "-p") == 0)) {
    for (i = 0; i < nvar; i = i + 1) {
      char *q;
      if (!vars[i].exp) continue;
      outs("export ");
      outs(vars[i].name);
      if (vars[i].val != 0) {
        outs("='");
        for (q = vars[i].val; *q; q = q + 1) {
          if (*q == '\'') outs("'\\''");
          else {
            char cb[2];
            cb[0] = *q;
            cb[1] = 0;
            outs(cb);
          }
        }
        outs("'");
      }
      outs("\n");
    }
    return 0;
  }
  for (i = 1; i < ac; i = i + 1) {
    char *eq;
    char *name;
    if (strcmp(av[i], "--") == 0) continue;
    eq = strchr(av[i], '=');
    name = eq ? sdup(av[i], (int)(eq - av[i])) : av[i];
    if (eq) vset(name, eq + 1);
    vexport(name);
  }
  return 0;
}

static int b_eval(int ac, char **av) {
  int i;
  struct gbuf b;
  b.p = 0; b.n = 0; b.cap = 0;
  gput(&b, "", 0);
  for (i = 1; i < ac; i = i + 1) {
    if (i > 1) gput(&b, " ", 1);
    gput(&b, av[i], (int)strlen(av[i]));
  }
  return runstr(b.p);
}

/* read [-r] NAME... (POSIX)。
 *
 * 1 行を現在の入力から読み，IFS で割って NAME に順に入れる。余った
 * 欄は最後の NAME にまとめ，NAME が余れば空にする。-r が無ければ
 * 逆斜線と改行の組は行の継ぎ，逆斜線の次の文字はそのまま (IFS でも
 * 割らない) である。改行に出会わずに入力が尽きれば 1 を返す (読めた
 * 分は入れる)。
 *
 * 入力は curin (つなぎ替えたファイル) なら curinpos の位置から読み，
 * 読んだ分だけ進める。標準入力なら 1 バイトずつ読む —— 行の先を
 * 読み過ぎると，後に走る命令が受け取るはずの入力を食べてしまう
 * (POSIX が read に求める振舞い)。
 *
 * Kbuild の checksyscalls.sh が `grep | sort | while read nr abi name entry`
 * で表を読む。sh5 から引き継いだ read は stdio の stdin を 1 行読む
 * だけで，`< file` もパイプも効かず，端末を待って止まっていた */
static char rdbuf[512];
static int rdn;                 /* rdbuf に入っている量 */
static int rdi;                 /* rdbuf の次に読む位置 */

/* 次の 1 バイト。尽きれば -1。*used に消費した量を足す */
static int rdbyte(int fd, long *used) {
  if (fd == 0) {
    unsigned char c;
    if (read(0, &c, 1) != 1) return -1;
    *used = *used + 1;
    return c;
  }
  if (rdi >= rdn) {
    rdn = (int)read(fd, rdbuf, sizeof rdbuf);
    rdi = 0;
    if (rdn <= 0) { rdn = 0; return -1; }
  }
  *used = *used + 1;
  rdi = rdi + 1;
  return (unsigned char)rdbuf[rdi - 1];
}

static int isifs(int c, char *ifs) { return c != 0 && strchr(ifs, c) != 0; }
static int isifsws(int c, char *ifs) {
  return (c == ' ' || c == '\t' || c == '\n') && isifs(c, ifs);
}

static int b_read(int ac, char **av) {
  int raw;
  int i;
  int fd;
  int c;
  int eof;
  long used;
  struct var *iv;
  char *ifs;
  char *ln;                     /* 行 (逆斜線は外してある) */
  char *lit;                    /* ln の各文字が逆斜線で守られたか */
  int n;
  int cap;
  int capl;
  int p;
  int nv;
  raw = 0;
  for (i = 1; i < ac && av[i][0] == '-' && av[i][1] != 0; i = i + 1) {
    if (strcmp(av[i], "--") == 0) { i = i + 1; break; }
    if (strcmp(av[i], "-r") == 0) { raw = 1; continue; }
    errs("read: unknown option\n");
    return 2;
  }
  if (i >= ac) { errs("read: arg count\n"); return 2; }
  iv = vfind("IFS");
  ifs = (iv == 0 || iv->val == 0) ? " \t\n" : iv->val;

  if (curin == 0) fd = 0;
  else {
    fd = open(curin, O_RDONLY);
    if (fd < 0) { errs("read: cannot open input\n"); return 2; }
    if (*curinpos > 0 && lseek(fd, *curinpos, SEEK_SET) < 0) {
      close(fd);
      return 1;
    }
  }
  rdn = 0;
  rdi = 0;
  used = 0;
  ln = 0;
  lit = 0;
  n = 0;
  cap = 0;
  capl = 0;
  eof = 1;
  for (;;) {
    c = rdbyte(fd, &used);
    if (c < 0) break;
    if (c == '\n') { eof = 0; break; }
    if (c == '\\' && !raw) {
      c = rdbyte(fd, &used);
      if (c < 0) break;
      if (c == '\n') continue;          /* 行の継ぎ */
      ln = (char *)grow(ln, &cap, n + 2, 1);
      lit = (char *)grow(lit, &capl, n + 2, 1);
      ln[n] = (char)c;
      lit[n] = 1;
      n = n + 1;
      continue;
    }
    ln = (char *)grow(ln, &cap, n + 2, 1);
    lit = (char *)grow(lit, &capl, n + 2, 1);
    ln[n] = (char)c;
    lit[n] = 0;
    n = n + 1;
  }
  if (fd != 0) {
    close(fd);
    *curinpos = *curinpos + used;
  }
  ln = (char *)grow(ln, &cap, n + 1, 1);
  lit = (char *)grow(lit, &capl, n + 1, 1);
  ln[n] = 0;

  /* 割る。先頭の IFS 空白を飛ばし，最後の NAME の手前まで 1 欄ずつ取る */
  nv = ac - i;
  p = 0;
  while (p < n && !lit[p] && isifsws((unsigned char)ln[p], ifs)) p = p + 1;
  for (; i < ac; i = i + 1, nv = nv - 1) {
    int st;
    int e;
    st = p;
    if (nv == 1) {
      /* 残り全部。末尾の IFS 空白を落とす */
      e = n;
      while (e > st && !lit[e - 1] && isifsws((unsigned char)ln[e - 1], ifs)) e = e - 1;
      vset(av[i], sdup(ln + st, e - st));
      p = n;
      continue;
    }
    while (p < n && (lit[p] || !isifs((unsigned char)ln[p], ifs))) p = p + 1;
    vset(av[i], sdup(ln + st, p - st));
    /* 区切りを飛ばす: IFS 空白の並び，それに続く IFS 空白でない区切り
     * 1 つ，さらに続く IFS 空白 */
    while (p < n && !lit[p] && isifsws((unsigned char)ln[p], ifs)) p = p + 1;
    if (p < n && !lit[p] && isifs((unsigned char)ln[p], ifs)
        && !isifsws((unsigned char)ln[p], ifs)) {
      p = p + 1;
      while (p < n && !lit[p] && isifsws((unsigned char)ln[p], ifs)) p = p + 1;
    }
  }
  free(ln);
  free(lit);
  return eof ? 1 : 0;
}

static int b_exit(int ac, char **av) {
  exiting = 1;
  exitst = (ac > 1) ? atoi(av[1]) : lastst;
  return exitst;
}

/* test / [ (POSIX)。引数を左から読む再帰下降である。3 つ以下の引数は個数で意味が
 * 決まる規則 (test -f や test = = = など) を，先に 2 項の演算子を見ることで満たす */
static char **tv;               /* 引数 */
static int tn, ti;              /* 数と，いま読んでいる位置 */
static int tbad;                /* 読めない式 */

static int tnum(char *s) {
  char *e;
  long v;
  v = strtol(s, &e, 10);
  while (isblank2(*e)) e = e + 1;
  if (e == s || *e != 0) {
    errs("test: ");
    errs(s);
    errs(": integer expression expected\n");
    tbad = 1;
  }
  return (int)v;
}

/* 2 項の演算子なら番号，違えば 0 */
static int tbinop(char *s) {
  static char *op[] = { "=", "!=", "-eq", "-ne", "-lt", "-le", "-gt", "-ge", "-nt", "-ot",
                        "-ef", "==", 0 };
  int k;
  for (k = 0; op[k] != 0; k = k + 1) if (strcmp(op[k], s) == 0) return k + 1;
  return 0;
}

static int tbin(char *a, int op, char *b) {
  struct stat x;
  struct stat y;
  int ea;
  int eb;
  if (op == 1 || op == 12) return strcmp(a, b) == 0;
  if (op == 2) return strcmp(a, b) != 0;
  if (op <= 8) {
    int m;
    int n;
    m = tnum(a);
    n = tnum(b);
    if (op == 3) return m == n;
    if (op == 4) return m != n;
    if (op == 5) return m < n;
    if (op == 6) return m <= n;
    if (op == 7) return m > n;
    return m >= n;
  }
  ea = stat(a, &x) == 0;
  eb = stat(b, &y) == 0;
  if (op == 9) return ea && (!eb || x.st_mtime > y.st_mtime);
  if (op == 10) return eb && (!ea || x.st_mtime < y.st_mtime);
  return ea && eb && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
}

static int tun(int c, char *a) {
  struct stat x;
  if (c == 'z') return a[0] == 0;
  if (c == 'n') return a[0] != 0;
  if (c == 't') return isatty(atoi(a));
  if (stat(a, &x) != 0) return 0;       /* 記号的な繋ぎ (-h・-L) は無い */
  if (c == 'f') {
#ifndef SH_HOST
    /* stone は装置の種別を返さない。空装置だけを名前で見分ける */
    if (strcmp(a, "/dev/null") == 0) return 0;
#endif
    return S_ISREG(x.st_mode) != 0;
  }
  if (c == 'd') return S_ISDIR(x.st_mode) != 0;
  if (c == 's') return x.st_size > 0;
  if (c == 'r') return access(a, R_OK) == 0;
  if (c == 'w') return access(a, W_OK) == 0;
  if (c == 'x') return access(a, X_OK) == 0;
  if (c == 'e') return 1;
#ifdef SH_HOST
  if ((c == 'h' || c == 'L') && lstat(a, &x) == 0) return S_ISLNK(x.st_mode) != 0;
#endif
  return 0;                     /* -h -L -p -S -b -c -u -g -k */
}

static int tor(void);

static int tprim(void) {
  char *a;
  int op;
  int r;
  if (ti >= tn) { tbad = 1; return 0; }
  a = tv[ti];
  /* 後ろが 2 項の演算子なら，前は何であっても値である */
  if (ti + 2 < tn && (op = tbinop(tv[ti + 1])) != 0) {
    ti = ti + 3;
    return tbin(a, op, tv[ti - 1]);
  }
  if (strcmp(a, "!") == 0 && ti + 1 < tn) { ti = ti + 1; return !tprim(); }
  if (strcmp(a, "(") == 0 && ti + 1 < tn) {
    ti = ti + 1;
    r = tor();
    if (ti < tn && strcmp(tv[ti], ")") == 0) ti = ti + 1;
    else tbad = 1;
    return r;
  }
  if (a[0] == '-' && a[1] != 0 && a[2] == 0 && ti + 1 < tn
      && strchr("zntfdsrwxehLpSbcugk", a[1]) != 0) {
    ti = ti + 2;
    return tun(a[1], tv[ti - 1]);
  }
  ti = ti + 1;
  return a[0] != 0;
}

static int tand(void) {
  int r;
  r = tprim();
  while (ti < tn && strcmp(tv[ti], "-a") == 0) { ti = ti + 1; if (!tprim()) r = 0; }
  return r;
}

static int tor(void) {
  int r;
  r = tand();
  while (ti < tn && strcmp(tv[ti], "-o") == 0) { ti = ti + 1; if (tand()) r = 1; }
  return r;
}

static int b_test(int ac, char **av) {
  int r;
  tn = ac;
  if (strcmp(av[0], "[") == 0) {
    if (tn < 2 || strcmp(av[tn - 1], "]") != 0) { errs("[: missing ]\n"); return 2; }
    tn = tn - 1;
  }
  tv = av;
  ti = 1;
  tbad = 0;
  if (tn <= 1) return 1;
  r = tor();
  if (tbad || ti < tn) {
    if (!tbad) { errs("test: "); errs(tv[ti]); errs(": unexpected operator\n"); }
    return 2;
  }
  return r ? 0 : 1;
}

/* ---- 第 2 段の組込み (11.7) ---- */

static void setpos(char **av, int n);
static void setopt(int c, int on);

/* シグナルの名前 (Linux の番号順。0 は trap だけが使う EXIT) */
static char *signame[NSIG_] = {
  "EXIT", "HUP", "INT", "QUIT", "ILL", "TRAP", "ABRT", "BUS",
  "FPE", "KILL", "USR1", "SEGV", "USR2", "PIPE", "ALRM", "TERM",
  "STKFLT", "CHLD", "CONT", "STOP", "TSTP", "TTIN", "TTOU", "URG",
  "XCPU", "XFSZ", "VTALRM", "PROF", "WINCH", "IO", "PWR", "SYS"
};

/* 名前 (SIG は付けても付けなくてもよい) か番号をシグナルの番号にする。
 * 知らなければ -1 */
static int sigparse(char *s) {
  int i;
  if (s[0] >= '0' && s[0] <= '9') {
    char *e;
    long v;
    v = strtol(s, &e, 10);
    if (*e != 0 || v < 0 || v >= NSIG_) return -1;
    return (int)v;
  }
  if (strncmp(s, "SIG", 3) == 0) s = s + 3;
  for (i = 0; i < NSIG_; i = i + 1)
    if (strcmp(s, signame[i]) == 0) return i;
  return -1;
}

/* 1 つの値を ' で囲んで出す。中の ' は '"'"' と書く (dash の trap と同じ) */
static void outq(char *v) {
  outs("'");
  for (; *v; v = v + 1) {
    if (*v == '\'') outs("'\"'\"'");
    else outsn(v, 1);
  }
  outs("'");
}

static int isnum(char *s) {
  if (*s == 0) return 0;
  for (; *s; s = s + 1) if (*s < '0' || *s > '9') return 0;
  return 1;
}

/* set [-ef] [+ef] [--] [引数...] */
static int b_set(int ac, char **av) {
  int i;
  if (ac == 1) return 0;
  i = 1;
  while (i < ac) {
    char *q;
    if (strcmp(av[i], "--") == 0) {
      i = i + 1;
      setpos(av + i, ac - i);
      return 0;
    }
    if ((av[i][0] != '-' && av[i][0] != '+') || av[i][1] == 0) break;
    if (strcmp(av[i], "-o") == 0 || strcmp(av[i], "+o") == 0) {
      /* -o 名前。errexit・noglob・xtrace だけを読む */
      if (i + 1 < ac) {
        if (strcmp(av[i + 1], "errexit") == 0) setopt('e', av[i][0] == '-');
        if (strcmp(av[i + 1], "noglob") == 0) setopt('f', av[i][0] == '-');
        if (strcmp(av[i + 1], "xtrace") == 0) setopt('x', av[i][0] == '-');
        i = i + 1;
      }
      i = i + 1;
      continue;
    }
    for (q = av[i] + 1; *q; q = q + 1) setopt(*q, av[i][0] == '-');
    i = i + 1;
  }
  if (i < ac) setpos(av + i, ac - i);
  return 0;
}

/* return [n]。関数と . の外ではシェル (サブシェル) をその状態で終える
 * (dash と同じ) */
static int b_return(int ac, char **av) {
  retst = (ac > 1) ? atoi(av[1]) : lastst;
  returning = 1;
  return retst;
}

/* . ファイル。斜線を含まない名前は PATH から探す (POSIX。今の
 * ディレクトリは探さない)。開けなければシェルを抜ける (特殊組込みの
 * 誤り。dash と同じく状態 2) */
static int b_dot(int ac, char **av) {
  char *path;
  int fd;
  int st;
  struct gbuf b;
  if (ac < 2) return 0;
  path = av[1];
  fd = -1;
  if (strchr(path, '/') != 0) {
    fd = open(path, O_RDONLY);
  } else {
    char *p;
    p = vget("PATH");
    while (fd < 0 && *p) {
      char *e;
      int dl;
      char *full;
      e = strchr(p, ':');
      dl = e ? (int)(e - p) : (int)strlen(p);
      full = (char *)malloc((size_t)dl + strlen(path) + 3);
      if (full == 0) break;
      if (dl == 0) strcpy(full, ".");
      else { memcpy(full, p, (size_t)dl); full[dl] = 0; }
      strcat(full, "/");
      strcat(full, path);
      fd = open(full, O_RDONLY);
      free(full);
      if (e == 0) break;
      p = e + 1;
    }
  }
  if (fd < 0) {
    errs("sh7: .: cannot open ");
    errs(path);
    errs("\n");
    exiting = 1;
    exitst = 2;
    return 2;
  }
  b.p = 0; b.n = 0; b.cap = 0;
  gread(&b, fd);
  close(fd);
  infunc = infunc + 1;
  st = runstr(b.p);
  infunc = infunc - 1;
  if (returning) { returning = 0; st = retst; }
  return st;
}

/* trap [動作 条件...] / trap - 条件... / trap (並べる)。
 * 最初の語が数なら，すべての語が条件で既定へ戻す (POSIX) */
static int b_trap(int ac, char **av) {
  int i;
  int r;
  char *act;
  if (ac == 1) {
    for (i = 0; i < NSIG_; i = i + 1) {
      if (traps[i] == 0) continue;
      outs("trap -- ");
      outq(traps[i]);
      outs(" ");
      outs(signame[i]);
      outs("\n");
    }
    return 0;
  }
  i = 1;
  if (strcmp(av[i], "--") == 0) i = i + 1;
  if (i >= ac) return 0;
  if (isnum(av[i])) act = 0;
  else {
    act = av[i];
    i = i + 1;
    if (strcmp(act, "-") == 0) act = 0;
  }
  r = 0;
  for (; i < ac; i = i + 1) {
    int sg;
    sg = sigparse(av[i]);
    if (sg < 0 || sg == 9 || sg == 19) {
      errs("sh7: trap: ");
      errs(av[i]);
      errs(": bad trap\n");
      r = 1;
      continue;
    }
    traps[sg] = (act == 0) ? 0 : sdup0(act);
  }
  return r;
}

/* シグナル sg を自分が受けた時の動作。stone にはシグナルが無いので，
 * 自分に宛てた kill だけがここへ来る。trap があればその場で走らせ，
 * 無ければ既定の動作 (止める・無視する) をする。止めるときの終了状態は
 * 128 + 番号で，EXIT の trap は走らせない (dash と同じ) */
static void dosignal(int sg) {
  char *a;
  if (sg == 0) return;
  a = traps[sg];
  if (a != 0 && sg != 9 && sg != 19) {
    int sv;
    if (a[0] == 0) return;
    sv = lastst;
    runstr(a);
    if (!STOPPED) lastst = sv;
    return;
  }
  /* 既定で無視するもの。止める類 (STOP・TSTP など) もジョブ制御が
   * 無いので無視する */
  if (sg == 17 || sg == 18 || sg == 23 || sg == 28
      || sg == 19 || sg == 20 || sg == 21 || sg == 22) return;
  exiting = 1;
  exitst = 128 + sg;
  noexittrap = 1;
}

/* kill [-s 名前 | -名前 | -n 番号] pid... / kill -l [状態]。
 * 届けられるのは自分 ($$) だけである。カーネルにシグナルが無く，
 * 親は子が終わるのを待っているだけなので，ほかの pid は誤りにする */
static int b_kill(int ac, char **av) {
  int i;
  int sg;
  int r;
  i = 1;
  sg = 15;
  if (i < ac && strcmp(av[i], "-l") == 0) {
    if (i + 1 < ac) {
      int v;
      v = atoi(av[i + 1]);
      if (v > 128) v = v - 128;
      if (v <= 0 || v >= NSIG_) return 1;
      outs(signame[v]);
      outs("\n");
      return 0;
    }
    for (i = 1; i < NSIG_; i = i + 1) { outs(signame[i]); outs("\n"); }
    return 0;
  }
  if (i < ac && (strcmp(av[i], "-s") == 0 || strcmp(av[i], "-n") == 0)) {
    if (i + 1 >= ac) { errs("sh7: kill: missing signal\n"); return 2; }
    sg = sigparse(av[i + 1]);
    i = i + 2;
  } else if (i < ac && av[i][0] == '-' && av[i][1] != 0
             && strcmp(av[i], "--") != 0) {
    sg = sigparse(av[i] + 1);
    i = i + 1;
  }
  if (i < ac && strcmp(av[i], "--") == 0) i = i + 1;
  if (sg < 0) { errs("sh7: kill: bad signal\n"); return 2; }
  if (i >= ac) { errs("sh7: kill: missing pid\n"); return 2; }
  r = 0;
  for (; i < ac; i = i + 1) {
    if (!isnum(av[i]) || atoi(av[i]) != (int)getpid()) {
      errs("sh7: kill: ");
      errs(av[i]);
      errs(": no such process\n");
      r = 1;
      continue;
    }
    dosignal(sg);
    if (STOPPED) break;
  }
  return r;
}

/* ---- printf (POSIX) ----
 *
 * 書式の逆斜線 (\\ \a \b \f \n \r \t \v \NNN) と変換 (%d %i %o %u %x
 * %X %c %s %b %%，旗 -+ #0，幅と精度，* を含む) を持つ。引数が余れば
 * 書式を頭から繰り返す。%b は引数の中の逆斜線を解き，\c で出力を
 * 打ち切る */

/* 逆斜線を 1 つ解いて b へ足し，進んだ後の位置を返す。bmode は %b の
 * 引数 (\0NNN を読み，\c で *stop を立てる) */
static char *pesc(char *f, struct gbuf *b, int bmode, int *stop) {
  char c;
  int v;
  int k;
  f = f + 1;
  c = *f;
  switch (c) {
  case 'a': gput(b, "\a", 1); return f + 1;
  case 'b': gput(b, "\b", 1); return f + 1;
  case 'f': gput(b, "\f", 1); return f + 1;
  case 'n': gput(b, "\n", 1); return f + 1;
  case 'r': gput(b, "\r", 1); return f + 1;
  case 't': gput(b, "\t", 1); return f + 1;
  case 'v': gput(b, "\v", 1); return f + 1;
  case '\\': gput(b, "\\", 1); return f + 1;
  case 'c':
    if (bmode) { *stop = 1; return f + 1; }
    break;
  case 0:
    gput(b, "\\", 1);
    return f;
  default:
    break;
  }
  if (c >= '0' && c <= '7') {
    char ch;
    if (bmode && c == '0') f = f + 1;
    v = 0;
    for (k = 0; k < 3 && *f >= '0' && *f <= '7'; k = k + 1) {
      v = v * 8 + (*f - '0');
      f = f + 1;
    }
    ch = (char)v;
    gput(b, &ch, 1);
    return f;
  }
  gput(b, "\\", 1);
  gput(b, &c, 1);
  return f + 1;
}

/* 数の引数。'x や "x は字の符号。読めなければ誤りを出して読めた分を使う */
static long pnum(char *a, int *bad) {
  char *e;
  long v;
  if (a == 0) return 0;
  if (a[0] == '\'' || a[0] == '"') return (long)(unsigned char)a[1];
  if (a[0] == 0) return 0;
  v = strtol(a, &e, 0);
  if (*e != 0) {
    errs("sh7: printf: ");
    errs(a);
    errs(": expected numeric value\n");
    *bad = 1;
  }
  return v;
}

static int b_printf(int ac, char **av) {
  char *fmt;
  int ai;
  int bad;
  int stop;
  struct gbuf o;
  if (ac < 2) { errs("sh7: printf: missing format\n"); return 2; }
  fmt = av[1];
  ai = 2;
  bad = 0;
  stop = 0;
  o.p = 0; o.n = 0; o.cap = 0;
  gput(&o, "", 0);
  for (;;) {
    char *f;
    int used;
    used = 0;
    f = fmt;
    while (*f && !stop) {
      char spec[64];
      int sl;
      char conv;
      char *arg;
      char *t;
      int tl;
      if (*f == '\\') { f = pesc(f, &o, 0, &stop); continue; }
      if (*f != '%') { gput(&o, f, 1); f = f + 1; continue; }
      if (f[1] == '%') { gput(&o, "%", 1); f = f + 2; continue; }
      sl = 0;
      spec[sl] = '%';
      sl = sl + 1;
      f = f + 1;
      while (*f && strchr("-+ #0", *f) != 0 && sl < 8) {
        spec[sl] = *f; sl = sl + 1; f = f + 1;
      }
      if (*f == '*') {
        long w;
        w = pnum(ai < ac ? av[ai] : 0, &bad);
        if (ai < ac) { ai = ai + 1; used = 1; }
        sl = sl + sprintf(spec + sl, "%ld", w);
        f = f + 1;
      } else {
        while (*f >= '0' && *f <= '9' && sl < 30) {
          spec[sl] = *f; sl = sl + 1; f = f + 1;
        }
      }
      if (*f == '.') {
        spec[sl] = '.'; sl = sl + 1; f = f + 1;
        if (*f == '*') {
          long pr;
          pr = pnum(ai < ac ? av[ai] : 0, &bad);
          if (ai < ac) { ai = ai + 1; used = 1; }
          sl = sl + sprintf(spec + sl, "%ld", pr);
          f = f + 1;
        } else {
          while (*f >= '0' && *f <= '9' && sl < 50) {
            spec[sl] = *f; sl = sl + 1; f = f + 1;
          }
        }
      }
      conv = *f;
      if (conv == 0) { errs("sh7: printf: missing format character\n"); return 1; }
      f = f + 1;
      arg = 0;
      if (ai < ac) { arg = av[ai]; ai = ai + 1; used = 1; }
      /* 幅と精度の分だけ器を取る */
      tl = 64 + (arg ? (int)strlen(arg) : 0);
      {
        char *q;
        for (q = spec + 1; *q; q = q + 1)
          if (*q >= '0' && *q <= '9') { tl = tl + atoi(q); while (q[1] >= '0' && q[1] <= '9') q = q + 1; }
      }
      t = (char *)malloc((size_t)tl);
      if (t == 0) { fputs("sh7: out of memory\n", stderr); exit(2); }
      if (conv == 's' || conv == 'b') {
        char *sv;
        sv = arg ? arg : "";
        if (conv == 'b') {
          struct gbuf bb;
          char *q;
          bb.p = 0; bb.n = 0; bb.cap = 0;
          gput(&bb, "", 0);
          for (q = sv; *q && !stop; ) {
            if (*q == '\\') q = pesc(q, &bb, 1, &stop);
            else { gput(&bb, q, 1); q = q + 1; }
          }
          sv = bb.p;
          free(t);
          tl = 64 + bb.n;
          {
            char *q2;
            for (q2 = spec + 1; *q2; q2 = q2 + 1)
              if (*q2 >= '0' && *q2 <= '9') { tl = tl + atoi(q2); while (q2[1] >= '0' && q2[1] <= '9') q2 = q2 + 1; }
          }
          t = (char *)malloc((size_t)tl);
          if (t == 0) { fputs("sh7: out of memory\n", stderr); exit(2); }
        }
        spec[sl] = 's'; spec[sl + 1] = 0;
        gput(&o, t, sprintf(t, spec, sv));
        if (conv == 'b') free(sv);
      } else if (conv == 'c') {
        spec[sl] = 'c'; spec[sl + 1] = 0;
        if (arg != 0 && arg[0] != 0) gput(&o, t, sprintf(t, spec, arg[0]));
        else {
          spec[sl] = 's';
          gput(&o, t, sprintf(t, spec, ""));
        }
      } else if (conv == 'd' || conv == 'i') {
        spec[sl] = 'l'; spec[sl + 1] = 'd'; spec[sl + 2] = 0;
        gput(&o, t, sprintf(t, spec, pnum(arg, &bad)));
      } else if (conv == 'o' || conv == 'u' || conv == 'x' || conv == 'X') {
        spec[sl] = 'l'; spec[sl + 1] = conv; spec[sl + 2] = 0;
        gput(&o, t, sprintf(t, spec, (unsigned long)pnum(arg, &bad)));
      } else {
        char cb[2];
        free(t);
        cb[0] = conv; cb[1] = 0;
        errs("sh7: printf: %");
        errs(cb);
        errs(": invalid directive\n");
        outsn(o.p, o.n);
        free(o.p);
        return 1;
      }
      free(t);
    }
    if (stop || ai >= ac || !used) break;
  }
  outsn(o.p, o.n);
  free(o.p);
  return bad;
}

/* 組込みなら実行して 1 を返す */
static int builtin(int ac, char **av, int *st) {
  char *c;
  c = av[0];
  if (strcmp(c, ":") == 0 || strcmp(c, "true") == 0) { *st = 0; return 1; }
  if (strcmp(c, "false") == 0) { *st = 1; return 1; }
  if (strcmp(c, "echo") == 0) { *st = b_echo(ac, av); return 1; }
  if (strcmp(c, "cd") == 0) { *st = b_cd(ac, av); return 1; }
  if (strcmp(c, "pwd") == 0) { *st = b_pwd(ac, av); return 1; }
  if (strcmp(c, "set") == 0) { *st = b_set(ac, av); return 1; }
  if (strcmp(c, "shift") == 0) { *st = b_shift(ac, av); return 1; }
  if (strcmp(c, "unset") == 0) { *st = b_unset(ac, av); return 1; }
  if (strcmp(c, "export") == 0) { *st = b_export(ac, av); return 1; }
  if (strcmp(c, "eval") == 0) { *st = b_eval(ac, av); return 1; }
  if (strcmp(c, "read") == 0) { *st = b_read(ac, av); return 1; }
  if (strcmp(c, "exit") == 0) { *st = b_exit(ac, av); return 1; }
  if (strcmp(c, "return") == 0) { *st = b_return(ac, av); return 1; }
  if (strcmp(c, "umask") == 0) {
    /* stone のファイルは許可を持たない。値だけを覚えて返す */
    static char mask[8] = "0022";
    if (ac > 1 && isnum(av[1]) && strlen(av[1]) < sizeof mask) strcpy(mask, av[1]);
    else if (ac == 1) { outs(mask); outs("\n"); }
    *st = 0;
    return 1;
  }
  if (strcmp(c, "break") == 0 || strcmp(c, "continue") == 0) {
    int k;
    k = ac > 1 ? atoi(av[1]) : 1;
    if (k < 1) k = 1;
    if (k > loopdepth) k = loopdepth;   /* 繰返しの外では何もしない */
    loopskip = k;
    loopcont = k > 0 && c[0] == 'c';
    *st = 0;
    return 1;
  }
  if (strcmp(c, ".") == 0) { *st = b_dot(ac, av); return 1; }
  if (strcmp(c, "trap") == 0) { *st = b_trap(ac, av); return 1; }
  if (strcmp(c, "kill") == 0) { *st = b_kill(ac, av); return 1; }
  if (strcmp(c, "printf") == 0) { *st = b_printf(ac, av); return 1; }
  if (strcmp(c, "test") == 0 || strcmp(c, "[") == 0) {
    *st = b_test(ac, av); return 1;
  }
  if (strcmp(c, "local") == 0) {
    int i;
    for (i = 1; i < ac; i = i + 1) {
      char *eq;
      char *name;
      struct var *v;
      eq = strchr(av[i], '=');
      name = eq ? sdup(av[i], (int)(eq - av[i])) : av[i];
      /* 元の値を退避しておく。関数を出るときに戻す */
      locs = (struct loc *)grow(locs, &cloc, nloc + 1, (int)sizeof *locs);
      {
        v = vfind(name);
        locs[nloc].name = sdup0(name);
        locs[nloc].existed = (v != 0);
        locs[nloc].old = (v != 0) ? v->val : "";
        locs[nloc].exp = (v != 0) ? v->exp : 0;
        nloc = nloc + 1;
      }
      vset(name, eq ? eq + 1 : "");
    }
    *st = 0;
    return 1;
  }
  return 0;
}

/* ---- 実行 ---- */

static int runcmd(int fun);
static int runexittrap(int st);

/* リダイレクト表の [r0, r0+rn) を左から順に，いまの行き先 (curin・curout・
 * curerr) へ当てる。呼び手は前もって iosave で退避し，命令が終われば
 * iorestore で戻す。つなぎ替えの先を作れなければ誤りを出して -1 を返す
 * (命令は走らせない) */

/* fd n の今の行き先を写し取る / 写し取ったものを fd n にする */
static struct strm getstrm(int n) {
  struct strm t;
  memset(&t, 0, sizeof t);
  if (n >= 3) return xfd[n];
  if (n == 0) { t.kind = 1; t.name = curin; t.inpos = curinpos; return t; }
  t.kind = 2;
  t.name = n == 1 ? curout : curerr;
  t.ofd = n == 1 ? curofd : curefd;
  return t;
}

static void setstrm(int n, struct strm t) {
  if (n >= 3) xfd[n] = t;
  else if (n == 0) { curin = t.name; curinpos = t.inpos; }
  else if (n == 1) { curout = t.name; curofd = t.ofd; }
  else { curerr = t.name; curefd = t.ofd; }
}
static int applyrd(int r0, int rn) {
  int i;
  for (i = 0; i < rn; i = i + 1) {
    struct rdir *r;
    char *w;
    r = &rdt[r0 + i];
    if (r->type == R_IN) {
      int fd;
      w = expandone(r->word);
      /* 開けない入力はつなぎ替えの誤りにする (sh5 は空の入力にしていた) */
      fd = open(w, O_RDONLY);
      if (fd < 0) {
        errs("sh7: cannot open ");
        errs(w);
        errs("\n");
        return -1;
      }
      close(fd);
      if (r->fd == 0) setin(w);
      else {
        struct strm t;
        struct strm keep;
        keep = getstrm(0);
        setin(w);
        t = getstrm(0);
        setstrm(0, keep);
        setstrm(r->fd, t);
      }
    } else if (r->type == R_OUT || r->type == R_APP
               || r->type == R_ERR || r->type == R_ERRAPP) {
      int fd;
      fd = (r->type == R_ERR || r->type == R_ERRAPP) ? 2 : r->fd;
      w = expandone(r->word);
      if (prepout(w, r->type == R_APP || r->type == R_ERRAPP) < 0) {
        errs("sh7: cannot create ");
        errs(w);
        errs("\n");
        return -1;
      }
      {
        struct strm t;
        memset(&t, 0, sizeof t);
        t.kind = 2;
        t.name = w;
        setstrm(fd, t);
      }
    } else if (r->type == R_DUP) {
      /* N>&M と N<&M。相手の「いまの行き先」を写す (後から相手を替えても
       * 動かない)。N>&- は閉じる。閉じた 0〜2 は空装置にする */
      struct strm t;
      w = expandone(r->word);
      if (strcmp(w, "-") == 0) {
        memset(&t, 0, sizeof t);
        if (r->fd < 3) { t.name = "/dev/null"; t.kind = r->fd == 0 ? 1 : 2; }
        if (r->fd == 0) setin(t.name);
        else setstrm(r->fd, t);
        continue;
      }
      if (w[0] < '0' || w[0] > '9' || w[1] != 0 || getstrm(w[0] - '0').kind == 0) {
        errs("sh7: ");
        errs(w);
        errs(": bad file descriptor\n");
        return -1;
      }
      setstrm(r->fd, getstrm(w[0] - '0'));
    } else if (r->type == R_HERE || r->type == R_HEREQ) {
      /* here-doc は一時ファイルへ落として < と同じにする */
      char tn[64];
      int fd;
      char *body;
      tmpname(tn);
      /* 終端子が引用されていなければ本文の $ を展開する (POSIX)。
       * configure の config.mak / config.h はこれで組み立てられる */
      if (r->type == R_HERE) {
        noquote = 1;
        expand1(r->word);
        noquote = 0;
        body = sdup(ebuf, elen);
      } else {
        body = r->word;
      }
      fd = open(tn, O_WRONLY | O_CREAT | O_TRUNC, 0666);
      if (fd >= 0) {
        write(fd, body, strlen(body));
        close(fd);
      }
      setin(sdup0(tn));
      hdpush(curin);
    }
  }
  return 0;
}

/* 特殊組込み (POSIX 2.14) か。前に置いた代入が恒久になる */
static int isspecial(char *c) {
  return strcmp(c, ":") == 0 || strcmp(c, "eval") == 0
      || strcmp(c, "exit") == 0 || strcmp(c, "export") == 0
      || strcmp(c, "set") == 0 || strcmp(c, "shift") == 0
      || strcmp(c, "unset") == 0 || strcmp(c, ".") == 0
      || strcmp(c, "exec") == 0 || strcmp(c, "return") == 0
      || strcmp(c, "break") == 0 || strcmp(c, "continue") == 0
      || strcmp(c, "trap") == 0;
}

/* 簡単コマンド。代入だけの行は変数に入れて終わる */
/* set -x の写し。代入と語を展開した後の形で，つなぎ替える前の標準
 * エラー (io) へ "+ " を付けて 1 行に出す。語は引用しない (dash と同じ) */
static void xtrace(struct iost *io, char **an, char **av, int na) {
  struct gbuf b;
  int i;
  b.p = 0; b.n = 0; b.cap = 0;
  gput(&b, "+", 1);
  for (i = 0; i < na; i = i + 1) {
    gput(&b, " ", 1);
    gput(&b, an[i], (int)strlen(an[i]));
    gput(&b, "=", 1);
    gput(&b, av[i], (int)strlen(av[i]));
  }
  for (i = 0; i < argc_; i = i + 1) {
    gput(&b, " ", 1);
    gput(&b, argv_[i], (int)strlen(argv_[i]));
  }
  gput(&b, "\n", 1);
  if (io->err == 0) tofd(io->efd, b.p, b.n);
  else appendto(io->err, b.p, b.n);
  free(b.p);
}

static int runsimple(int n) {
  int i;
  int st;
  struct iost io;
  int nassign;
  int wn;
  char **aw;                    /* 代入の語 (NAME=値 の値はまだ展開しない) */
  char **an;
  char **av_;
  int *aex;                     /* 退避: あったか */
  char **aold;                  /* 退避: 元の値 */
  int *aexp;                    /* 退避: 輸出の印 */

  argc_ = 0;
  nassign = 0;
  lastsub = 0;
  wn = nd[n].wn;
  aw = (char **)malloc(((size_t)wn + 1) * sizeof *aw);
  an = (char **)malloc(((size_t)wn + 1) * sizeof *an);
  av_ = (char **)malloc(((size_t)wn + 1) * sizeof *av_);
  aex = (int *)malloc(((size_t)wn + 1) * sizeof *aex);
  aold = (char **)malloc(((size_t)wn + 1) * sizeof *aold);
  aexp = (int *)malloc(((size_t)wn + 1) * sizeof *aexp);
  if (aw == 0 || an == 0 || av_ == 0 || aex == 0 || aold == 0 || aexp == 0) {
    fputs("sh7: out of memory\n", stderr);
    exit(2);
  }
  /* 先頭に並ぶ VAR=val は代入である。値はコマンドの語を展開してから
   * 展開する (POSIX 2.9.1。`X=1 echo $X` は元の X を出す) */
  for (i = 0; i < wn; i = i + 1) {
    char *w;
    char *eq;
    w = wtab[nd[n].w0 + i];
    eq = strchr(w, '=');
    if (argc_ == 0 && eq != 0 && eq != w && isname1((int)(unsigned char)w[0])) {
      int ok;
      char *q;
      ok = 1;
      for (q = w; q < eq; q = q + 1)
        if (!isnamec((int)(unsigned char)*q)) { ok = 0; break; }
      if (ok) {
        an[nassign] = sdup(w, (int)(eq - w));
        aw[nassign] = eq + 1;
        nassign = nassign + 1;
        continue;
      }
    }
    addarg(w);
    if (STOPPED) break;         /* ${x?} の誤り */
  }

  /* リダイレクトを当てる。命令が終われば戻す */
  iosave(&io);
  if (STOPPED || applyrd(nd[n].r0, nd[n].rn) < 0) {
    iorestorem(&io, rdmask(nd[n].r0, nd[n].rn));
    st = 1;
    /* つなぎ替えの誤りは状態 2。特殊組込みならシェルが終わる
     * (POSIX 2.8.1，dash と同じ) */
    if (!STOPPED) {
      st = 2;
      if (argc_ > 0 && isspecial(argv_[0])) { exiting = 1; exitst = 2; }
    }
    goto done;
  }

  for (i = 0; i < nassign; i = i + 1) av_[i] = expandone(aw[i]);
  if (opt_x) xtrace(&io, an, av_, nassign);

  /* exec。命令が無ければつなぎ替えをシェルに残す。命令があれば走らせて
   * そのまま終わる (stone は自分の像を置き換えられないので，走らせた
   * 後で抜ける)。EXIT の trap は走らせない (dash と同じ) */
  if (argc_ > 0 && strcmp(argv_[0], "exec") == 0) {
    /* 代入は恒久である。命令があればその環境へも輸出する (dash と同じ。
     * 命令が無ければ輸出しない) */
    for (i = 0; i < nassign; i = i + 1) {
      vset(an[i], av_[i]);
      if (argc_ > 1) vfind(an[i])->exp = 1;
    }
    if (argc_ == 1) { st = 0; goto done; }
    for (i = 1; i < argc_; i = i + 1) argv_[i - 1] = argv_[i];
    argc_ = argc_ - 1;
    st = runcmd(0);
    iorestorem(&io, rdmask(nd[n].r0, nd[n].rn));
    exiting = 1;
    exitst = st;
    noexittrap = 1;
    goto done;
  }

  /* 代入だけの行と特殊組込みの前の代入は恒久である。代入だけの行の
   * 終了状態は最後のコマンド置換のものである (POSIX 2.9.1) */
  if (argc_ == 0 || isspecial(argv_[0])) {
    for (i = 0; i < nassign; i = i + 1) vset(an[i], av_[i]);
    st = lastsub;
    if (argc_ != 0) st = runcmd(1);
    iorestorem(&io, rdmask(nd[n].r0, nd[n].rn));
    goto done;
  }

  /* それ以外では，そのコマンドの間だけ値を入れて輸出する */
  for (i = 0; i < nassign; i = i + 1) {
    struct var *v;
    v = vfind(an[i]);
    aex[i] = (v != 0);
    aold[i] = v ? v->val : 0;
    aexp[i] = v ? v->exp : 0;
    vset(an[i], av_[i]);
    vfind(an[i])->exp = 1;
  }
  st = runcmd(1);
  for (i = nassign - 1; i >= 0; i = i - 1)
    vrestore(an[i], aex[i], aold[i], aexp[i]);
  iorestorem(&io, rdmask(nd[n].r0, nd[n].rn));
done:
  free(aw); free(an); free(av_); free(aex); free(aold); free(aexp);
  return st;
}

/* 台本 path を走らせる argv を作る。path の先頭が "#!解釈系 [引数]" なら
 * {解釈系, [引数,] path, av[1]...}，そうでなければ {"/bin/sh", path, ...}。
 * 引数は Linux と同じく解釈系の後ろの残りを 1 つとして渡す */
static char **scriptargv(char *path, int ac, char **av) {
  char **sv;
  char hb[256];
  char *ip;
  char *ia;
  int fd;
  int n;
  int k;
  int j;
  ip = "/bin/sh";
  ia = 0;
  fd = open(path, O_RDONLY);
  if (fd >= 0) {
    n = (int)read(fd, hb, sizeof hb - 1);
    close(fd);
    if (n > 2 && hb[0] == '#' && hb[1] == '!') {
      char *e;
      hb[n] = 0;
      e = strchr(hb, '\n');
      if (e != 0) {
        *e = 0;
        for (k = 2; hb[k] == ' ' || hb[k] == '\t'; k = k + 1) ;
        j = k;
        while (hb[j] != 0 && hb[j] != ' ' && hb[j] != '\t') j = j + 1;
        if (j > k) {
          ip = sdup(hb + k, j - k);
          while (hb[j] == ' ' || hb[j] == '\t') j = j + 1;
          k = (int)strlen(hb);
          while (k > j && (hb[k - 1] == ' ' || hb[k - 1] == '\t' || hb[k - 1] == '\r'))
            k = k - 1;
          if (k > j) ia = sdup(hb + j, k - j);
        }
      }
    }
  }
  sv = (char **)malloc(((size_t)ac + 3) * sizeof *sv);
  if (sv == 0) { fputs("sh7: out of memory\n", stderr); exit(2); }
  j = 0;
  sv[j] = ip; j = j + 1;
  if (ia != 0) { sv[j] = ia; j = j + 1; }
  sv[j] = path; j = j + 1;
  for (k = 1; k < ac; k = k + 1) { sv[j] = av[k]; j = j + 1; }
  sv[j] = 0;
  return sv;
}

/* 展開とリダイレクトの適用を済ませた簡単コマンドを走らせる。
 * 語は argv_[0..argc_) にあり，行き先は curin・curout・curerr にある。
 * fun が 0 なら関数を引かない (exec)。
 *
 * 語は自前の配列へ写してから使う。組込み (eval・. ・trap の動作) の中で
 * 別の命令が argv_ を使い回し，伸ばすと番地が変わるからである */
static int runcmd(int fun) {
  int st;
  int k;
  int fl;
  int ac;
  char **av;

  ac = argc_;
  av = (char **)malloc(((size_t)ac + 1) * sizeof *av);
  if (av == 0) { fputs("sh7: out of memory\n", stderr); exit(2); }
  for (k = 0; k < ac; k = k + 1) av[k] = argv_[k];
  av[ac] = 0;

  /* 関数か? */
  for (k = 0; fun && k < nfun; k = k + 1) {
    if (strcmp(funs[k].name, av[0]) == 0) {
      int i2;
      int savedn;
      char **saved;
      char **np_;
      int vmark;
      savedn = nposn;
      saved = pos;
      np_ = (char **)malloc(((size_t)ac + 1) * sizeof *np_);
      if (np_ == 0) { fputs("sh7: out of memory\n", stderr); exit(2); }
      np_[0] = pos[0];
      for (i2 = 1; i2 < ac; i2 = i2 + 1) np_[i2] = av[i2];
      np_[ac] = 0;
      pos = np_;
      nposn = ac - 1;
      vmark = nloc;                             /* local の境界 */
      infunc = infunc + 1;
      st = runtree(funs[k].body);
      infunc = infunc - 1;
      if (returning) { returning = 0; st = retst; }
      /* **local と宣言されたものだけ**を戻す。関数の中の素の代入は
       * 大域に残る (POSIX) */
      while (nloc > vmark) {
        nloc = nloc - 1;
        vrestore(locs[nloc].name, locs[nloc].existed, locs[nloc].old,
                 locs[nloc].exp);
      }
      nposn = savedn;
      pos = saved;
      free(np_);
      free(av);
      return st;
    }
  }

  /* 組込みか，あるいは組込みとして持っている道具か。
   * 行き先は outs()・errs() が curout・curerr を見て振り分ける */
  if (builtin(ac, av, &st) || tool(ac, av, &st)) { free(av); return st; }

  /* 外部コマンド。spawnf がファイル名で入出力を受ける。つなぎ替えた
   * 先は作ってあるので追記で渡す。継いだ fd を入れ替えている (>&2 や
   * 2>&1) ときは SPAWN_O2・SPAWN_E1 で伝える (11.5) */
  fl = 0;
  if (curout != 0) fl = fl | SPAWN_OAPP;
  else if (curofd == 2) fl = fl | SPAWN_O2;
  if (curerr != 0) fl = fl | SPAWN_EAPP;
  else if (curefd == 1) fl = fl | SPAWN_E1;
  /* 組込みは stdio を通って出るが，外部コマンドは fd 1 へ直に出る。
   * 流しておかないと順序が入れ替わる */
  fflush(stdout);
  fflush(stderr);
  /* 輸出された変数だけを環境として渡す (11.3)。spawnf は envp が 0 なら
   * environ を渡すので，空の環境でも 0 ではなく {0} を渡す */
  errno = 0;
#ifdef SH_HOST
  st = spawnf(av[0], av, curin, curout, curerr, buildenv(), fl);
#else
  /* 斜線を含まない名前は PATH から探す (12.8)。カーネルは名前をその
   * ままファイルとして引くので，探した経路を渡す。argv[0] は名前のまま */
  {
    char *full;
    st = -1;
    full = pathfind(av[0], buildenv());
    if (full != 0) {
      st = spawnf(full, av, curin, curout, curerr, buildenv(), fl);
      if (st < 0 && errno == ENOEXEC) {
        /* ELF でないファイルは台本として読ませる。カーネルは #! を見ない
         * ので，先頭が #! なら書かれた解釈系 (と引数 1 つ) で，そうで
         * なければ /bin/sh で走らせる (POSIX 2.9.1.1)。Kconfig は scripts
         * の下の台本を名前で呼ぶ */
        char **sv;
        sv = scriptargv(full, ac, av);
        st = spawnf(sv[0], sv, curin, curout, curerr, buildenv(), fl);
        free(sv);
      }
    }
  }
#endif
  if (st < 0) {
    errs(av[0]);
    errs(": not found\n");
    st = 127;
  }
  free(av);
  return st;
}

/* set -e (11.7)。条件の中 (if・while・until の条件，&& と || の左，
 * ! の後ろ，パイプの左) でなければ，失敗した命令でシェルを抜ける */
static int chkerr(int st) {
  if (st != 0 && opt_e && noerr == 0 && !STOPPED) {
    exiting = 1;
    exitst = st;
  }
  return st;
}

/* 条件として走らせる (set -e を効かせない) */
static int runcond(int n) {
  int st;
  noerr = noerr + 1;
  st = runtree(n);
  noerr = noerr - 1;
  return st;
}

/* パイプ: 左を一時ファイルへ流し切ってから右を走らせる (9.3) */
static int runpipe(int n) {
  char tn[64];
  struct iost io;
  char *si;
  long *sp;
  int st;
  tmpname(tn);
  iosave(&io);
  prepout(tn, 0);
  curout = sdup0(tn);
  runcond(nd[n].a);             /* 左の失敗は set -e に効かない */
  iorestore(&io);
  if (STOPPED) { unlink(tn); return lastst; }
  si = curin;
  sp = curinpos;
  setin(sdup0(tn));
  st = runtree(nd[n].b);
  curin = si;
  curinpos = sp;
  unlink(tn);
  return st;
}

static void *dupmem(void *p, int n, int size) {
  void *q;
  q = malloc((size_t)(n > 0 ? n : 1) * (size_t)size);
  if (q == 0) { fputs("sh7: out of memory\n", stderr); exit(2); }
  if (n > 0) memcpy(q, p, (size_t)n * (size_t)size);
  return q;
}

static void subenter(struct shst *t) {
  int i;
  t->vars = (struct var *)dupmem(vars, nvar, (int)sizeof *vars);
  t->nvar = nvar;
  t->funs = (struct fun *)dupmem(funs, nfun, (int)sizeof *funs);
  t->nfun = nfun;
  t->locs = (struct loc *)dupmem(locs, nloc, (int)sizeof *locs);
  t->nloc = nloc;
  /* shift と set -- が親の配列を書き換えないように写しを使う */
  t->pos = pos;
  t->nposn = nposn;
  pos = (char **)dupmem(pos, nposn + 1, (int)sizeof *pos);
  t->opt_e = opt_e;
  t->opt_x = opt_x;
  t->opt_f = opt_f;
  for (i = 0; i < NSIG_; i = i + 1) {
    t->traps[i] = traps[i];
    if (traps[i] != 0 && traps[i][0] != 0) traps[i] = 0;
  }
  t->cwdok = getcwd(t->cwd, sizeof t->cwd) != 0;
  iosave(&t->io);
}

static int subleave(struct shst *t, int st) {
  int i;
  if (exiting) st = exitst;
  else if (returning) st = retst;
  exiting = 0;
  returning = 0;
  if (!noexittrap) st = runexittrap(st);
  noexittrap = 0;
  vars = (struct var *)grow(vars, &cvar, t->nvar, (int)sizeof *vars);
  if (t->nvar > 0) memcpy(vars, t->vars, (size_t)t->nvar * sizeof *vars);
  nvar = t->nvar;
  funs = (struct fun *)grow(funs, &cfun, t->nfun, (int)sizeof *funs);
  if (t->nfun > 0) memcpy(funs, t->funs, (size_t)t->nfun * sizeof *funs);
  nfun = t->nfun;
  locs = (struct loc *)grow(locs, &cloc, t->nloc, (int)sizeof *locs);
  if (t->nloc > 0) memcpy(locs, t->locs, (size_t)t->nloc * sizeof *locs);
  nloc = t->nloc;
  free(t->vars);
  free(t->funs);
  free(t->locs);
  pos = t->pos;
  nposn = t->nposn;
  opt_e = t->opt_e;
  opt_x = t->opt_x;
  opt_f = t->opt_f;
  for (i = 0; i < NSIG_; i = i + 1) traps[i] = t->traps[i];
  if (t->cwdok) chdir(t->cwd);
  iorestore(&t->io);
  lastst = st;
  return st;
}

static int runsub(int n) {
  struct shst t;
  int st;
  subenter(&t);
  st = runtree(nd[n].a);
  return subleave(&t, st);
}

/* 節に付いたリダイレクトを適用して中を走らせる (簡単コマンド以外) */
static int runrd(int n);

static int runtree(int n) {
  int st;
  int ran;
  if (n < 0 || STOPPED) return lastst;
  if (nd[n].rn > 0 && nd[n].kind != N_SIMPLE) return runrd(n);
  switch (nd[n].kind) {
  case N_SIMPLE:
    st = runsimple(n);
    lastst = st;
    return chkerr(st);
  case N_SEQ:
    runtree(nd[n].a);
    if (STOPPED) return lastst;
    return runtree(nd[n].b);
  case N_AND:
    st = runcond(nd[n].a);
    if (st != 0 || STOPPED) { lastst = st; return st; }
    return runtree(nd[n].b);
  case N_OR:
    st = runcond(nd[n].a);
    if (st == 0 || STOPPED) { lastst = st; return st; }
    return runtree(nd[n].b);
  case N_NOT:
    st = runcond(nd[n].a);
    if (STOPPED) return lastst;
    lastst = st ? 0 : 1;
    return lastst;
  case N_PIPE:
    st = runpipe(n);
    if (STOPPED) return lastst;
    lastst = st;
    return chkerr(st);
  case N_GROUP:
    return runtree(nd[n].a);
  case N_SUBSHELL:
    st = runsub(n);
    return chkerr(st);
  /* **中身を 1 つも走らせなかった複合コマンドの状態は 0 である。**
   * 条件の状態がそのまま残ってはいけない。configure の最後の行が
   *   if test "$source_path_used" = "yes" ; then ... fi
   * で，これが偽のとき configure 全体が 1 で終わっていた。lastst を
   * 明示的に 0 へ置くのは，$? が返り値ではなく lastst を見るからである */
  case N_IF:
    st = runcond(nd[n].a);
    if (STOPPED) return lastst;
    if (st == 0) return runtree(nd[n].b);
    if (nd[n].c < 0) { lastst = 0; return 0; }
    return runtree(nd[n].c);
  case N_WHILE:
  case N_UNTIL:
    st = 0;
    ran = 0;
    loopdepth = loopdepth + 1;
    for (;;) {
      int c;
      c = runcond(nd[n].a);
      if (STOPPED) { if (loopend()) break; continue; }
      if ((nd[n].kind == N_WHILE) ? c != 0 : c == 0) break;
      st = runtree(nd[n].b);
      ran = 1;
      if (loopend()) break;
    }
    loopdepth = loopdepth - 1;
    if (STOPPED) return lastst;
    if (!ran) st = 0;
    lastst = st;
    return st;
  case N_FUNC: {
    int k;
    /* 同じ名前があれば置き換える (sh5 は後ろに足したので，先に定義した
     * ものが引かれ続けた) */
    for (k = 0; k < nfun; k = k + 1)
      if (strcmp(funs[k].name, wtab[nd[n].w0]) == 0) break;
    if (k == nfun) {
      funs = (struct fun *)grow(funs, &cfun, nfun + 1, (int)sizeof *funs);
      nfun = nfun + 1;
    }
    funs[k].name = wtab[nd[n].w0];
    funs[k].body = nd[n].a;
    nfundef = nfundef + 1;
    lastst = 0;
    return 0;
  }
  case N_FOR: {
    int i;
    int k;
    char *var;
    char **items;
    int nit;
    var = wtab[nd[n].w0];
    argc_ = 0;
    for (i = 1; i < nd[n].wn; i = i + 1) addarg(wtab[nd[n].w0 + i]);
    if (STOPPED) return lastst;
    nit = argc_;
    items = (char **)dupmem(argv_, nit, (int)sizeof *argv_);
    st = 0;
    loopdepth = loopdepth + 1;
    for (k = 0; k < nit; k = k + 1) {
      vset(var, items[k]);
      st = runtree(nd[n].b);
      if (loopend()) break;
    }
    loopdepth = loopdepth - 1;
    free(items);
    if (STOPPED) return lastst;
    lastst = st;                /* 回らなかった for は 0 */
    return st;
  }
  case N_CASE: {
    int it;
    char *subj;
    subj = expandone(wtab[nd[n].w0]);
    for (it = nd[n].a; it >= 0; it = nd[it].next) {
      int i;
      for (i = 0; i < nd[it].wn; i = i + 1) {
        char *pat;
        pat = expandpat(wtab[nd[it].w0 + i]);
        if (patmatch(pat, subj)) return runtree(nd[it].a);
      }
    }
    lastst = 0;                 /* どの分岐にも当たらなければ 0 */
    return 0;
  }
  default:
    return 0;
  }
}

/* 節のリダイレクトを行き先へ当ててから中を走らせる。
 * 走らせている間だけ有効である */
static int runrd(int n) {
  struct iost io;
  int st;
  int rn;
  iosave(&io);
  if (applyrd(nd[n].r0, nd[n].rn) < 0) {
    iorestorem(&io, rdmask(nd[n].r0, nd[n].rn));
    lastst = 2;
    return chkerr(2);
  }
  rn = nd[n].rn;
  nd[n].rn = 0;                 /* 中で runtree を呼ぶので一度外す */
  st = runtree(n);
  nd[n].rn = rn;
  iorestorem(&io, rdmask(nd[n].r0, nd[n].rn));
  return st;
}

/* 文字列を構文木にして歩く。eval・. ・trap の動作・$() がこれを使う
 * (10.2)。走らせ終わったら使った節を返す。ただし中で関数を定義した
 * ときは返さない (本体の節が後から使われる。sh5 はここで返していたので，
 * eval で定義した関数の本体が後の構文解析で上書きされえた) */
static int runstr(char *s) {
  int snhp;
  char *sip;
  char *stok;
  int stype;
  int snnd;
  int sdef;
  int t;
  int st;
  sip = ip; stok = tok; stype = toktype;
  snhp = nhp;
  nhp = 0;
  snnd = nnd;
  sdef = nfundef;
  ip = s;
  lex();
  st = lastst;
  for (;;) {
    skipnl();
    if (toktype == T_EOF) break;
    t = p_list();
    if (t < 0) break;
    st = runtree(t);
    if (STOPPED) break;
  }
  if (nfundef == sdef) nnd = snnd;
  ip = sip; tok = stok; toktype = stype;
  nhp = snhp;
  return st;
}

/* EXIT の trap を走らせる。st はそこまでの終了状態で，trap の中の
 * $? になる。trap の中で exit すればその状態になる */
static int runexittrap(int st) {
  char *a;
  a = traps[0];
  if (a == 0 || a[0] == 0) return st;
  traps[0] = 0;
  exiting = 0;
  returning = 0;
  lastst = st;
  runstr(a);
  if (exiting) st = exitst;
  exiting = 0;
  returning = 0;
  return st;
}

/* src に読み込んだ脚本を頭から走らせ，終了状態を返す */
static int runtop(void) {
  int t;
  int st;
  ip = src;
  lex();
  for (;;) {
    skipnl();
    if (toktype == T_EOF) break;
    t = p_list();
    if (t < 0) break;
    runtree(t);
    if (STOPPED) break;
  }
  st = exiting ? exitst : (returning ? retst : lastst);
  exiting = 0;
  returning = 0;
  if (!noexittrap) st = runexittrap(st);
  fflush(stdout);
  fflush(stderr);
  return st;
}

/* 位置パラメータを av[0..n) に置き換える ($0 はそのまま) */
static void setpos(char **av, int n) {
  char **np_;
  int i;
  np_ = (char **)malloc(((size_t)n + 2) * sizeof *np_);
  if (np_ == 0) { fputs("sh7: out of memory\n", stderr); exit(2); }
  np_[0] = (pos != 0) ? pos[0] : "sh6";
  for (i = 0; i < n; i = i + 1) np_[i + 1] = av[i];
  np_[n + 1] = 0;
  pos = np_;
  nposn = n;
}

/* 選択肢の文字 (-e なら on = 1，+e なら on = 0)。知らないものは
 * 読み飛ばす (-u など。sh5 と同じ) */
static void setopt(int c, int on) {
  if (c == 'e') opt_e = on;
  if (c == 'f') opt_f = on;
  if (c == 'x') opt_x = on;
}

int main(int argc, char **argv) {
  int fd;
  int i;
  int cflag;
  char *dflt[1];

  dflt[0] = (argc > 0) ? argv[0] : "sh6";
  pos = 0;
  setpos(dflt, 0);
  pos[0] = dflt[0];
  importenv();
  vset("IFS", " \t\n");           /* 環境の IFS は使わない (POSIX) */

  /* 道具の名前 (/bin/grep など) で呼ばれたら，その道具として働く。configure は
   * grep を実行ファイルとして PATH から探す。名前に sh の付くものはシェルである */
  if (argc > 0) {
    char *b;
    int st;
    b = strrchr(argv[0], '/');
    b = b != 0 ? b + 1 : argv[0];
    if (strcmp(b, "sh") != 0 && isknown(b)) {
      argv[0] = b;
      if (tool(argc, argv, &st) || builtin(argc, argv, &st)) { fflush(stdout); return st; }
    }
  }

  /* 先頭の選択肢。-c と，set と同じ 1 文字の選択肢 (-e・-f) を読む */
  cflag = 0;
  i = 1;
  while (i < argc && (argv[i][0] == '-' || argv[i][0] == '+')
         && argv[i][1] != 0) {
    char *q;
    if (strcmp(argv[i], "--") == 0) { i = i + 1; break; }
    for (q = argv[i] + 1; *q; q = q + 1) {
      if (*q == 'c') cflag = 1;
      else setopt(*q, argv[i][0] == '-');
    }
    i = i + 1;
  }

  if (cflag) {
    /* sh -c 文字列 [名前 [引数...]]。名前が $0，その後が $1.. になる */
    if (i >= argc) {
      fputs("sh7: -c requires an argument\n", stderr);
      return 2;
    }
    src = argv[i];
    srclen = (int)strlen(src);
    i = i + 1;
    {
      char *nm;
      nm = 0;
      if (i < argc) { nm = argv[i]; i = i + 1; }
      setpos(argv + i, argc - i);
      if (nm != 0) pos[0] = nm;
    }
    return runtop();
  }

  if (i < argc) {
    fd = open(argv[i], O_RDONLY);
    if (fd < 0) {
      fputs("sh7: cannot open ", stderr);
      fputs(argv[i], stderr);
      fputs("\n", stderr);
      return 1;
    }
    {
      char *nm;
      nm = argv[i];
      i = i + 1;
      setpos(argv + i, argc - i);
      pos[0] = nm;
    }
  } else {
    fd = 0;
  }

  {
    struct gbuf b;
    b.p = 0; b.n = 0; b.cap = 0;
    gread(&b, fd);
    if (fd != 0) close(fd);
    src = b.p;
    srclen = b.n;
  }
  return runtop();
}

/* ---- 外部の道具 (組込みとして持つ。docs/stage016-os.md 11.2) ----
 *
 * configure が呼ぶのは uname / cat / grep / rm / mkdir / head / diff /
 * mv / cp / ln の 10 個である (11.1 で数え直した)。**tr も sed も awk も
 * 呼ばれない。**
 *
 * 別のプログラムにせず組込みにしたのは，configure も make も
 * コマンドをシェル経由で起動するので外から見た振舞いが変わらないから
 * である。代償は「シェルを介さない呼び手から使えない」ことで，要る
 * ようになったら main() を被せて別々にリンクすればよい (11.2)。
 */

/* ファイル全体を読んで返す。長さを *np へ。開けなければ 0 */
/* 現在の入力をすべて読む。**file operand が無いときはここから読む** ——
 * POSIX はどの道具も「FILE が無いか - なら標準入力を読む」と定める。
 * curin が立っていればそこから，無ければ fd 0 から。器は readall と
 * 同じく呼ぶたびに確保する */
static char *readin(int *np) {
  int fd;
  struct gbuf b;
  if (curin == 0) fd = 0;
  else {
    fd = open(curin, O_RDONLY);
    if (fd < 0) return 0;
  }
  b.p = 0; b.n = 0; b.cap = 0;
  gread(&b, fd);
  if (fd != 0) close(fd);
  *np = b.n;
  return b.p;
}

static char *readall(char *path, int *np) {
  int fd;
  struct gbuf b;
  fd = open(path, O_RDONLY);
  if (fd < 0) return 0;
  b.p = 0; b.n = 0; b.cap = 0;
  gread(&b, fd);
  close(fd);
  *np = b.n;
  return b.p;
}

/* 中身をいまの出力先へ流す */
static void emit(char *s, int n) {
  outsn(s, n);
}

static int t_cat(int ac, char **av) {
  int i;
  int n;
  char *b;
  int st;
  st = 0;
  i = 1;
  if (i < ac && strcmp(av[i], "--") == 0) i = i + 1;
  if (i >= ac) {
    /* 標準入力から。curin が立っていればそこから，無ければ fd 0 */
    b = readin(&n);
    if (b) emit(b, n);
    return 0;
  }
  for (; i < ac; i = i + 1) {
    /* - は標準入力 (gen_initramfs_list.sh の `cat X | cat - > Y`) */
    if (strcmp(av[i], "-") == 0) b = readin(&n);
    else b = readall(av[i], &n);
    if (b == 0) { errs("cat: cannot open\n"); st = 1; continue; }
    emit(b, n);
  }
  return st;
}

static int t_head(int ac, char **av) {
  int i;
  int n;
  int k;
  int lines;
  char *b;
  lines = 10;
  i = 1;
  /* 行数は -n N・-nN (POSIX) と古い形の -N で受ける。Kbuild は
   * `$(CC) --version | head -n 1` の形で使う */
  if (i < ac && av[i][0] == '-' && av[i][1] >= '0' && av[i][1] <= '9') {
    lines = atoi(av[i] + 1);
    i = i + 1;
  } else if (i < ac && av[i][0] == '-' && av[i][1] == 'n') {
    char *v;
    v = av[i] + 2;
    if (*v == 0) {
      i = i + 1;
      if (i >= ac) { errs("head: -n needs a number\n"); return 1; }
      v = av[i];
    }
    if (*v < '0' || *v > '9') { errs("head: bad line count\n"); return 1; }
    lines = atoi(v);
    i = i + 1;
  }
  if (i < ac && strcmp(av[i], "--") == 0) i = i + 1;
  /* FILE が無ければ標準入力を読む (POSIX) */
  if (i >= ac) b = readin(&n);
  else b = readall(av[i], &n);
  if (b == 0) return 1;
  k = 0;
  for (i = 0; i < n && k < lines; i = i + 1)
    if (b[i] == '\n') k = k + 1;
  emit(b, i);
  return 0;
}

/* path を中身ごと消す (rm -r)。ディレクトリかどうかは lstat で見る
 * (ホストで記号リンクの先を辿って消さないため。sfs2 では stat と同じ)。
 * 名前を先に全部集めてから消す —— readdir の途中で項目を消すと，
 * 続きをどこから読むかが表の並びに依る */
static int rmtree(char *path) {
  struct stat sb;
  DIR *d;
  struct dirent *e;
  char **nm;
  int nn;
  int cn;
  int i;
  int st;
  int pl;
  if (lstat(path, &sb) < 0) return -1;
  if (!S_ISDIR(sb.st_mode)) return unlink(path) < 0 ? -1 : 0;
  d = opendir(path);
  if (d == 0) return -1;
  nm = 0;
  nn = 0;
  cn = 0;
  while ((e = readdir(d)) != 0) {
    if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
    nm = (char **)grow(nm, &cn, nn + 1, (int)sizeof *nm);
    nm[nn] = (char *)malloc(strlen(e->d_name) + 1);
    if (nm[nn] == 0) break;
    strcpy(nm[nn], e->d_name);
    nn = nn + 1;
  }
  closedir(d);
  st = 0;
  pl = (int)strlen(path);
  for (i = 0; i < nn; i = i + 1) {
    char *sub;
    sub = (char *)malloc((size_t)(pl + strlen(nm[i]) + 2));
    if (sub == 0) { st = -1; break; }
    strcpy(sub, path);
    sub[pl] = '/';
    strcpy(sub + pl + 1, nm[i]);
    if (rmtree(sub) < 0) st = -1;
    free(sub);
  }
  for (i = 0; i < nn; i = i + 1) free(nm[i]);
  free(nm);
  if (st < 0) return -1;
  return rmdir(path) < 0 ? -1 : 0;
}

/* rm [-f] [-r|-R] [--] FILE...
 * -r が無ければディレクトリは消さない (unlink が EISDIR で断る)。
 * -f は在らない名前を誤りにせず，報告もしない。Kbuild の try-run が
 * `rm -rf .tmp_$$` で作業用のディレクトリを片づける */
static int t_rm(int ac, char **av) {
  int i;
  int st;
  int force;
  int rec;
  int k;
  st = 0;
  force = 0;
  rec = 0;
  for (i = 1; i < ac && av[i][0] == '-' && av[i][1] != 0; i = i + 1) {
    if (strcmp(av[i], "--") == 0) { i = i + 1; break; }
    for (k = 1; av[i][k]; k = k + 1) {
      if (av[i][k] == 'f') force = 1;
      else if (av[i][k] == 'r' || av[i][k] == 'R') rec = 1;
      else {
        errs("rm: unknown option\n");
        return 2;
      }
    }
  }
  for (; i < ac; i = i + 1) {
    int r;
    if (force) {
      /* 在らない名前は黙って飛ばす */
      struct stat sb;
      if (lstat(av[i], &sb) < 0) continue;
    }
    r = rec ? rmtree(av[i]) : unlink(av[i]);
    if (r < 0) {
      errs("rm: cannot remove '");
      errs(av[i]);
      errs("'\n");
      st = 1;
    }
  }
  return st;
}

static int t_mkdir(int ac, char **av) {
  int i;
  int st;
  st = 0;
  for (i = 1; i < ac; i = i + 1) {
    if (av[i][0] == '-') continue;              /* -p は既定の振舞い */
    /* -p 相当: 途中の段も作る */
    {
      char buf[512];
      int k;
      int n;
      n = (int)strlen(av[i]);
      if (n >= 512) { st = 1; continue; }
      strcpy(buf, av[i]);
      for (k = 1; k <= n; k = k + 1) {
        if (buf[k] == '/' || buf[k] == 0) {
          char sav;
          sav = buf[k];
          buf[k] = 0;
          mkdir(buf, 0777);                     /* 既にあれば EEXIST。無視 */
          buf[k] = sav;
        }
      }
    }
  }
  return st;
}

/* **正規表現で探す** (第 3 世代。docs/stage017-gcc.md 5.6)。
 *
 * sh2 の grep は固定文字列としてしか探さなかった。autoconf の
 * configure は grep に正規表現を渡すので，そのままでは「合うはずの
 * 行が合わない」—— 落ちるのではなく**静かに違う答**になる。
 *
 * 機構は re2 で，sed と同じものである。**-E (拡張正規表現) を
 * 受けるようになった** —— re2 が ERE を持ったからで，sh3 の頃は
 * BRE として読むと `+` や `|` の意味が変わるので名指しで拒んでいた */
static void lower(char *s, int n) {
  int i;
  for (i = 0; i < n; i = i + 1) if (s[i] >= 'A' && s[i] <= 'Z') s[i] = (char)(s[i] + 32);
}

static int t_grep(int ac, char **av) {
  int i;
  int n;
  int quiet;
  int inv;
  int ext;
  int fix;
  int icase;
  int count;
  int list;
  int num;
  int noname;
  int name;
  int silent;
  int whole;
  int many;
  int rehead[16];
  char *pats[16];               /* -e は並べて書ける。どれかに合えばよい */
  int np;
  int k;
  char *b;
  int st;
  int bad;
  int ls;
  quiet = inv = ext = fix = icase = count = list = num = noname = name = silent = whole = 0;
  if (ac > 0 && strcmp(av[0], "egrep") == 0) ext = 1;
  if (ac > 0 && strcmp(av[0], "fgrep") == 0) fix = 1;
  np = 0;
  for (i = 1; i < ac; i = i + 1) {
    char *q;
    if (strcmp(av[i], "--") == 0) { i = i + 1; break; }
    if (av[i][0] != '-' || av[i][1] == 0) break;
    for (q = av[i] + 1; *q; q = q + 1) {
      if (*q == 'q') quiet = 1;
      else if (*q == 'v') inv = 1;
      else if (*q == 'E') ext = 1;
      else if (*q == 'F') fix = 1;
      else if (*q == 'i') icase = 1;
      else if (*q == 'c') count = 1;
      else if (*q == 'l') list = 1;
      else if (*q == 'n') num = 1;
      else if (*q == 'h') noname = 1;
      else if (*q == 'H') name = 1;
      else if (*q == 's') silent = 1;
      else if (*q == 'x') whole = 1;
      else if (*q == 'e') {
        if (np >= 16) { errs("grep: too many -e\n"); return 2; }
        if (q[1]) pats[np] = q + 1;
        else if (i + 1 < ac) { i = i + 1; pats[np] = av[i]; }
        else return 2;
        np = np + 1;
        break;
      } else {
        errs("grep: unknown option ");
        errs(av[i]);
        errs("\n");
        return 2;
      }
    }
  }
  if (np == 0 && i < ac) { pats[0] = av[i]; np = 1; i = i + 1; }
  if (np == 0) return 2;
  re_reset();
  for (k = 0; k < np; k = k + 1) {
    if (icase) { pats[k] = sdup0(pats[k]); lower(pats[k], (int)strlen(pats[k])); }
    if (fix) continue;
    rehead[k] = ext ? re_compile_ere(pats[k]) : re_compile(pats[k]);
    if (rehead[k] < 0) {
      errs("grep: ");
      errs(re_errmsg());
      errs("\n");
      return 2;
    }
  }
  st = 1;
  bad = 0;
  many = name || (!noname && ac - i > 1);
  /* FILE が無ければ標準入力を読む (POSIX)。**configure は
   * `grep pat < file` の形を絶え間なく使う** */
  if (i >= ac) { i = 0 - 1; }
  for (; i < ac; i = i + 1) {
    char *fn;
    int line;
    int hits;
    char *low;
    fn = i < 0 || strcmp(av[i], "-") == 0 ? "(standard input)" : av[i];
    if (i < 0 || strcmp(av[i], "-") == 0) b = readin(&n);
    else b = readall(av[i], &n);
    if (b == 0) {
      if (!silent) { errs("grep: "); errs(fn); errs(": No such file or directory\n"); }
      bad = 1;
      if (i < 0) break;
      continue;
    }
    low = b;
    if (icase) { low = sdup(b, n); lower(low, n); }
    ls = 0;
    line = 0;
    hits = 0;
    for (;;) {
      int e;
      int hit;
      char *mb;
      char *me;
      if (ls >= n) break;
      e = ls;
      while (e < n && b[e] != '\n') e = e + 1;
      b[e] = 0;
      low[e] = 0;
      line = line + 1;
      hit = 0;
      for (k = 0; k < np && !hit; k = k + 1) {
        if (fix) {
          if (whole) hit = strcmp(low + ls, pats[k]) == 0;
          else hit = strstr(low + ls, pats[k]) != 0;
        } else {
          hit = re_search(rehead[k], low + ls, &mb, &me);
          if (hit && whole) hit = mb == low + ls && me == low + e;
        }
        if (re_overrun()) { errs("grep: regexp too complex\n"); return 2; }
      }
      if (inv) hit = !hit;
      if (hit) {
        st = 0;
        hits = hits + 1;
        if (list) break;
        if (!quiet && !count) {
          if (many) { emit(fn, (int)strlen(fn)); emit(":", 1); }
          if (num) { char nb[24]; sprintf(nb, "%d:", line); emit(nb, (int)strlen(nb)); }
          emit(b + ls, (int)strlen(b + ls));
          emit("\n", 1);
        }
      }
      ls = e + 1;
    }
    if (list && hits && !quiet) { emit(fn, (int)strlen(fn)); emit("\n", 1); }
    if (count && !list && !quiet) {
      char nb[24];
      if (many) { emit(fn, (int)strlen(fn)); emit(":", 1); }
      sprintf(nb, "%d\n", hits);
      emit(nb, (int)strlen(nb));
    }
    if (i < 0) break;
  }
  return bad ? 2 : st;
}

/* ls [-1acdilLrtF] [名前...] (sh7)。autoconf は ls -di で同じディレクトリかを見，
 * ls -t で新しい順を見る。-l は種別・大きさ・名前だけを正しく出し，許可と持ち主は
 * 決まった字にする (stone のファイルは持たない)。1 行に 1 つずつ書く */
struct lsent {
  char *name;
  struct stat st;
};

static int lsbytime;
static int lsrev;

static int lscmp(const void *a, const void *b) {
  const struct lsent *x;
  const struct lsent *y;
  int r;
  x = (const struct lsent *)a;
  y = (const struct lsent *)b;
  r = 0;
  if (lsbytime) {
    if (x->st.st_mtime > y->st.st_mtime) r = -1;
    else if (x->st.st_mtime < y->st.st_mtime) r = 1;
  }
  if (r == 0) r = strcmp(x->name, y->name);
  return lsrev ? -r : r;
}

static void lsput(struct lsent *e, int lng, int ino) {
  char b[80];
  if (ino) { sprintf(b, "%lu ", (unsigned long)e->st.st_ino); outs(b); }
  if (lng) {
    sprintf(b, "%s 1 root root %8lu ", S_ISDIR(e->st.st_mode) ? "drwxr-xr-x" : "-rwxr-xr-x",
            (unsigned long)e->st.st_size);
    outs(b);
  }
  outs(e->name);
  outs("\n");
}

/* dir の中身を並べる。読めなければ 2 */
static int lsdir(char *dir, int all, int lng, int ino) {
  DIR *d;
  struct dirent *e;
  struct lsent *t;
  int n;
  int cap;
  int k;
  d = opendir(dir);
  if (d == 0) return 2;
  t = 0;
  n = 0;
  cap = 0;
  while ((e = readdir(d)) != 0) {
    char *p;
    if (e->d_name[0] == '.' && !all) continue;
    t = (struct lsent *)grow(t, &cap, n + 1, (int)sizeof *t);
    t[n].name = sdup0(e->d_name);
    p = (char *)malloc(strlen(dir) + strlen(e->d_name) + 2);
    if (p == 0) break;
    sprintf(p, "%s/%s", dir, e->d_name);
    memset(&t[n].st, 0, sizeof t[n].st);
    stat(p, &t[n].st);
    free(p);
    n = n + 1;
  }
  closedir(d);
  if (n > 1) qsort(t, (size_t)n, sizeof *t, lscmp);
  for (k = 0; k < n; k = k + 1) lsput(&t[k], lng, ino);
  free(t);
  return 0;
}

static int t_ls(int ac, char **av) {
  struct lsent *t;
  int all;
  int asdir;
  int lng;
  int ino;
  int i;
  int k;
  int n;
  int st;
  int many;
  int out;
  all = asdir = lng = ino = st = out = 0;
  lsbytime = lsrev = 0;
  for (i = 1; i < ac && av[i][0] == '-' && av[i][1] != 0; i = i + 1) {
    char *q;
    if (strcmp(av[i], "--") == 0) { i = i + 1; break; }
    for (q = av[i] + 1; *q; q = q + 1) {
      if (*q == 'a' || *q == 'A') all = 1;
      else if (*q == 'd') asdir = 1;
      else if (*q == 'l') lng = 1;
      else if (*q == 'i') ino = 1;
      else if (*q == 't') lsbytime = 1;
      else if (*q == 'r') lsrev = 1;
      else if (*q == '1' || *q == 'L') ;        /* 記号的な繋ぎは無い */
      else { errs("ls: unknown option "); errs(av[i]); errs("\n"); return 2; }
    }
  }
  if (i >= ac) {
    if (!asdir) return lsdir(".", all, lng, ino);
    i = ac - 1;
    av[i] = ".";
  }
  many = ac - i > 1;
  t = (struct lsent *)malloc((size_t)(ac - i) * sizeof *t);
  if (t == 0) return 2;
  n = 0;
  for (; i < ac; i = i + 1) {
    t[n].name = av[i];
    if (stat(av[i], &t[n].st) != 0) {
      errs("ls: cannot access '");
      errs(av[i]);
      errs("': No such file or directory\n");
      st = 2;
      continue;
    }
    n = n + 1;
  }
  if (n > 1) qsort(t, (size_t)n, sizeof *t, lscmp);
  for (k = 0; k < n; k = k + 1)
    if (asdir || !S_ISDIR(t[k].st.st_mode)) { lsput(&t[k], lng, ino); out = 1; }
  for (k = 0; k < n; k = k + 1) {
    if (asdir || !S_ISDIR(t[k].st.st_mode)) continue;
    if (many) {
      if (out) outs("\n");
      outs(t[k].name);
      outs(":\n");
    }
    if (lsdir(t[k].name, all, lng, ino) != 0) st = 2;
    out = 1;
  }
  free(t);
  return st;
}

/* 2 つのファイルが同じか。違いの中身は出さない (configure は
 * >/dev/null に捨てており，終了コードしか見ていない) */
static int t_diff(int ac, char **av) {
  char *a;
  char *b;
  int na;
  int nb;
  if (ac < 3) return 2;
  a = readall(av[1], &na);
  b = readall(av[2], &nb);
  if (a == 0 || b == 0) {
    errs("diff: cannot open\n");
    return 2;
  }
  if (na != nb) return 1;
  return memcmp(a, b, (size_t)na) == 0 ? 0 : 1;
}

/* cmp [-s] ファイル1 ファイル2 (11.7)。Kbuild は `cmp -s` で生成物が
 * 変わったかを見る。- は標準入力。違えば 1，読めなければ 2。-s で
 * なければ最初の違いを GNU cmp と同じ形で出す。片方が先に尽きたときの
 * 知らせは GNU の版によって文面が違うので，"EOF on 名前" だけにする */
static int t_cmp(int ac, char **av) {
  int i;
  int silent;
  char *f[2];
  char *d[2];
  int nl[2];
  int k;
  int n;
  int line;
  silent = 0;
  n = 0;
  for (i = 1; i < ac; i = i + 1) {
    if (strcmp(av[i], "-s") == 0 || strcmp(av[i], "--silent") == 0
        || strcmp(av[i], "--quiet") == 0) { silent = 1; continue; }
    if (n >= 2) { errs("cmp: extra operand\n"); return 2; }
    f[n] = av[i];
    n = n + 1;
  }
  if (n < 1) { errs("cmp: missing operand\n"); return 2; }
  if (n < 2) { f[1] = "-"; }
  for (k = 0; k < 2; k = k + 1) {
    d[k] = (strcmp(f[k], "-") == 0) ? readin(&nl[k]) : readall(f[k], &nl[k]);
    if (d[k] == 0) {
      if (!silent) { errs("cmp: "); errs(f[k]); errs(": No such file or directory\n"); }
      return 2;
    }
  }
  line = 1;
  for (i = 0; i < nl[0] && i < nl[1]; i = i + 1) {
    if (d[0][i] != d[1][i]) {
      if (!silent) {
        char b[64];
        outs(f[0]); outs(" "); outs(f[1]);
        sprintf(b, " differ: char %d, line %d\n", i + 1, line);
        outs(b);
      }
      return 1;
    }
    if (d[0][i] == '\n') line = line + 1;
  }
  if (nl[0] != nl[1]) {
    if (!silent) {
      errs("cmp: EOF on ");
      errs(nl[0] < nl[1] ? f[0] : f[1]);
      errs("\n");
    }
    return 1;
  }
  return 0;
}

/* getconf 名前 (11.7)。Kbuild の最初のレシピが LFS_CFLAGS を訊く。
 * stone の libc は大きなファイルの切替えを持たないので，LFS の類は
 * x86_64 の glibc と同じく空の行を返す */
static int t_getconf(int ac, char **av) {
  if (ac != 2) { errs("usage: getconf NAME\n"); return 2; }
  if (strcmp(av[1], "LFS_CFLAGS") == 0 || strcmp(av[1], "LFS_LDFLAGS") == 0
      || strcmp(av[1], "LFS_LIBS") == 0 || strcmp(av[1], "LFS64_CFLAGS") == 0
      || strcmp(av[1], "LFS64_LDFLAGS") == 0 || strcmp(av[1], "LFS64_LIBS") == 0) {
    outs("\n");
    return 0;
  }
  errs("getconf: Unrecognized variable `");
  errs(av[1]);
  errs("'\n");
  return 2;                     /* glibc の getconf と同じ */
}

/* 複写。mv / cp / ln はどれも「中身を写す」で足りる (sfs2 に
 * ハードリンクもシンボリックリンクも無いので，ln も複写にする) */
static int copyfile(char *from, char *to) {
  char *b;
  int n;
  int fd;
  b = readall(from, &n);
  if (b == 0) return -1;
  fd = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0666);
  if (fd < 0) return -1;
  if (n > 0) write(fd, b, (size_t)n);
  close(fd);
  return 0;
}

/* av から選択肢を除いた実引数を集める */
static char **rbuf;
static int crbuf;

static int realargs(int ac, char **av, char ***outp) {
  int i;
  int n;
  char **out;
  rbuf = (char **)grow(rbuf, &crbuf, ac + 1, (int)sizeof *rbuf);
  out = rbuf;
  *outp = out;
  n = 0;
  for (i = 1; i < ac; i = i + 1) {
    if (av[i][0] == '-' && av[i][1] != 0) continue;
    out[n] = av[i];
    n = n + 1;
  }
  return n;
}

/* 行き先が既にあるディレクトリなら，その中の同じ名前にする */
static char *destin(char *from, char *to) {
  struct stat x;
  char *b;
  char *p;
  if (stat(to, &x) != 0 || !S_ISDIR(x.st_mode)) return to;
  b = strrchr(from, '/');
  b = b != 0 ? b + 1 : from;
  p = (char *)malloc(strlen(to) + strlen(b) + 2);
  if (p == 0) return to;
  sprintf(p, "%s/%s", to, b);
  return p;
}

/* ディレクトリも中身ごと写す */
static int copytree(char *from, char *to) {
  struct stat x;
  DIR *d;
  struct dirent *e;
  int st;
  if (stat(from, &x) != 0) return -1;
  if (!S_ISDIR(x.st_mode)) return copyfile(from, to);
  mkdir(to, 0777);
  d = opendir(from);
  if (d == 0) return -1;
  st = 0;
  while ((e = readdir(d)) != 0) {
    char *a;
    char *b;
    if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
    a = (char *)malloc(strlen(from) + strlen(e->d_name) + 2);
    b = (char *)malloc(strlen(to) + strlen(e->d_name) + 2);
    if (a == 0 || b == 0) { st = -1; break; }
    sprintf(a, "%s/%s", from, e->d_name);
    sprintf(b, "%s/%s", to, e->d_name);
    if (copytree(a, b) < 0) st = -1;
    free(a);
    free(b);
  }
  closedir(d);
  return st;
}

/* cp [-rRpf] 元... 先，mv [-f] 元... 先。元が 2 つ以上なら先はディレクトリである */
static int cpmv(int ac, char **av, int mv) {
  char **a;
  int n;
  int i;
  int rec;
  int st;
  struct stat x;
  rec = mv;
  for (i = 1; i < ac && av[i][0] == '-' && av[i][1] != 0; i = i + 1)
    if (strchr(av[i], 'r') || strchr(av[i], 'R')) rec = 1;
  n = realargs(ac, av, &a);
  if (n < 2) { errs(av[0]); errs(": missing operand\n"); return 1; }
  if (n > 2 && (stat(a[n - 1], &x) != 0 || !S_ISDIR(x.st_mode))) {
    errs(av[0]); errs(": target is not a directory: "); errs(a[n - 1]); errs("\n");
    return 1;
  }
  st = 0;
  for (i = 0; i < n - 1; i = i + 1) {
    char *to;
    to = destin(a[i], a[n - 1]);
    if (stat(a[i], &x) != 0) {
      errs(av[0]); errs(": cannot stat '"); errs(a[i]); errs("'\n");
      st = 1;
      continue;
    }
    if (S_ISDIR(x.st_mode) && !rec) {
      errs("cp: -r not specified; omitting directory '"); errs(a[i]); errs("'\n");
      st = 1;
      continue;
    }
    if (mv && rename(a[i], to) == 0) continue;
    if (copytree(a[i], to) < 0) { st = 1; continue; }
    if (mv && unlink(a[i]) < 0) st = 1;
  }
  return st;
}

static int t_cp(int ac, char **av) { return cpmv(ac, av, 0); }
static int t_mv(int ac, char **av) { return cpmv(ac, av, 1); }

static int t_rmdir(int ac, char **av) {
  int i;
  int st;
  st = 0;
  for (i = 1; i < ac; i = i + 1)
    if (rmdir(av[i]) < 0) {
      errs("rmdir: failed to remove '"); errs(av[i]); errs("'\n");
      st = 1;
    }
  return st;
}

/* 起動からの経過時間を見て待つ (眠る入口がカーネルに無く，time は 0 を返す) */
static int t_sleep(int ac, char **av) {
#ifdef SH_HOST
  return ac > 1 ? (int)sleep((unsigned)atoi(av[1])) : 1;
#else
  struct tms b;
  long st;
  if (ac < 2) return 1;
  st = (long)times(&b);
  while ((long)times(&b) - st < (long)atoi(av[1]) * sysconf(_SC_CLK_TCK)) ;
  return 0;
#endif
}

/* uniq [-c] [-d] [-u] [ファイル]。隣り合う同じ行をまとめる */
static int t_uniq(int ac, char **av) {
  char *b;
  char *prev;
  int n;
  int i;
  int ls;
  int cnt;
  int fc;
  int fd;
  int fu;
  fc = fd = fu = 0;
  for (i = 1; i < ac && av[i][0] == '-' && av[i][1] != 0; i = i + 1) {
    if (strchr(av[i], 'c')) fc = 1;
    if (strchr(av[i], 'd')) fd = 1;
    if (strchr(av[i], 'u')) fu = 1;
  }
  b = i < ac ? readall(av[i], &n) : readin(&n);
  if (b == 0) return i < ac ? 1 : 0;
  prev = 0;
  cnt = 0;
  for (ls = 0; ls <= n; ) {
    char *cur;
    int e;
    cur = 0;
    e = ls;
    if (ls < n) {
      while (e < n && b[e] != '\n') e = e + 1;
      b[e] = 0;
      cur = b + ls;
    }
    if (prev != 0 && (cur == 0 || strcmp(prev, cur) != 0)) {
      if ((!fd || cnt > 1) && (!fu || cnt == 1)) {
        char nb[24];
        if (fc) { sprintf(nb, "%7d ", cnt); outs(nb); }
        outs(prev);
        outs("\n");
      }
      cnt = 0;
    }
    if (cur == 0) break;
    prev = cur;
    cnt = cnt + 1;
    ls = e + 1;
  }
  return 0;
}

/* od [-b] [-v] [-A n|o] [-t o1|x1] [ファイル]。1 バイトずつの形だけを持つ */
static int t_od(int ac, char **av) {
  char *b;
  char nb[24];
  int n;
  int i;
  int k;
  int all;
  int noaddr;
  int hex;
  int bytes;
  int star;
  all = noaddr = hex = bytes = star = 0;
  for (i = 1; i < ac && av[i][0] == '-' && av[i][1] != 0; i = i + 1) {
    char *q;
    for (q = av[i] + 1; *q; q = q + 1) {
      char *v;
      if (*q == 'b') { bytes = 1; continue; }
      if (*q == 'v') { all = 1; continue; }
      if (*q != 'A' && *q != 't') { bytes = 0; i = ac; break; }
      v = q[1] ? q + 1 : (i + 1 < ac ? av[++i] : "");
      if (*q == 'A') noaddr = v[0] == 'n';
      else if (strcmp(v, "x1") == 0) { hex = 1; bytes = 1; }
      else if (strcmp(v, "o1") == 0) bytes = 1;
      break;
    }
  }
  if (!bytes) { errs("od: only byte formats (-b, -t o1, -t x1) are supported\n"); return 2; }
  b = i < ac ? readall(av[i], &n) : readin(&n);
  if (b == 0) return i < ac ? 1 : 0;
  for (k = 0; k < n; k = k + 16) {
    int j;
    if (!all && k >= 16 && k + 16 <= n && memcmp(b + k, b + k - 16, 16) == 0) {
      if (!star) outs("*\n");
      star = 1;
      continue;
    }
    star = 0;
    if (!noaddr) { sprintf(nb, "%07o", (unsigned)k); outs(nb); }
    for (j = k; j < k + 16 && j < n; j = j + 1) {
      sprintf(nb, hex ? " %02x" : " %03o", (unsigned)(unsigned char)b[j]);
      outs(nb);
    }
    outs("\n");
  }
  if (!noaddr) { sprintf(nb, "%07o\n", (unsigned)n); outs(nb); }
  return 0;
}

/* ln [-s] [-f] [-n] SRC DST。
 *
 * 硬いリンクは複写にする。**sfs2 にリンクが無い**ので，同じ中身の別
 * ファイルを作るのが最も近い。configure は lib / tests を作成するのに
 * 使うだけである。
 *
 * -s (記号リンク) は，ホスト版では本物の記号リンクを作る。stone 版は
 * SRC がディレクトリなら作れないと言って状態 1 で終わり，ファイルなら
 * 硬いリンクと同じく複写にする (docs/stage019-linux.md 11.9)。Kbuild は
 * O= で組むときに `ln -fsn $(srctree) source` を走らせる。
 *
 * DST が既にあるディレクトリなら，その中に SRC の最後の成分の名前で
 * 作る。-n は DST がディレクトリを指す記号リンクでも辿らない。-f は
 * 既にある DST を消してから作る */
static int t_ln(int ac, char **av) {
  char **a;
  int n;
  int i;
  int k;
  int sym;
  int force;
  int nofollow;
  char *src;
  char *dst;
  char *buf;
  struct stat sb;
  sym = 0;
  force = 0;
  nofollow = 0;
  for (i = 1; i < ac && av[i][0] == '-' && av[i][1] != 0; i = i + 1) {
    if (strcmp(av[i], "--") == 0) break;
    for (k = 1; av[i][k]; k = k + 1) {
      if (av[i][k] == 's') sym = 1;
      else if (av[i][k] == 'f') force = 1;
      else if (av[i][k] == 'n') nofollow = 1;
      else { errs("ln: unknown option\n"); return 2; }
    }
  }
  n = realargs(ac, av, &a);
  if (n != 2) { errs("ln: need SRC and DST\n"); return 1; }
  src = a[0];
  dst = a[1];
  buf = 0;
  /* DST がディレクトリなら中に作る */
  if ((nofollow ? lstat(dst, &sb) : stat(dst, &sb)) == 0 && S_ISDIR(sb.st_mode)) {
    char *b;
    b = strrchr(src, '/');
    b = b ? b + 1 : src;
    buf = (char *)malloc(strlen(dst) + strlen(b) + 2);
    if (buf == 0) return 1;
    strcpy(buf, dst);
    strcat(buf, "/");
    strcat(buf, b);
    dst = buf;
  }
  if (lstat(dst, &sb) == 0) {
    if (!force) {
      errs("ln: '"); errs(dst); errs("': File exists\n");
      free(buf);
      return 1;
    }
    unlink(dst);
  }
  if (sym) {
#ifdef SH_HOST
    k = symlink(src, dst) < 0 ? 1 : 0;
    if (k) { errs("ln: cannot create symbolic link '"); errs(dst); errs("'\n"); }
    free(buf);
    return k;
#else
    if (stat(src, &sb) == 0 && S_ISDIR(sb.st_mode)) {
      errs("ln: sfs2 has no symbolic links: '"); errs(dst); errs("'\n");
      free(buf);
      return 1;
    }
#endif
  }
  k = copyfile(src, dst) < 0 ? 1 : 0;
  if (k) { errs("ln: cannot create '"); errs(dst); errs("'\n"); }
  free(buf);
  return k;
}

/* 我々の OS の素性を答える (11.3)。configure はこれを見て targetos と
 * cpu を決める。stone は configure の知らない名前なので既定の経路に
 * 落ちる。
 *
 * **選択肢は複数を同時に受け，並べる順は指定の順ではなく uname が
 * 定めた順である** (-s -n -r -v -m -p -i -o)。configure は
 * `uname -m -s` と書くが，本物の uname はこれに「sysname machine」の
 * 順で答える。ここを av[1] だけ見る作りにしていたときは -m だけを
 * 返しており，本物と食い違っていた。しかも比較のために書いた代役も
 * 同じ間違いをしていたので，**突き合わせでは露見しなかった** */
static int t_uname(int ac, char **av) {
  int i;
  int j;
  int all;
  int put;
  char *ord;
  ord = "srmpo";
  all = 0;
  put = 0;
  for (i = 1; i < ac; i = i + 1)
    if (av[i][0] == '-' && strchr(av[i] + 1, 'a')) all = 1;
  for (j = 0; ord[j]; j = j + 1) {
    char *r;
    int hit;
    hit = all;
    for (i = 1; i < ac; i = i + 1)
      if (av[i][0] == '-' && strchr(av[i] + 1, ord[j])) hit = 1;
    if (!hit) continue;
    r = "stone";
    if (ord[j] == 'm' || ord[j] == 'p') r = "riscv32";
    else if (ord[j] == 'r') r = "16";
    if (put) emit(" ", 1);
    emit(r, (int)strlen(r));
    put = 1;
  }
  /* 選択肢が 1 つも無ければ sysname だけ。知らない選択肢しか
   * 与えられなかったときも同じ扱いにする */
  if (!put) emit("stone", 5);
  emit("\n", 1);
  return 0;
}



/* 組込みの入力。**curin を見る** —— カーネルに dup2 が無いので、
 * 入力の差し替えもファイル名の保持で行う (出力の curout と同じ)。
 * getchar() を直に呼ぶと `< file` が有効にならず、端末を待って止まる */
static FILE *inopen(void) {
  if (curin == 0) return stdin;
  return fopen(curin, "r");
}

static int inclose(FILE *f) {
  if (f != 0 && f != stdin) fclose(f);
  return 0;
}

/* 組込みの書き出し (書式つき)。printf を直に呼ぶと curout を素通りして
 * リダイレクトが有効にならない */
static int outn(int v) {
  char b[32];
  sprintf(b, "%d", v);
  outs(b);
  return 0;
}

/* tr の組を字の並びにする。範囲 (a-z)，級 ([:alpha:] など)，逃がし (\n と 8 進) を
 * 読む。[a-z] の角括弧は字そのものだが，両方の組にあれば互いに写り合う */
static int trexpand(char *s, unsigned char *out) {
  static char *cls[] = { "alpha", "digit", "alnum", "upper", "lower", "space", "blank",
                         "punct", "cntrl", "xdigit", "print", "graph", 0 };
  int n;
  n = 0;
  while (*s && n < 1024) {
    int a;
    int b;
    if (s[0] == '[' && s[1] == ':') {
      int k;
      int c;
      char *e;
      e = strstr(s + 2, ":]");
      if (e == 0) return -1;
      for (k = 0; cls[k] != 0; k = k + 1)
        if ((int)strlen(cls[k]) == (int)(e - s - 2)
            && strncmp(cls[k], s + 2, strlen(cls[k])) == 0) break;
      if (cls[k] == 0) return -1;
      for (c = 0; c < 128; c = c + 1) {
        int up;
        int lo;
        int dg;
        int sp;
        int hit;
        up = c >= 'A' && c <= 'Z';
        lo = c >= 'a' && c <= 'z';
        dg = c >= '0' && c <= '9';
        sp = c == ' ' || (c >= 9 && c <= 13);
        if (k == 0) hit = up || lo;
        else if (k == 1) hit = dg;
        else if (k == 2) hit = up || lo || dg;
        else if (k == 3) hit = up;
        else if (k == 4) hit = lo;
        else if (k == 5) hit = sp;
        else if (k == 6) hit = c == ' ' || c == 9;
        else if (k == 7) hit = c > 32 && c < 127 && !up && !lo && !dg;
        else if (k == 8) hit = c < 32 || c == 127;
        else if (k == 9) hit = dg || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        else if (k == 10) hit = c >= 32 && c < 127;
        else hit = c > 32 && c < 127;
        if (hit) { out[n] = (unsigned char)c; n = n + 1; }
      }
      s = e + 2;
      continue;
    }
    a = (int)(unsigned char)*s;
    s = s + 1;
    if (a == '\\' && *s) {
      if (*s >= '0' && *s <= '7') {
        int k;
        a = 0;
        for (k = 0; k < 3 && *s >= '0' && *s <= '7'; k = k + 1) { a = a * 8 + (*s - '0'); s = s + 1; }
        a = a & 255;
      } else {
        a = (int)(unsigned char)*s;
        s = s + 1;
        if (a == 'n') a = '\n';
        else if (a == 't') a = '\t';
        else if (a == 'r') a = '\r';
      }
    }
    b = a;
    if (s[0] == '-' && s[1] != 0) { b = (int)(unsigned char)s[1]; s = s + 2; }
    for (; a <= b && n < 1024; a = a + 1) { out[n] = (unsigned char)a; n = n + 1; }
  }
  return n;
}

/* 字の入替え・削除・まとめ (tr [-cds] 組1 [組2]。POSIX) */
static int t_tr(int ac, char **av) {
  static unsigned char f[1100];
  static unsigned char t[1100];
  int map[256];
  char sq[256];
  char *a[2];
  int na;
  int del;
  int squ;
  int com;
  int i;
  int nf;
  int nt;
  int c;
  int last;
  FILE *in;
  char ob[1024];
  int on;
  na = del = squ = com = 0;
  for (i = 1; i < ac; i = i + 1) {
    if (av[i][0] == '-' && av[i][1] != 0 && na == 0) {
      char *q;
      for (q = av[i] + 1; *q; q = q + 1) {
        if (*q == 'd') del = 1;
        else if (*q == 's') squ = 1;
        else if (*q == 'c' || *q == 'C') com = 1;
        else { errs("tr: unknown option "); errs(av[i]); errs("\n"); return 2; }
      }
      continue;
    }
    if (na < 2) { a[na] = av[i]; na = na + 1; }
  }
  if (na == 0 || (na == 1 && !del && !squ)) { errs("tr: missing operand\n"); return 2; }
  nf = trexpand(a[0], f);
  nt = na > 1 ? trexpand(a[1], t) : 0;
  if (nf < 0 || nt < 0) { errs("tr: bad character class\n"); return 2; }
  if (com) {
    char has[256];
    memset(has, 0, sizeof has);
    for (i = 0; i < nf; i = i + 1) has[f[i]] = 1;
    nf = 0;
    for (i = 0; i < 256; i = i + 1) if (!has[i]) { f[nf] = (unsigned char)i; nf = nf + 1; }
  }
  for (i = 0; i < 256; i = i + 1) { map[i] = i; sq[i] = 0; }
  if (del) {
    for (i = 0; i < nf; i = i + 1) map[f[i]] = -1;
  } else if (na > 1 && nt > 0) {
    for (i = 0; i < nf; i = i + 1) {
      map[f[i]] = t[i < nt ? i : nt - 1];
    }
  }
  /* -s は，最後の組の字の並びを 1 つにする */
  if (squ) {
    if (na > 1) for (i = 0; i < nt; i = i + 1) sq[t[i]] = 1;
    else for (i = 0; i < nf; i = i + 1) sq[f[i]] = 1;
  }
  in = inopen();
  if (in == 0) return 1;
  on = 0;
  last = -1;
  while ((c = fgetc(in)) != EOF) {
    c = map[c];
    if (c < 0 || (sq[c] && c == last)) continue;
    last = c;
    ob[on] = (char)c;
    on = on + 1;
    if (on == 1024) { emit(ob, on); on = 0; }
  }
  if (on > 0) emit(ob, on);
  inclose(in);
  return 0;
}

/* 算術と文字列 (expr)。POSIX の expr の全部の演算子を受ける。
 * 優先順は低い方から | & (= > >= < <= !=) (+ -) (* / %) : で，
 * ( ) でくくれる。値は文字列で，整数の形 (-?[0-9]+) なら整数としても
 * 扱う。比較は両辺が整数なら数で，そうでなければ文字列で比べる。
 * 終わりの状態は，結果が空でも 0 でもなければ 0，そうなら 1，誤りは 2。
 * Kbuild は `expr $(VERSION) \* 65536 + $(PATCHLEVEL) \* 256 + 255`
 * (5 項) と link-vmlinux.sh の `expr 0$(cat .version) + 1` を使う */
static char **xav;
static int xac;
static int xi;
static int xerr;

static int xisint(char *s) {
  int i;
  i = 0;
  if (s[0] == '-') i = 1;
  if (s[i] == 0) return 0;
  for (; s[i]; i = i + 1)
    if (s[i] < '0' || s[i] > '9') return 0;
  return 1;
}

/* 空か整数の 0 なら真 */
static int xnull(char *s) {
  if (s[0] == 0) return 1;
  return xisint(s) && strtol(s, (char **)0, 10) == 0;
}

static char *xnum(long v) {
  char nb[32];
  sprintf(nb, "%ld", v);
  return sdup0(nb);
}

static char *xfail(char *m) {
  if (!xerr) { errs("expr: "); errs(m); errs("\n"); }
  xerr = 1;
  return "";
}

static int xis(char *op) {
  return xi < xac && strcmp(xav[xi], op) == 0;
}

static char *xor(void);

static char *xprim(void) {
  char *v;
  if (xi >= xac) return xfail("syntax error");
  if (xis("(")) {
    xi = xi + 1;
    v = xor();
    if (!xis(")")) return xfail("syntax error: expecting ')'");
    xi = xi + 1;
    return v;
  }
  v = xav[xi];
  xi = xi + 1;
  return v;
}

static char *xmatch(void) {
  char *a;
  char *re;
  a = xprim();
  while (!xerr && xis(":")) {
    int h;
    char *mb;
    char *me;
    char *buf;
    int n;
    xi = xi + 1;
    re = xprim();
    if (xerr) break;
    /* X : RE は行頭に錨を打った照合である。合った長さを出すが，組が
     * あればその中身を出す */
    n = (int)strlen(re);
    buf = (char *)malloc((size_t)n + 2);
    if (buf == 0) return xfail("out of memory");
    buf[0] = '^';
    strcpy(buf + 1, re);
    re_reset();
    h = re_compile(buf);
    free(buf);
    if (h < 0) return xfail(re_errmsg());
    if (re_search(h, a, &mb, &me) == 0 || re_overrun()) {
      if (re_overrun()) return xfail("regexp too complex");
      a = strstr(re, "\\(") ? "" : "0";
      continue;
    }
    if (re_gs(1) && re_ge(1)) a = sdup(re_gs(1), (int)(re_ge(1) - re_gs(1)));
    else a = xnum((long)(me - mb));
  }
  return a;
}

static char *xmul(void) {
  char *a;
  char *b;
  char *op;
  long x;
  long y;
  a = xmatch();
  while (!xerr && (xis("*") || xis("/") || xis("%"))) {
    op = xav[xi];
    xi = xi + 1;
    b = xmatch();
    if (xerr) break;
    if (!xisint(a) || !xisint(b)) return xfail("non-integer argument");
    x = strtol(a, (char **)0, 10);
    y = strtol(b, (char **)0, 10);
    if (op[0] != '*' && y == 0) return xfail("division by zero");
    if (op[0] == '*') a = xnum(x * y);
    else if (op[0] == '/') a = xnum(x / y);
    else a = xnum(x % y);
  }
  return a;
}

static char *xadd(void) {
  char *a;
  char *b;
  char *op;
  a = xmul();
  while (!xerr && (xis("+") || xis("-"))) {
    op = xav[xi];
    xi = xi + 1;
    b = xmul();
    if (xerr) break;
    if (!xisint(a) || !xisint(b)) return xfail("non-integer argument");
    if (op[0] == '+') a = xnum(strtol(a, (char **)0, 10) + strtol(b, (char **)0, 10));
    else a = xnum(strtol(a, (char **)0, 10) - strtol(b, (char **)0, 10));
  }
  return a;
}

static char *xcmp(void) {
  char *a;
  char *b;
  char *op;
  int c;
  int r;
  a = xadd();
  while (!xerr && (xis("=") || xis("!=") || xis("<") || xis("<=")
      || xis(">") || xis(">="))) {
    op = xav[xi];
    xi = xi + 1;
    b = xadd();
    if (xerr) break;
    if (xisint(a) && xisint(b)) {
      long x;
      long y;
      x = strtol(a, (char **)0, 10);
      y = strtol(b, (char **)0, 10);
      c = x < y ? -1 : x > y ? 1 : 0;
    } else {
      c = strcmp(a, b);
    }
    if (strcmp(op, "=") == 0) r = c == 0;
    else if (strcmp(op, "!=") == 0) r = c != 0;
    else if (strcmp(op, "<") == 0) r = c < 0;
    else if (strcmp(op, "<=") == 0) r = c <= 0;
    else if (strcmp(op, ">") == 0) r = c > 0;
    else r = c >= 0;
    a = r ? "1" : "0";
  }
  return a;
}

static char *xand(void) {
  char *a;
  char *b;
  a = xcmp();
  while (!xerr && xis("&")) {
    xi = xi + 1;
    b = xcmp();
    if (xerr) break;
    if (xnull(a) || xnull(b)) a = "0";
  }
  return a;
}

static char *xor(void) {
  char *a;
  char *b;
  a = xand();
  while (!xerr && xis("|")) {
    xi = xi + 1;
    b = xand();
    if (xerr) break;
    if (xnull(a)) a = xnull(b) ? "0" : b;
  }
  return a;
}

static int t_expr(int ac, char **av) {
  char *r;
  xav = av + 1;
  xac = ac - 1;
  xi = 0;
  xerr = 0;
  if (xac > 0 && strcmp(xav[0], "--") == 0) { xav = xav + 1; xac = xac - 1; }
  if (xac == 0) { errs("expr: missing operand\n"); return 2; }
  r = xor();
  if (!xerr && xi < xac) xfail("syntax error");
  if (xerr) return 2;
  outs(r);
  outs("\n");
  return xnull(r) ? 1 : 0;
}

/* 経路の末尾 / 先頭 (basename / dirname) */
static int t_basename(int ac, char **av) {
  char buf[512];
  char *p;
  int n;
  if (ac < 2) return 2;
  n = (int)strlen(av[1]);
  if (n >= 512) return 2;
  strcpy(buf, av[1]);
  while (n > 1 && buf[n - 1] == '/') { buf[n - 1] = 0; n = n - 1; }
  p = strrchr(buf, '/');
  if (p && p[1]) p = p + 1;
  else if (p && !p[1]) p = buf;
  else p = buf;
  if (ac >= 3) {
    int sn;
    int pn;
    sn = (int)strlen(av[2]);
    pn = (int)strlen(p);
    if (sn > 0 && pn > sn && strcmp(p + pn - sn, av[2]) == 0) p[pn - sn] = 0;
  }
  outs(p);
  outs("\n");
  return 0;
}

static int t_dirname(int ac, char **av) {
  char buf[512];
  char *p;
  int n;
  if (ac < 2) return 2;
  n = (int)strlen(av[1]);
  if (n >= 512) return 2;
  strcpy(buf, av[1]);
  while (n > 1 && buf[n - 1] == '/') { buf[n - 1] = 0; n = n - 1; }
  p = strrchr(buf, '/');
  if (p == 0) { outs(".\n"); return 0; }
  if (p == buf) { outs("/\n"); return 0; }
  *p = 0;
  outs(buf);
  outs("\n");
  return 0;
}

/* 行数・語数・字数 (wc)。-l -w -c を受ける */
static int t_wc(int ac, char **av) {
  int i;
  int wl;
  int ww;
  int wc_;
  int nl;
  int nw;
  int nc;
  int inword;
  int k;
  int n;
  char *b;
  int nfile;
  wl = 0; ww = 0; wc_ = 0;
  nfile = 0;
  for (i = 1; i < ac; i = i + 1) {
    if (av[i][0] == '-' && av[i][1] != 0) {
      if (strchr(av[i], 'l')) wl = 1;
      if (strchr(av[i], 'w')) ww = 1;
      if (strchr(av[i], 'c')) wc_ = 1;
      continue;
    }
    nfile = nfile + 1;
  }
  if (!wl && !ww && !wc_) { wl = 1; ww = 1; wc_ = 1; }
  nl = 0; nw = 0; nc = 0; inword = 0;
  if (nfile == 0) {
    FILE *f;
    f = inopen();
    if (f == 0) return 1;
    for (;;) {
      k = fgetc(f);
      if (k == EOF) break;
      nc = nc + 1;
      if (k == '\n') nl = nl + 1;
      if (k == ' ' || k == '\t' || k == '\n') inword = 0;
      else if (!inword) { inword = 1; nw = nw + 1; }
    }
    inclose(f);
  } else {
    for (i = 1; i < ac; i = i + 1) {
      if (av[i][0] == '-' && av[i][1] != 0) continue;
      b = readall(av[i], &n);
      if (b == 0) continue;
      for (k = 0; k < n; k = k + 1) {
        nc = nc + 1;
        if (b[k] == '\n') nl = nl + 1;
        if (b[k] == ' ' || b[k] == '\t' || b[k] == '\n') inword = 0;
        else if (!inword) { inword = 1; nw = nw + 1; }
      }
    }
  }
  /* 欄の並びは行・語・字の順 (POSIX)。**ファイルを引数で渡された
   * ときは名前も出す** —— GNU もそうする。configure は
   * `wc -l < file` の形をよく使うが、名前つきの形で出さないと
   * 「数だけ合っていて名前が消える」ことになる */
  if (wl) outn(nl);
  if (ww) { if (wl) outs(" "); outn(nw); }
  if (wc_) { if (wl || ww) outs(" "); outn(nc); }
  if (nfile > 0) {
    for (i = 1; i < ac; i = i + 1) {
      if (av[i][0] == '-' && av[i][1] != 0) continue;
      outs(" ");
      outs(av[i]);
      break;
    }
  }
  outs("\n");
  return 0;
}

/* 行を並べ替える (sort)。-u だけ受ける。比較は字の並びである */
/* sort -n の鍵。先頭の空白を飛ばし，符号・整数部・小数部を取る。
 * 数で始まらない行は 0 である (POSIX) */
struct nkey {
  int neg;
  char *ip;                     /* 整数部 (先頭の 0 を除く) */
  int il;
  char *fp;                     /* 小数部 */
  int fl;
};

static void nkeyof(char *s, struct nkey *k) {
  while (*s == ' ' || *s == '\t') s = s + 1;
  k->neg = 0;
  if (*s == '-') { k->neg = 1; s = s + 1; }
  while (*s == '0') s = s + 1;
  k->ip = s;
  while (*s >= '0' && *s <= '9') s = s + 1;
  k->il = (int)(s - k->ip);
  k->fp = s;
  k->fl = 0;
  if (*s == '.') {
    s = s + 1;
    k->fp = s;
    while (*s >= '0' && *s <= '9') s = s + 1;
    k->fl = (int)(s - k->fp);
  }
  while (k->fl > 0 && k->fp[k->fl - 1] == '0') k->fl = k->fl - 1;
  if (k->il == 0 && k->fl == 0) k->neg = 0;     /* -0 は 0 */
}

/* 符号を除いた大きさを比べる */
static int nmag(struct nkey *a, struct nkey *b) {
  int i;
  if (a->il != b->il) return a->il < b->il ? -1 : 1;
  for (i = 0; i < a->il; i = i + 1)
    if (a->ip[i] != b->ip[i]) return a->ip[i] < b->ip[i] ? -1 : 1;
  for (i = 0; i < a->fl || i < b->fl; i = i + 1) {
    int ca;
    int cb;
    ca = i < a->fl ? a->fp[i] : '0';
    cb = i < b->fl ? b->fp[i] : '0';
    if (ca != cb) return ca < cb ? -1 : 1;
  }
  return 0;
}

static int ncmp(char *x, char *y) {
  struct nkey a;
  struct nkey b;
  int m;
  nkeyof(x, &a);
  nkeyof(y, &b);
  if (a.neg != b.neg) return a.neg ? -1 : 1;
  m = nmag(&a, &b);
  return a.neg ? -m : m;
}

static int sortnum;             /* -n */

/* 鍵で比べる。-n の鍵が等しい行は行全体の文字の順で決める
 * (最後の手段の比較。GNU sort と同じ)。-u では最後の手段を使わず，
 * 鍵の等しい行は入力の順のまま並べて最初の 1 行を残す (GNU sort と同じ) */
static int skey(char *x, char *y) { return sortnum ? ncmp(x, y) : strcmp(x, y); }
static int sortuniq;            /* -u */
static int sline(char *x, char *y) {
  int c;
  c = skey(x, y);
  if (c != 0 || sortuniq) return c;
  return strcmp(x, y);
}

/* sort [-n] [-r] [-u] [FILE...]。
 * -u は鍵が等しい行の最初の 1 行だけを残す (-n なら数が等しい行)。
 * それ以外の選択肢 (-k など) は持たないので誤りにする —— 黙って
 * 読み飛ばすと違う順で出てしまう。Kbuild の checksyscalls.sh が
 * `sort -n` で表を番号順に並べる */
static int t_sort(int ac, char **av) {
  char *b;
  int n;
  int i;
  int uniq;
  int rev;
  int nfile;
  char *lines[4096];
  int nline;
  int k;
  int j;
  char *t;
  uniq = 0;
  rev = 0;
  sortnum = 0;
  nline = 0;
  nfile = 0;
  for (i = 1; i < ac; i = i + 1) {
    if (av[i][0] == '-' && av[i][1] != 0) {
      for (k = 1; av[i][k]; k = k + 1) {
        if (av[i][k] == 'u') uniq = 1;
        else if (av[i][k] == 'n') sortnum = 1;
        else if (av[i][k] == 'r') rev = 1;
        else {
          errs("sort: unsupported option\n");
          return 2;
        }
      }
      continue;
    }
    nfile = nfile + 1;
  }
  /* FILE が無ければ標準入力を読む (POSIX)。フラグだけの呼出し
   * (`sort -u < f` や `... | sort`) がここに来る */
  for (i = (nfile == 0) ? 0 : 1; i < ac; i = i + 1) {
    if (i > 0 && av[i][0] == '-' && av[i][1] != 0) continue;
    b = (i == 0) ? readin(&n) : readall(av[i], &n);
    if (b == 0) continue;
    k = 0;
    while (k < n) {
      int e;
      e = k;
      while (e < n && b[e] != '\n') e = e + 1;
      b[e] = 0;
      if (nline >= 4096) { errs("sort: too many lines\n"); return 2; }
      lines[nline] = b + k;
      nline = nline + 1;
      k = e + 1;
    }
    if (i == 0) break;
  }
  /* 挿入で並べる (安定)。**configure が並べるのは高々数百行**である */
  sortuniq = uniq;
  for (i = 1; i < nline; i = i + 1) {
    t = lines[i];
    j = i - 1;
    while (j >= 0 && (rev ? sline(lines[j], t) < 0 : sline(lines[j], t) > 0)) {
      lines[j + 1] = lines[j];
      j = j - 1;
    }
    lines[j + 1] = t;
  }
  for (i = 0; i < nline; i = i + 1) {
    if (uniq && i > 0 && skey(lines[i], lines[i - 1]) == 0) continue;
    emit(lines[i], (int)strlen(lines[i]));
    emit("\n", 1);
  }
  return 0;
}

/* 無ければ作る (touch)。**時刻は更新しない** —— sfs3 は書いた時点の
 * 時刻を持つので，中身を変えずに時刻だけ動かす手段が無い。無いものは
 * 無いと言う: 既にあるファイルには何もしない */
static int t_touch(int ac, char **av) {
  int i;
  int fd;
  int st;
  st = 0;
  for (i = 1; i < ac; i = i + 1) {
    if (av[i][0] == '-' && av[i][1] != 0) continue;
    fd = open(av[i], O_RDONLY);
    if (fd >= 0) { close(fd); continue; }
    fd = open(av[i], O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) { st = 1; continue; }
    close(fd);
  }
  return st;
}

/* 許可を変える (chmod)。**我々のファイル系は許可を持たない**ので
 * 何もしない。configure は実行できることしか見ておらず，我々の
 * spawn は許可を見ないので，これで意味が合う。
 * ホストでは spawn が実行の許可を見るので，数字で書いた mode だけは
 * 当てる (台本を作って名前で呼ぶ確かめが stone と同じに走る) */
static int t_chmod(int ac, char **av) {
  int i;
  int fd;
  int st;
  st = 0;
  for (i = 2; i < ac; i = i + 1) {
    fd = open(av[i], O_RDONLY);
    if (fd < 0) { st = 1; continue; }
    close(fd);
#ifdef SH_HOST
    if (av[1][0] >= '0' && av[1][0] <= '7'
        && strspn(av[1], "01234567") == strlen(av[1]))
      if (chmod(av[i], (mode_t)strtol(av[1], 0, 8)) < 0) st = 1;
    if (strcmp(av[1], "+x") == 0 || strcmp(av[1], "a+x") == 0) {
      struct stat sb;
      if (stat(av[i], &sb) < 0 || chmod(av[i], (sb.st_mode & 07777) | 0111) < 0) st = 1;
    }
#endif
  }
  return st;
}

/* ---- Kconfig の $(shell) が使う道具 (docs/stage019-linux.md 12.7) ----
 *
 * kconf1 は $(shell ...) を popen で /bin/sh -c に渡す。stone の上では
 * その /bin/sh が sh6 なので，Linux 5.4 の Kconfig と scripts の下の
 * 台本が使う command・env・tail・mktemp をここに置く */

/* command -v が名前を知っているか。組込みと道具の名前の表 */
static char *knownnames[] = {
  ":", "true", "false", "echo", "cd", "pwd", "set", "shift", "unset",
  "export", "eval", "read", "exit", "return", "break", "continue", "umask", ".", "trap", "kill",
  "printf", "test", "[", "local", "exec", "command", "env",
  "cat", "head", "tail", "rm", "mkdir", "grep", "egrep", "fgrep", "ls", "rmdir", "sleep", "uniq", "od", "diff", "cmp",
  "getconf", "cp", "mv", "ln", "uname", "tr", "expr", "basename",
  "dirname", "wc", "sort", "touch", "chmod", "mktemp", "cut", "sha1sum",
  "date", "find", 0
};

static int isknown(char *c) {
  int k;
  for (k = 0; knownnames[k] != 0; k = k + 1)
    if (strcmp(knownnames[k], c) == 0) return 1;
  for (k = 0; k < nfun; k = k + 1)
    if (strcmp(funs[k].name, c) == 0) return 1;
  return 0;
}

/* argv_ を av[i..ac) にして関数を引かずに走らせる */
static int runrest(int ac, char **av, int i) {
  int k;
  argc_ = 0;
  for (k = i; k < ac; k = k + 1) argpush(av[k]);
  return runcmd(0);
}

/* command [-p] [-v] 名前 [引数...]。-v は名前の引き方を 1 行で答え，
 * 見つからなければ 127 を返す (dash と同じ)。斜線を含む名前は実行
 * できるファイルなら名前のまま答える。斜線の無い名前は，関数・組込み・
 * 道具なら名前のまま，ほかは PATH から引いた経路を答える。
 * -v が無ければ関数を引かずに走らせる */
static int b_command(int ac, char **av) {
  int i;
  int vflag;
  vflag = 0;
  for (i = 1; i < ac && av[i][0] == '-' && av[i][1] != 0; i = i + 1) {
    char *o;
    if (strcmp(av[i], "--") == 0) { i = i + 1; break; }
    for (o = av[i] + 1; *o; o = o + 1) {
      if (*o == 'v') vflag = 1;
      else if (*o != 'p') { errs("command: bad option\n"); return 2; }
    }
  }
  if (i >= ac) return 0;
  if (!vflag) return runrest(ac, av, i);
  {
    int st;
    st = 0;
    for (; i < ac; i = i + 1) {
      char *c;
      c = av[i];
      if (strchr(c, '/') != 0) {
        if (access(c, X_OK) == 0) { outs(c); outs("\n"); }
        else st = 127;
      } else if (isknown(c)) {
        outs(c); outs("\n");
      } else {
        char *p;
        p = pathfind(c, buildenv());
        if (p != 0) { outs(p); outs("\n"); }
        else st = 127;
      }
    }
    return st;
  }
}

/* env [-i] [-u 名前] [名前=値...] [命令 [引数...]]。命令が無ければ
 * 輸出された変数を 1 行ずつ出す。変数の表は命令の後で元へ戻す
 * (env の子は別のプロセスなので，何を変えても親には残らない) */
static int t_env(int ac, char **av) {
  int i;
  int k;
  int st;
  int sn;
  struct var *snap;
  sn = nvar;
  snap = (struct var *)malloc(((size_t)sn + 1) * sizeof *snap);
  if (snap == 0) { fputs("sh7: out of memory\n", stderr); exit(2); }
  memcpy(snap, vars, (size_t)sn * sizeof *snap);
  st = 0;
  for (i = 1; i < ac && av[i][0] == '-'; i = i + 1) {
    if (strcmp(av[i], "--") == 0) { i = i + 1; break; }
    if (strcmp(av[i], "-") == 0 || strcmp(av[i], "-i") == 0) {
      for (k = 0; k < nvar; k = k + 1) vars[k].exp = 0;
    } else if (strcmp(av[i], "-u") == 0 && i + 1 < ac) {
      i = i + 1;
      vunset(av[i]);
    } else {
      errs("env: bad option\n");
      st = 125;
      goto out;
    }
  }
  for (; i < ac && strchr(av[i], '=') != 0 && av[i][0] != '='; i = i + 1) {
    char *eq;
    char *nm;
    eq = strchr(av[i], '=');
    nm = sdup(av[i], (int)(eq - av[i]));
    vset(nm, eq + 1);
    vfind(nm)->exp = 1;
  }
  if (i >= ac) {
    char **e;
    for (e = buildenv(); *e != 0; e = e + 1) { outs(*e); outs("\n"); }
  } else {
    st = runrest(ac, av, i);
  }
out:
  vars = (struct var *)grow(vars, &cvar, sn + 1, (int)sizeof *vars);
  memcpy(vars, snap, (size_t)sn * sizeof *snap);
  nvar = sn;
  free(snap);
  return st;
}

/* tail [-n [+]N | -N | +N] [ファイル]。末尾の N 行 (最後の行に改行が
 * 無くても 1 行と数える)，+N なら N 行目から後を出す */
static int t_tail(int ac, char **av) {
  int i;
  int n;
  int k;
  int lines;
  int from;
  char *b;
  char *v;
  lines = 10;
  from = 0;
  i = 1;
  v = 0;
  if (i < ac && av[i][0] == '+') { v = av[i]; i = i + 1; }
  else if (i < ac && av[i][0] == '-' && av[i][1] >= '0' && av[i][1] <= '9') {
    v = av[i] + 1; i = i + 1;
  } else if (i < ac && av[i][0] == '-' && av[i][1] == 'n') {
    v = av[i] + 2;
    if (*v == 0) {
      i = i + 1;
      if (i >= ac) { errs("tail: -n needs a number\n"); return 1; }
      v = av[i];
    }
    i = i + 1;
  }
  if (v != 0) {
    if (*v == '+') { from = 1; v = v + 1; }
    else if (*v == '-') v = v + 1;
    if (*v < '0' || *v > '9') { errs("tail: bad line count\n"); return 1; }
    lines = atoi(v);
  }
  if (i < ac && strcmp(av[i], "--") == 0) i = i + 1;
  if (i >= ac || strcmp(av[i], "-") == 0) b = readin(&n);
  else b = readall(av[i], &n);
  if (b == 0) { errs("tail: cannot open\n"); return 1; }
  if (from) {
    /* N 行目の頭まで飛ばす (+0 は +1 と同じ) */
    k = 1;
    for (i = 0; i < n && k < lines; i = i + 1)
      if (b[i] == '\n') k = k + 1;
    emit(b + i, n - i);
  } else {
    /* 後ろから改行を数える。最後の文字の改行は行の終わりなので数えない */
    i = n;
    if (i > 0 && b[i - 1] == '\n') i = i - 1;
    k = 0;
    while (i > 0) {
      if (b[i - 1] == '\n') {
        k = k + 1;
        if (k >= lines) break;
      }
      i = i - 1;
    }
    if (lines == 0) i = n;
    emit(b + i, n - i);
  }
  free(b);
  return 0;
}

/* mktemp [-d] [-q] [-t] [型]。型の末尾の X (3 つ以上) を英数字に
 * 置き換え，O_EXCL で作る (-d ならディレクトリ)。型が無ければ
 * ${TMPDIR:-/tmp}/tmp.XXXXXXXXXX。既にあれば別の名前で作り直す */
static unsigned mkt_x;

static int t_mktemp(int ac, char **av) {
  int i;
  int dflag;
  int qflag;
  int tflag;
  int nx;
  int tries;
  int len;
  char *tmpl;
  char *path;
  char *tdir;
  char *set;
  dflag = 0; qflag = 0; tflag = 0;
  set = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
  for (i = 1; i < ac && av[i][0] == '-' && av[i][1] != 0; i = i + 1) {
    char *o;
    if (strcmp(av[i], "--") == 0) { i = i + 1; break; }
    for (o = av[i] + 1; *o; o = o + 1) {
      if (*o == 'd') dflag = 1;
      else if (*o == 'q') qflag = 1;
      else if (*o == 't') tflag = 1;
      else { errs("mktemp: bad option\n"); return 1; }
    }
  }
  tdir = vget("TMPDIR");
  if (*tdir == 0) tdir = "/tmp";
  if (i < ac) {
    tmpl = av[i];
    if (tflag && strchr(tmpl, '/') == 0) tflag = 2;
  } else {
    tmpl = "tmp.XXXXXXXXXX";
    tflag = 2;
  }
  len = (int)strlen(tmpl);
  nx = 0;
  while (nx < len && tmpl[len - 1 - nx] == 'X') nx = nx + 1;
  if (nx < 3) {
    if (!qflag) errs("mktemp: too few X's in template\n");
    return 1;
  }
  path = (char *)malloc(strlen(tdir) + (size_t)len + 2);
  if (path == 0) { fputs("sh7: out of memory\n", stderr); exit(2); }
  if (tflag == 2) sprintf(path, "%s/%s", tdir, tmpl);
  else strcpy(path, tmpl);
  len = (int)strlen(path);
  if (mkt_x == 0) mkt_x = (unsigned)getpid() * 69069u + 1u;
  for (tries = 0; tries < 100; tries = tries + 1) {
    int k;
    int r;
    for (k = len - nx; k < len; k = k + 1) {
      mkt_x = mkt_x * 1103515245u + 12345u;
      path[k] = set[(mkt_x >> 16) % 62u];
    }
    if (dflag) r = mkdir(path, 0700);
    else {
      r = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
      if (r >= 0) { close(r); r = 0; }
    }
    if (r == 0) { outs(path); outs("\n"); free(path); return 0; }
    if (errno != EEXIST) break;
  }
  if (!qflag) { errs("mktemp: cannot create "); errs(path); errs("\n"); }
  free(path);
  return 1;
}

/* ---- Kbuild の台本が呼ぶ道具 (docs/stage019-linux.md 12.9) ----
 *
 * Linux 5.4 の Kbuild が台本から呼ぶ cut・sha1sum・date・find を置く。
 * mkcompile_h の `cut -b -64`，check-atomics.sh の `sha1sum`，
 * gen_initramfs_list.sh の `date -d"$KBUILD_BUILD_TIMESTAMP" +%s`，
 * firmware_loader/builtin の Makefile の `find $(obj) -name '*.gen.S'` */

/* cut の範囲の表。lo..hi (1 から数える。hi が 0 なら行の終わりまで) */
#define MAXCUTR 64
static int cutlo[MAXCUTR];
static int cuthi[MAXCUTR];
static int ncut;

/* 範囲の並び "N,N-M,-M,N-" を読む。読めなければ -1 */
static int cutlist(char *s) {
  ncut = 0;
  for (;;) {
    int lo;
    int hi;
    lo = 1;
    hi = 0;
    if (ncut >= MAXCUTR) return -1;
    if (*s >= '0' && *s <= '9') {
      lo = 0;
      while (*s >= '0' && *s <= '9') { lo = lo * 10 + (*s - '0'); s = s + 1; }
      if (*s != '-') hi = lo;
    } else if (*s != '-') return -1;
    if (*s == '-') {
      s = s + 1;
      if (*s >= '0' && *s <= '9') {
        hi = 0;
        while (*s >= '0' && *s <= '9') { hi = hi * 10 + (*s - '0'); s = s + 1; }
        if (hi == 0) return -1;
      } else hi = 0;
    }
    if (lo == 0 || (hi != 0 && hi < lo)) return -1;
    cutlo[ncut] = lo;
    cuthi[ncut] = hi;
    ncut = ncut + 1;
    if (*s == 0) return 0;
    if (*s != ',') return -1;
    s = s + 1;
  }
}

static int cutsel(int k) {
  int r;
  for (r = 0; r < ncut; r = r + 1)
    if (k >= cutlo[r] && (cuthi[r] == 0 || k <= cuthi[r])) return 1;
  return 0;
}

/* 1 行 (改行を除いた s[0..n)) を切り出して改行を付けて出す */
static void cutline(char *s, int n, int fields, int delim, int only) {
  int i;
  if (!fields) {
    for (i = 0; i < n; i = i + 1)
      if (cutsel(i + 1)) outsn(s + i, 1);
    outs("\n");
    return;
  }
  /* -f: 区切りの無い行は -s なら捨て，無ければそのまま出す */
  for (i = 0; i < n && s[i] != delim; i = i + 1) ;
  if (i == n) {
    if (!only) { outsn(s, n); outs("\n"); }
    return;
  }
  {
    int k;
    int st;
    int first;
    k = 1;
    st = 0;
    first = 1;
    for (i = 0; i <= n; i = i + 1) {
      if (i == n || s[i] == delim) {
        if (cutsel(k)) {
          if (!first) { char d; d = (char)delim; outsn(&d, 1); }
          outsn(s + st, i - st);
          first = 0;
        }
        k = k + 1;
        st = i + 1;
      }
    }
    outs("\n");
  }
}

/* cut -b 並び | -c 並び | -f 並び [-d 字] [-s] [ファイル...]。
 * -c は字を 1 バイトとして -b と同じに扱う */
static int t_cut(int ac, char **av) {
  int i;
  int fields;
  int delim;
  int only;
  int have;
  int st;
  fields = 0;
  delim = '\t';
  only = 0;
  have = 0;
  st = 0;
  i = 1;
  while (i < ac && av[i][0] == '-' && av[i][1] != 0) {
    char *o;
    char *v;
    if (strcmp(av[i], "--") == 0) { i = i + 1; break; }
    o = av[i] + 1;
    if (*o == 's' && o[1] == 0) { only = 1; i = i + 1; continue; }
    if (*o != 'b' && *o != 'c' && *o != 'f' && *o != 'd') {
      errs("cut: bad option\n");
      return 1;
    }
    v = o + 1;
    if (*v == 0) {
      i = i + 1;
      if (i >= ac) { errs("cut: option needs an argument\n"); return 1; }
      v = av[i];
    }
    if (*o == 'd') {
      if (v[0] == 0 || v[1] != 0) { errs("cut: the delimiter must be one character\n"); return 1; }
      delim = (unsigned char)v[0];
    } else {
      if (cutlist(v) < 0) { errs("cut: bad list\n"); return 1; }
      fields = (*o == 'f');
      have = 1;
    }
    i = i + 1;
  }
  if (!have) { errs("cut: you must give -b, -c or -f\n"); return 1; }
  {
    int first;
    first = i;
    for (;;) {
      char *b;
      int n;
      int p;
      int q;
      if (first >= ac || (i < ac && strcmp(av[i], "-") == 0)) b = readin(&n);
      else b = readall(av[i], &n);
      if (b == 0) { errs("cut: cannot open\n"); st = 1; }
      else {
        p = 0;
        while (p < n) {
          for (q = p; q < n && b[q] != '\n'; q = q + 1) ;
          cutline(b + p, q - p, fields, delim, only);
          p = q + 1;
        }
        free(b);
      }
      i = i + 1;
      if (i >= ac) break;
    }
  }
  return st;
}

/* SHA-1 (FIPS 180-4)。語は 32 ビットで，unsigned long の下位 32 ビットを使う。
 * 語はいつも 32 ビットに収めておく。cc15as はビット演算の式をそのまま右へ
 * ずらすと符号つきとして扱うので，右へずらすのは変数 (引数) だけにする */
#define SHA_M 0xffffffffUL

/* x (32 ビットに収めた語) を左へ k ビット回す */
static unsigned long sharol(unsigned long x, int k) {
  unsigned long lo;
  lo = x >> (32 - k);
  return ((x << k) | lo) & SHA_M;
}

static void sha1blk(unsigned long *h, unsigned char *p) {
  unsigned long w[80];
  unsigned long a;
  unsigned long b;
  unsigned long c;
  unsigned long d;
  unsigned long e;
  unsigned long f;
  unsigned long k;
  unsigned long t;
  int i;
  for (i = 0; i < 16; i = i + 1)
    w[i] = ((unsigned long)p[4 * i] << 24) | ((unsigned long)p[4 * i + 1] << 16)
           | ((unsigned long)p[4 * i + 2] << 8) | (unsigned long)p[4 * i + 3];
  for (i = 16; i < 80; i = i + 1)
    w[i] = sharol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
  a = h[0]; b = h[1]; c = h[2]; d = h[3]; e = h[4];
  for (i = 0; i < 80; i = i + 1) {
    if (i < 20) { f = (b & c) | ((~b) & d); k = 0x5a827999UL; }
    else if (i < 40) { f = b ^ c ^ d; k = 0x6ed9eba1UL; }
    else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdcUL; }
    else { f = b ^ c ^ d; k = 0xca62c1d6UL; }
    t = (sharol(a, 5) + (f & SHA_M) + e + k + w[i]) & SHA_M;
    e = d;
    d = c;
    c = sharol(b, 30);
    b = a;
    a = t;
  }
  h[0] = (h[0] + a) & SHA_M;
  h[1] = (h[1] + b) & SHA_M;
  h[2] = (h[2] + c) & SHA_M;
  h[3] = (h[3] + d) & SHA_M;
  h[4] = (h[4] + e) & SHA_M;
}

/* s[0..n) の SHA-1 を 40 桁の 16 進で out に書く (out は 41 バイト) */
static void sha1hex(unsigned char *s, int n, char *out) {
  unsigned long h[5];
  unsigned char blk[64];
  int i;
  int r;
  unsigned long bits;
  h[0] = 0x67452301UL; h[1] = 0xefcdab89UL; h[2] = 0x98badcfeUL;
  h[3] = 0x10325476UL; h[4] = 0xc3d2e1f0UL;
  for (i = 0; i + 64 <= n; i = i + 64) sha1blk(h, s + i);
  r = n - i;
  memset(blk, 0, sizeof blk);
  memcpy(blk, s + i, (size_t)r);
  blk[r] = 0x80;
  if (r >= 56) {
    sha1blk(h, blk);
    memset(blk, 0, sizeof blk);
  }
  /* 長さはビットで 64 ビット。上位の 32 ビットは n の上位 3 ビット */
  bits = ((unsigned long)n << 3) & SHA_M;
  blk[56] = 0; blk[57] = 0; blk[58] = 0;
  blk[59] = (unsigned char)(((unsigned long)n >> 29) & 7);
  blk[60] = (unsigned char)(bits >> 24);
  blk[61] = (unsigned char)(bits >> 16);
  blk[62] = (unsigned char)(bits >> 8);
  blk[63] = (unsigned char)bits;
  sha1blk(h, blk);
  for (i = 0; i < 20; i = i + 1) {
    int v;
    v = (int)((h[i / 4] >> (24 - 8 * (i % 4))) & 0xff);
    out[2 * i] = "0123456789abcdef"[v >> 4];
    out[2 * i + 1] = "0123456789abcdef"[v & 15];
  }
  out[40] = 0;
}

/* sha1sum [ファイル...]。- と無指定は標準入力。"<16 進>  <名前>" を出す */
static int t_sha1sum(int ac, char **av) {
  int i;
  int st;
  char hex[41];
  st = 0;
  i = 1;
  if (i < ac && strcmp(av[i], "--") == 0) i = i + 1;
  else if (i < ac && av[i][0] == '-' && av[i][1] != 0) {
    errs("sha1sum: bad option\n");
    return 1;
  }
  if (i >= ac) {
    char *b;
    int n;
    b = readin(&n);
    if (b == 0) { errs("sha1sum: cannot read\n"); return 1; }
    sha1hex((unsigned char *)b, n, hex);
    free(b);
    outs(hex); outs("  -\n");
    return 0;
  }
  for (; i < ac; i = i + 1) {
    char *b;
    int n;
    if (strcmp(av[i], "-") == 0) b = readin(&n);
    else b = readall(av[i], &n);
    if (b == 0) { errs("sha1sum: cannot open\n"); st = 1; continue; }
    sha1hex((unsigned char *)b, n, hex);
    free(b);
    outs(hex); outs("  "); outs(av[i]); outs("\n");
  }
  return st;
}

static int mdaytab[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

/* 1970-01-01 からの日数 (先発グレゴリオ暦) */
static long daysfrom(long y, int m, int d) {
  long days;
  int k;
  int *mdays;
  mdays = mdaytab;
  days = 0;
  if (y >= 1970) {
    long yy;
    for (yy = 1970; yy < y; yy = yy + 1)
      days = days + 365 + ((yy % 4 == 0 && yy % 100 != 0) || yy % 400 == 0);
  } else {
    long yy;
    for (yy = y; yy < 1970; yy = yy + 1)
      days = days - 365 - ((yy % 4 == 0 && yy % 100 != 0) || yy % 400 == 0);
  }
  for (k = 0; k < m - 1; k = k + 1) days = days + mdays[k];
  if (m > 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) days = days + 1;
  return days + d - 1;
}

static char *mnames[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                           "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
static char *wnames[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

static char *dnum(char *s, long *v) {
  if (*s < '0' || *s > '9') return 0;
  *v = 0;
  while (*s >= '0' && *s <= '9') { *v = *v * 10 + (*s - '0'); s = s + 1; }
  return s;
}

static char *dsp(char *s) {
  while (*s == ' ' || *s == '\t') s = s + 1;
  return s;
}

/* "hh:mm[:ss]" を読む */
static char *dclock(char *s, long *hh, long *mi, long *ss) {
  s = dnum(s, hh);
  if (s == 0 || *s != ':') return 0;
  s = dnum(s + 1, mi);
  if (s == 0) return 0;
  *ss = 0;
  if (*s == ':') { s = dnum(s + 1, ss); if (s == 0) return 0; }
  return s;
}

/* date -d の文字列を UTC の秒にする。受ける形は 3 つ:
 *   @秒
 *   [曜日] 月名 日 hh:mm[:ss] [UTC|GMT] 年   (date の既定の出力の形)
 *   年-月-日 [hh:mm[:ss]] [UTC|GMT|Z]
 * 時刻の帯は UTC だけを受ける。読めなければ -1 を返す */
static int dparse(char *s, long *t) {
  long y;
  long mo;
  long d;
  long hh;
  long mi;
  long ss;
  int k;
  s = dsp(s);
  if (*s == '@') {
    int neg;
    neg = 0;
    s = s + 1;
    if (*s == '-') { neg = 1; s = s + 1; }
    s = dnum(s, t);
    if (s == 0 || *dsp(s) != 0) return -1;
    if (neg) *t = -*t;
    return 0;
  }
  hh = 0; mi = 0; ss = 0;
  if (*s >= '0' && *s <= '9') {
    s = dnum(s, &y);
    if (s == 0 || *s != '-') return -1;
    s = dnum(s + 1, &mo);
    if (s == 0 || *s != '-') return -1;
    s = dnum(s + 1, &d);
    if (s == 0) return -1;
    if (*s == 'T') s = s + 1;
    s = dsp(s);
    if (*s >= '0' && *s <= '9') {
      s = dclock(s, &hh, &mi, &ss);
      if (s == 0) return -1;
    }
  } else {
    for (k = 0; k < 7; k = k + 1)
      if (strncmp(s, wnames[k], 3) == 0) { s = dsp(s + 3); break; }
    if (*s == ',') s = dsp(s + 1);
    for (k = 0; k < 12; k = k + 1)
      if (strncmp(s, mnames[k], 3) == 0) break;
    if (k == 12) return -1;
    mo = k + 1;
    s = dnum(dsp(s + 3), &d);
    if (s == 0) return -1;
    s = dclock(dsp(s), &hh, &mi, &ss);
    if (s == 0) return -1;
    s = dsp(s);
    if (strncmp(s, "UTC", 3) == 0 || strncmp(s, "GMT", 3) == 0) s = dsp(s + 3);
    s = dnum(s, &y);
    if (s == 0) return -1;
  }
  s = dsp(s);
  if (strncmp(s, "UTC", 3) == 0 || strncmp(s, "GMT", 3) == 0) s = s + 3;
  else if (*s == 'Z') s = s + 1;
  if (*dsp(s) != 0) return -1;
  if (mo < 1 || mo > 12 || d < 1 || d > 31 || hh > 23 || mi > 59 || ss > 60)
    return -1;
  *t = daysfrom(y, (int)mo, (int)d) * 86400L + hh * 3600L + mi * 60L + ss;
  return 0;
}

static void outnum(long v, int w) {
  char b[24];
  int n;
  int neg;
  unsigned long u;
  n = 0;
  neg = v < 0;
  u = neg ? (unsigned long)(-v) : (unsigned long)v;
  do { b[n] = (char)('0' + (int)(u % 10)); n = n + 1; u = u / 10; } while (u != 0);
  while (n < w) { b[n] = '0'; n = n + 1; }
  if (neg) outs("-");
  while (n > 0) { n = n - 1; outsn(b + n, 1); }
}

/* date -d 文字列 [+書式]。書式の既定は date の既定の出力の形。
 * 書式は %s %Y %m %d %H %M %S %a %b %e %y %j %u %w %F %T %% を受ける。
 * 時刻の帯は UTC。今の時刻を読む手段を持たないので -d は欠かせない */
static int t_date(int ac, char **av) {
  int i;
  char *ds;
  char *fmt;
  long t;
  long days;
  long secs;
  long y;
  int mo;
  int d;
  int wd;
  long yday;
  ds = 0;
  fmt = "%a %b %e %H:%M:%S UTC %Y";
  for (i = 1; i < ac; i = i + 1) {
    if (strncmp(av[i], "-d", 2) == 0 && strcmp(av[i], "-d") != 0) ds = av[i] + 2;
    else if (strcmp(av[i], "-d") == 0 || strcmp(av[i], "--date") == 0) {
      i = i + 1;
      if (i >= ac) { errs("date: -d needs an argument\n"); return 1; }
      ds = av[i];
    } else if (strncmp(av[i], "--date=", 7) == 0) ds = av[i] + 7;
    else if (strcmp(av[i], "-u") == 0) ;
    else if (av[i][0] == '+') fmt = av[i] + 1;
    else { errs("date: bad argument\n"); return 1; }
  }
  if (ds == 0) { errs("date: give the time with -d\n"); return 1; }
  if (dparse(ds, &t) < 0) {
    errs("date: invalid date '"); errs(ds); errs("'\n");
    return 1;
  }
  days = t / 86400L;
  secs = t % 86400L;
  if (secs < 0) { secs = secs + 86400L; days = days - 1; }
  wd = (int)((days % 7 + 11) % 7);
  y = 1970;
  for (;;) {
    long len;
    len = 365 + ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0);
    if (days < 0) { y = y - 1; days = days + 365 + ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0); continue; }
    if (days < len) break;
    days = days - len;
    y = y + 1;
  }
  yday = days;
  for (mo = 1; mo < 12; mo = mo + 1)
    if (daysfrom(y, mo + 1, 1) - daysfrom(y, 1, 1) > yday) break;
  d = (int)(yday - (daysfrom(y, mo, 1) - daysfrom(y, 1, 1))) + 1;
  for (; *fmt; fmt = fmt + 1) {
    if (*fmt != '%' || fmt[1] == 0) { outsn(fmt, 1); continue; }
    fmt = fmt + 1;
    switch (*fmt) {
    case 's': outnum(t, 1); break;
    case 'Y': outnum(y, 4); break;
    case 'y': outnum(y % 100, 2); break;
    case 'm': outnum(mo, 2); break;
    case 'd': outnum(d, 2); break;
    case 'e': if (d < 10) outs(" "); outnum(d, 1); break;
    case 'H': outnum(secs / 3600, 2); break;
    case 'M': outnum(secs / 60 % 60, 2); break;
    case 'S': outnum(secs % 60, 2); break;
    case 'j': outnum(yday + 1, 3); break;
    case 'u': outnum(wd == 0 ? 7 : wd, 1); break;
    case 'w': outnum(wd, 1); break;
    case 'a': outs(wnames[wd]); break;
    case 'b': outs(mnames[mo - 1]); break;
    case 'F':
      outnum(y, 4); outs("-"); outnum(mo, 2); outs("-"); outnum(d, 2);
      break;
    case 'T':
      outnum(secs / 3600, 2); outs(":"); outnum(secs / 60 % 60, 2);
      outs(":"); outnum(secs % 60, 2);
      break;
    case '%': outs("%"); break;
    default: outs("%"); outsn(fmt, 1); break;
    }
  }
  outs("\n");
  return 0;
}

/* find の式。主の並び (-name・-type・-print) を左から AND で結ぶ。
 * -print が 1 つも無ければ，式が真になった名前を出す */
struct fprim {
  int kind;   /* 'n' -name，'t' -type，'p' -print */
  char *arg;
};
static struct fprim *fprims;
static int nfprim;
static int fhasprint;
static int fmaxd;
static int fmind;
static int fstat1;

static int fbase(char *path, char *out, int max) {
  int n;
  int e;
  n = (int)strlen(path);
  while (n > 1 && path[n - 1] == '/') n = n - 1;
  e = n;
  while (n > 0 && path[n - 1] != '/') n = n - 1;
  if (e - n + 1 > max) return -1;
  memcpy(out, path + n, (size_t)(e - n));
  out[e - n] = 0;
  if (e - n == 0 && e > 0) { out[0] = '/'; out[1] = 0; }
  return 0;
}

static void fvisit(char *path, int depth) {
  struct stat sb;
  int isdir;
  int k;
  int ok;
  char base[256];
  if (lstat(path, &sb) < 0) {
    errs("find: "); errs(path); errs(": no such file or directory\n");
    fstat1 = 1;
    return;
  }
  isdir = S_ISDIR(sb.st_mode);
  ok = depth >= fmind;
  if (fbase(path, base, (int)sizeof base) < 0) base[0] = 0;
  for (k = 0; ok && k < nfprim; k = k + 1) {
    if (fprims[k].kind == 'n') ok = gmatch(fprims[k].arg, base);
    else if (fprims[k].kind == 't') {
      int c;
      c = fprims[k].arg[0];
      if (c == 'd') ok = isdir;
      else if (c == 'f') ok = S_ISREG(sb.st_mode);
      else if (c == 'l') ok = S_ISLNK(sb.st_mode);
      else ok = 0;
    } else if (fprims[k].kind == 'p') { outs(path); outs("\n"); }
  }
  if (ok && !fhasprint) { outs(path); outs("\n"); }
  if (isdir && (fmaxd < 0 || depth < fmaxd)) {
    DIR *dp;
    struct dirent *e;
    char **nm;
    int nn;
    int cn;
    int i;
    int pl;
    dp = opendir(path);
    if (dp == 0) return;
    nm = 0;
    nn = 0;
    cn = 0;
    while ((e = readdir(dp)) != 0) {
      if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
      nm = (char **)grow(nm, &cn, nn + 1, (int)sizeof *nm);
      nm[nn] = (char *)malloc(strlen(e->d_name) + 1);
      if (nm[nn] == 0) break;
      strcpy(nm[nn], e->d_name);
      nn = nn + 1;
    }
    closedir(dp);
    pl = (int)strlen(path);
    for (i = 0; i < nn; i = i + 1) {
      char *sub;
      sub = (char *)malloc((size_t)(pl + strlen(nm[i]) + 2));
      if (sub != 0) {
        strcpy(sub, path);
        if (pl > 0 && path[pl - 1] == '/') strcpy(sub + pl, nm[i]);
        else { sub[pl] = '/'; strcpy(sub + pl + 1, nm[i]); }
        fvisit(sub, depth + 1);
        free(sub);
      }
      free(nm[i]);
    }
    free(nm);
  }
}

/* find [経路...] [-maxdepth N] [-mindepth N] [-name 型] [-type d|f|l] [-print]。
 * 経路が無ければ "."。ディレクトリの中は readdir の順に辿る */
static int t_find(int ac, char **av) {
  int i;
  int np;
  int cp;
  int k;
  i = 1;
  while (i < ac && (av[i][0] != '-' || av[i][1] == 0) && av[i][0] != '!' && av[i][0] != '(')
    i = i + 1;
  np = i - 1;
  fprims = 0;
  nfprim = 0;
  cp = 0;
  fhasprint = 0;
  fmaxd = -1;
  fmind = 0;
  fstat1 = 0;
  for (; i < ac; i = i + 1) {
    char *a;
    a = av[i];
    if (strcmp(a, "-print") == 0) {
      fprims = (struct fprim *)grow(fprims, &cp, nfprim + 1, (int)sizeof *fprims);
      fprims[nfprim].kind = 'p';
      fprims[nfprim].arg = 0;
      nfprim = nfprim + 1;
      fhasprint = 1;
      continue;
    }
    if (strcmp(a, "-name") == 0 || strcmp(a, "-type") == 0
        || strcmp(a, "-maxdepth") == 0 || strcmp(a, "-mindepth") == 0) {
      if (i + 1 >= ac) { errs("find: missing argument to "); errs(a); errs("\n"); return 1; }
      if (a[1] == 'm') {
        if (av[i + 1][0] < '0' || av[i + 1][0] > '9') { errs("find: bad depth\n"); return 1; }
        if (a[2] == 'a') fmaxd = atoi(av[i + 1]);
        else fmind = atoi(av[i + 1]);
      } else {
        if (a[1] == 't' && (strlen(av[i + 1]) != 1 || strchr("dfl", av[i + 1][0]) == 0)) {
          errs("find: bad -type\n");
          return 1;
        }
        fprims = (struct fprim *)grow(fprims, &cp, nfprim + 1, (int)sizeof *fprims);
        fprims[nfprim].kind = a[1] == 'n' ? 'n' : 't';
        fprims[nfprim].arg = av[i + 1];
        nfprim = nfprim + 1;
      }
      i = i + 1;
      continue;
    }
    errs("find: unknown predicate "); errs(a); errs("\n");
    free(fprims);
    return 1;
  }
  if (np == 0) fvisit(".", 0);
  for (k = 1; k <= np; k = k + 1) fvisit(av[k], 0);
  free(fprims);
  return fstat1;
}

/* 道具を引く。組込みの表と同じ形で返す */
static int tool(int ac, char **av, int *st) {
  char *c;
  c = av[0];
  if (strcmp(c, "cat") == 0) { *st = t_cat(ac, av); return 1; }
  if (strcmp(c, "head") == 0) { *st = t_head(ac, av); return 1; }
  if (strcmp(c, "rm") == 0) { *st = t_rm(ac, av); return 1; }
  if (strcmp(c, "mkdir") == 0) { *st = t_mkdir(ac, av); return 1; }
  if (strcmp(c, "grep") == 0) { *st = t_grep(ac, av); return 1; }
  if (strcmp(c, "egrep") == 0 || strcmp(c, "fgrep") == 0) { *st = t_grep(ac, av); return 1; }
  if (strcmp(c, "ls") == 0) { *st = t_ls(ac, av); return 1; }
  if (strcmp(c, "rmdir") == 0) { *st = t_rmdir(ac, av); return 1; }
  if (strcmp(c, "sleep") == 0) { *st = t_sleep(ac, av); return 1; }
  if (strcmp(c, "uniq") == 0) { *st = t_uniq(ac, av); return 1; }
  if (strcmp(c, "od") == 0) { *st = t_od(ac, av); return 1; }
  if (strcmp(c, "diff") == 0) { *st = t_diff(ac, av); return 1; }
  if (strcmp(c, "cmp") == 0) { *st = t_cmp(ac, av); return 1; }
  if (strcmp(c, "getconf") == 0) { *st = t_getconf(ac, av); return 1; }
  if (strcmp(c, "cp") == 0) { *st = t_cp(ac, av); return 1; }
  if (strcmp(c, "mv") == 0) { *st = t_mv(ac, av); return 1; }
  if (strcmp(c, "ln") == 0) { *st = t_ln(ac, av); return 1; }
  if (strcmp(c, "uname") == 0) { *st = t_uname(ac, av); return 1; }
  if (strcmp(c, "tr") == 0) { *st = t_tr(ac, av); return 1; }
  if (strcmp(c, "expr") == 0) { *st = t_expr(ac, av); return 1; }
  if (strcmp(c, "basename") == 0) { *st = t_basename(ac, av); return 1; }
  if (strcmp(c, "dirname") == 0) { *st = t_dirname(ac, av); return 1; }
  if (strcmp(c, "wc") == 0) { *st = t_wc(ac, av); return 1; }
  if (strcmp(c, "sort") == 0) { *st = t_sort(ac, av); return 1; }
  if (strcmp(c, "touch") == 0) { *st = t_touch(ac, av); return 1; }
  if (strcmp(c, "chmod") == 0) { *st = t_chmod(ac, av); return 1; }
  if (strcmp(c, "command") == 0) { *st = b_command(ac, av); return 1; }
  if (strcmp(c, "env") == 0) { *st = t_env(ac, av); return 1; }
  if (strcmp(c, "tail") == 0) { *st = t_tail(ac, av); return 1; }
  if (strcmp(c, "mktemp") == 0) { *st = t_mktemp(ac, av); return 1; }
  if (strcmp(c, "cut") == 0) { *st = t_cut(ac, av); return 1; }
  if (strcmp(c, "sha1sum") == 0) { *st = t_sha1sum(ac, av); return 1; }
  if (strcmp(c, "date") == 0) { *st = t_date(ac, av); return 1; }
  if (strcmp(c, "find") == 0) { *st = t_find(ac, av); return 1; }
  return 0;
}
