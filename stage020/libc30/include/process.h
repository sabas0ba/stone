/* process.h --- 子を起動して終わりを待つ関数 (DJGPP の一部。第 30 世代)
 *
 * GCC のドライバが使う libiberty の pex-djgpp.c が読む。fork と exec を持たない
 * OS のための実装で，stone の spawn と同じく，子の終わりを待ってから戻る。
 *
 * 戻り値は wait の status の形 (終了コード << 8) である。起動できなければ -1 で，
 * errno に理由を置く。mode は P_WAIT だけを受ける。p の付くものは，名前に / が
 * 無ければ環境変数 PATH の階層 (無ければ /) を順に探す。env が無いものは environ を渡す。
 * 実装は posix/process.c。
 */
#ifndef _PROCESS_H
#define _PROCESS_H

#ifdef __cplusplus
extern "C" {
#endif

#define P_WAIT 1

int spawnv(int mode, const char *path, char *const argv[]);
int spawnve(int mode, const char *path, char *const argv[], char *const envp[]);
int spawnvp(int mode, const char *path, char *const argv[]);
int spawnvpe(int mode, const char *path, char *const argv[], char *const envp[]);

#ifdef __cplusplus
}
#endif

#endif
