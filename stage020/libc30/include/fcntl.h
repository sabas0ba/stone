/* fcntl.h --- ファイルを開く (POSIX)
 *
 * 実装は lib/posix/sys.c。open は syscall の openat を包む
 * (RV32 には旧形式の open が無い。docs/stage012-os.md 5.4)。
 *
 * 値は Linux のものに合わせる。名前空間はフラットなので，カーネルは
 * ディレクトリ fd を使わない (docs/stage012-os.md 4.2)。
 */
#ifndef _FCNTL_H
#define _FCNTL_H

#ifdef __cplusplus
extern "C" {
#endif

#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR   2
#define O_CREAT  64
#define O_TRUNC  512

/* **定義はするが、我々のカーネルは追記を実装していない** (第 21 世代)。
 *
 * zlib の gzlib.c 228 行が `O_APPEND` を **#ifdef で守らずに**使うので、
 * 無いと zlib の gz 系が翻訳できない (docs/stage017-cc.md 32 章)。
 *
 * そこで名前だけ与え、**使われたら open() が EINVAL で拒む**
 * (posix/sys.c)。カーネルは知らないフラグを黙って捨てるので、定義だけして
 * 渡すと「追記のつもりが先頭から上書き」という静かに誤る形になる。
 * **拒むのは実装をさぼるためではなく、嘘をつかないためである。**
 *
 * O_CLOEXEC は **わざと定義しない**。zlib は #ifdef で守っているので、
 * 無ければその分岐が除かれて正しく動く。 */
#define O_APPEND 1024

/* O_CREAT と組で「既にあれば EEXIST で失敗する」(libc26)。libiberty の
 * mkstemps.c が一時ファイルを作るのに #ifdef で守らずに使う。
 *
 * カーネルの openat はこのフラグを知らないので，open() が先に stat して
 * 確かめる。確かめてから作るまでの間に他が割り込むことは無い ——
 * 走行は逐次で，spawn は子の終わりを待つ (下の助言的ロックと同じ理由)。
 * O_CREAT を伴わない O_EXCL は意味を持たないので見ない (Linux と同じ) */
#define O_EXCL   128

#define AT_FDCWD (-100)
/* unlinkat で空のディレクトリを消す (rmdir) */
#define AT_REMOVEDIR 0x200

/* 第 3 引数 (mode) は O_CREAT のとき渡される。sfs に許可は無いので
 * 受けて捨てる。tcc は 2 引数と 3 引数の両方で呼ぶ */
int open(const char *path, int flags, ...);

/* ---- 助言的ロック (第 20 世代) ----
 *
 * tcc の lib/tcov.c が，被覆率の表を書くときに書込みロックを取る。
 *
 * **我々には競合相手が居ない。** 走行は逐次で，spawn は子の終わりを
 * 待つ (docs/stage013-tools.md 3.2)。助言的ロックは「他の走行と
 * 折り合う」ためのものなので，相手が居ないなら**成功を返すのが正しい
 * 振舞い**である。何もしないのではなく，何もすることが無い。
 *
 * 値は Linux のものに合わせる。 */
#define F_RDLCK  0
#define F_WRLCK  1
#define F_UNLCK  2
#define F_GETLK  5
#define F_SETLK  6
#define F_SETLKW 7

struct flock {
  short l_type;
  short l_whence;
  long  l_start;
  long  l_len;
  int   l_pid;
};

/* 上のロックの命令だけを受ける。他は EINVAL で拒む —— 受けて捨てると，
 * 有効なつもりの指定が無効のまま通る。
 *
 * **開いていない fd は EBADF で拒む。** 負値だけでなく，999 のような
 * 「負でないが開いていない」ものも弾く (lseek で確かめる)。
 * 「相手が居ないから成功」は **開いている fd に対してだけ**正しい。
 *
 * **F_GETLK は答を書く。** 競合相手が居ないので答は常に
 * l_type = F_UNLCK である。書かずに成功を返すと，呼ぶ側は自分が入れた
 * l_type をそのまま読んで**衝突していると受け取る**。
 *
 * **arg が無い依頼は 3 つとも EINVAL で拒む。** 何を取る (何を問う) のか
 * が書いていないものを通すと，形の壊れた依頼が受理されたと読める。
 *
 * **中身も 3 つとも同じに見る。** l_type が F_RDLCK / F_WRLCK /
 * F_UNLCK のどれでもない，あるいは l_whence が SEEK_SET / SEEK_CUR /
 * SEEK_END のどれでもない依頼は EINVAL で拒む。問い合わせ (F_GETLK) も
 * 「どの種類の錠を，どの範囲について訊くのか」を書いて渡すものなので，
 * 取りに行く側と同じ形である。「知らないものは受けて捨てない」を，
 * 命令だけでなく**中身にも**当てる */
/* ---- close-on-exec (libc26) ----
 *
 * libiberty の pex-unix.c が `fcntl (fd, F_SETFD, FD_CLOEXEC)` と書く。
 *
 * **我々の spawn は子に fd 3 以上を渡さない** (kernel28 が子の表を
 * 空にする)。どの fd も既に close-on-exec である。そこで F_GETFD は
 * 常に FD_CLOEXEC を返し，F_SETFD は FD_CLOEXEC を立てる依頼だけを
 * 受ける。落とす依頼 (子に渡したい) は叶えられないので EINVAL で拒む */
#define F_GETFD    1
#define F_SETFD    2
#define FD_CLOEXEC 1

/* 第 3 引数は命令によって整数 (F_SETFD) か struct flock * (ロック) で
 * ある。POSIX の宣言どおり可変引数で受ける (libc25 までは void * で
 * 受けていたので，整数を渡す F_SETFD の呼出しが型で合わなかった) */
int fcntl(int fd, int cmd, ...);

#ifdef __cplusplus
}
#endif

#endif
