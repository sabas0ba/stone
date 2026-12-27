/* unistd.h --- syscall の薄い包み (POSIX 風。第 13 世代)
 *
 * 実装は lib/posix/sys.c。前置部が提供する生のスタブ (sys_read など) を
 * 呼び，失敗 (-errno) を errno へ写して -1 を返す
 * (docs/stage012-os.md 6.3)。
 *
 * 非目標: fork / exec / pipe。プログラムの起動は spawn
 * (子の終わりを待つ逐次実行。docs/stage013-tools.md 3.2) だけを持つ。
 */
#ifndef _UNISTD_H
#define _UNISTD_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 符号つきの大きさ (POSIX)。第 6 部の実測: tcc の full_read が使う。
 * **見張りを付ける** —— sys/types.h も同じ型を持つので，両方を読む
 * ソース (zlib) で二重の typedef になる (第 21 世代) */
#ifndef _SSIZE_T_DEFINED
#define _SSIZE_T_DEFINED
typedef int ssize_t;
#endif

int read(int fd, void *buf, size_t n);
int write(int fd, const void *buf, size_t n);
int close(int fd);

/* ファイル内の位置を動かす。実体は posix/sys.c にあったが、**どの
 * ヘッダにも宣言が無かった** —— 読む側は暗黙の int 宣言になっていた
 * (第 21 世代。docs/stage017-cc.md 32 章)。whence は stdio.h の
 * SEEK_SET / SEEK_CUR / SEEK_END */
long lseek(int fd, long off, int whence);

/* 作業ディレクトリ (第 16 世代。docs/stage016-os.md 7.3)。
 * getcwd は buf を返す。足りなければ errno = ERANGE で NULL */
int chdir(const char *path);
char *getcwd(char *buf, size_t size);

/* ファイルを消す (第 17 世代。docs/stage016-os.md 9.4)。
 * ディレクトリには適用できない (EISDIR)。開いている fd はそのまま使える */
int unlink(const char *path);

/* 空のディレクトリを消す (第 19 世代)。子が残れば ENOTEMPTY，作業
 * ディレクトリか fd が指していれば EBUSY */
int rmdir(const char *path);

/* 記憶域の末尾を n バイト伸ばし，伸ばす前の末尾を返す。失敗は (void *)-1 */
void *sbrk(int n);

/* path を起動して終わりを待ち，子の終了コード (0..255) を返す。失敗は -1。
 * argv は NULL 終端 (NULL なら {path} 相当)。in / out は子の標準入出力を
 * 結ぶ sfs ファイル名 (NULL なら親と同じ先を継ぐ) */
int spawn(const char *path, char **argv, char *in, char *out);

/* spawn に標準エラーの行き先を足したもの (第 18 世代)。
 * err が NULL なら親と同じ先を継ぐ (kernel31 以前は端末，kernel32 は
 * 親の fd 2) */
int spawn2(const char *path, char **argv, char *in, char *out, char *err);

/* spawn2 に子の環境 envp ("名前=値" の NULL 終端の表) を足したもの
 * (第 27 世代。kernel31 の spawn3)。envp が NULL なら environ を渡す。
 * spawn と spawn2 も environ を渡す */
int spawne(const char *path, char **argv, char *in, char *out, char *err,
           char **envp);

/* spawne に flags を足したもの (第 28 世代。kernel32 の spawn4)。
 * flags は次の和である。kernel32 は子の fd 0〜2 を親と同じ「開いた
 * ファイルの記述」で継ぐので，継いだ出力へ子が書くと親の位置も進む。
 *
 *   SPAWN_OAPP  out を追記で開く。切り詰めず，書くたびに終わりへ足す
 *               (O_APPEND と同じ。sh の >>)
 *   SPAWN_EAPP  err を同じく追記で開く (2>>)
 *   SPAWN_E1    err が NULL のとき，子の fd 2 を親の fd 1 にする (2>&1)
 *   SPAWN_O2    out が NULL のとき，子の fd 1 を親の fd 2 にする (>&2)
 *
 * flags が 0 なら spawne と同じである。spawn4 を持たないカーネル
 * (kernel31 以前) の上では，flags が 0 のときに限り spawne で起動し直す
 * (0 でなければ ENOSYS) */
#define SPAWN_OAPP 1
#define SPAWN_EAPP 2
#define SPAWN_E1   4
#define SPAWN_O2   8
int spawnf(const char *path, char **argv, char *in, char *out, char *err,
           char **envp, int flags);

/* 走行の番号 (第 20 世代。第 28 世代でカーネルに訊くようにした)。
 *
 * kernel32 の getpid (172) は，最初のプロセスを 1 とし，spawn のたびに
 * 1 ずつ増やした番号を返す。番号を使い回さないので，入れ子のシェルが
 * $$ で作る一時ファイルの名前はぶつからない。
 * getpid を持たないカーネルの上では第 27 世代までと同じく 1 を返す。
 * **0 を返さない**のは，0 を「番号が無い」の意味に使う書き方がある
 * ためである */
int getpid(void);

/* 端末か。kernel32 は fd の先が端末かを答えないので，いつも 0 と
 * errno = ENOTTY を返す (色付けや行単位の緩衝を選ぶ側は，端末でないと読む) */
int isatty(int fd);

/* fd の複製 (posix/process.c)。同じ「開いたファイルの記述」を指し，位置を共有する。
 * kernel33 が持つ。kernel32 以前の上では -1 と ENOSYS */
int dup(int fd);
int dup2(int from, int to);
void _exit(int status);

/* 実行時の上限を訊く (第 25 世代。docs/stage017-gcc.md 8.9)。
 *
 * **答を持っている名前だけを定義する。** 名前を定義しておいて -1 を
 * 返すと，呼び手は「上限が無い」と読む (POSIX の約束)。持っていない
 * 上限をそう読ませるのは嘘になるので，名前ごと配らない。
 *
 *   _SC_CLK_TCK    1 秒あたりの tick 数。times() の単位 (100)
 *   _PC_PATH_MAX   経路の長さの上限。終端の NUL を含めて PATH_MAX (256)
 *
 * 番号は glibc と同じにしてある */
#define _SC_CLK_TCK   2
#define _PC_PATH_MAX  4
long sysconf(int name);
long pathconf(const char *path, int name);

/* ---- 第 26 世代 (GCC の cc1 が使うもの。docs/stage017-gcc.md 8.15) ---- */

/* access の mode。sfs に許可は無く，在るファイルはどれも読み書きでき，
 * spawn で起動できる。したがって答は「在るか」だけで決まる */
#define F_OK 0
#define X_OK 1
#define W_OK 2
#define R_OK 4
int access(const char *path, int mode);

/* 割付けの単位。libc の morecore は 4096 バイト未満を sbrk しない
 * (posix/morecore.c)。MMU の頁ではない —— このカーネルは MMU を使わない */
int getpagesize(void);

/* 環境変数の並び (第 27 世代)。kernel31 が子に渡した環境を，最初に
 * 使われた時に取り込む。そのため変数ではなく関数を通して読む形にしてある。
 * `extern char **environ;` と自分で宣言してはいけない (posix/env.c) */
char ***__environp(void);
#define environ (*__environp())

/* 選択肢の解析 (POSIX。第 29 世代。src/misc29.c) */
extern char *optarg;
extern int optind;
extern int opterr;
extern int optopt;
int getopt(int argc, char **argv, const char *optstring);

#ifdef __cplusplus
}
#endif

#endif
