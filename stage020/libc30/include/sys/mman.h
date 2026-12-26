/* sys/mman.h --- ファイルの写し (POSIX の一部。第 29 世代)
 *
 * Linux の modpost と file2alias がファイルを MAP_PRIVATE で写して読む
 * (書き換えはするが，ファイルへは戻さない)。カーネルに仮想記憶の写しは
 * 無いので，libc が malloc した領域へファイルを読み込んで返す。
 * MAP_PRIVATE の約束 (書いてもファイルは変わらず，他のプロセスにも
 * 見えない) はこれで満たす。
 *
 * 受けるのは MAP_PRIVATE (MAP_ANONYMOUS を足してもよい) だけで，
 * MAP_SHARED は EINVAL で断る。写した後にファイルを書き換えても写しには
 * 映らない。munmap は mmap が返した番地を丸ごと解放する (一部だけを
 * 外すことはできない)。off はページ (4096 バイト) の倍数に限る。
 * ファイルの終わりより先は 0 で埋める。prot と addr は見ない。
 * 実装は posix/sys29.c。
 */
#ifndef _SYS_MMAN_H
#define _SYS_MMAN_H

#include <stddef.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PROT_NONE  0
#define PROT_READ  1
#define PROT_WRITE 2
#define PROT_EXEC  4

#define MAP_SHARED    1
#define MAP_PRIVATE   2
#define MAP_ANONYMOUS 0x20
#define MAP_ANON      MAP_ANONYMOUS

#define MAP_FAILED ((void *)-1)

void *mmap(void *addr, size_t len, int prot, int flags, int fd, off_t off);
int munmap(void *addr, size_t len);

#ifdef __cplusplus
}
#endif

#endif
