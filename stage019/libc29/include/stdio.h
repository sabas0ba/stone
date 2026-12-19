/* stdio.h --- 入出力 (C89 7.9)
 *
 * 実装は lib/posix/stdio.c。方針は docs/stage012-os.md 6.4。
 *
 * FILE は fd と 1 バイトの押し戻し (ungetc 用) を持つだけで，
 * **バッファリングはしない**。正しさを先に置き，速度は測ってから考える。
 *
 * stdin / stdout / stderr を関数を呼ぶマクロにしているのは，初期値つきの
 * 大域構造体を避けるためである (C89 はこれらがマクロでもよいと定める)。
 *
 * 非目標: 緩衝 (setvbuf は無緩衝の要求にだけ応じる。第 25 世代)，FILE から
 * 読む scanf / fscanf，%f (浮動小数点)。sscanf / vsscanf は第 29 世代で
 * 書式の全体 (浮動小数点を除く) を読む (src/misc29.c)。
 *
 * ---- 追記 ("a") について (第 21 世代) ----
 *
 * 第 20 世代までの `fopen(path, "a")` は **O_WRONLY | O_CREAT で開く
 * だけ**だった。カーネルは記述子の位置を 0 から始めるので，**既存の
 * ファイルの先頭から上書きする**。stage014/libc.md の「制限」に
 * そう書いてあり，そこには「seek 系の syscall がそもそも無いので
 * 逃げ道も無い」ともあった。
 *
 * **その前提はもう成り立たない。** lseek (62) が入っている
 * (docs/stage017-cc.md 11 章)。そこで `app` を立て，**書く前に必ず
 * 末尾へ移動する**形で追記を libc の側に実装した。我々は単一の走行なので
 * (spawn は子の終わりを待つ)，これで POSIX の O_APPEND と同じ意味に
 * なる —— 途中で fseek しても、次に書くのは末尾である。
 *
 * **生の O_APPEND は open() が拒む。** カーネルが知らないフラグを黙って
 * 捨てるためで、こちらは実装していない (fcntl.h の註)。
 */
#ifndef _STDIO_H
#define _STDIO_H

#include <stddef.h>
#include <stdarg.h>

#define EOF (-1)

typedef struct {
  int fd;                       /* ファイル記述子。-1 は未使用 */
  int back;                     /* 押し戻した 1 バイト。-1 は無し */
  int eof;                      /* 終端に達した */
  int err;                      /* 誤りが起きた */
  int app;                      /* 追記の流れ (第 21 世代)。下の註 */
} FILE;

FILE *__stdfile(int i);
#define stdin  __stdfile(0)
#define stdout __stdfile(1)
#define stderr __stdfile(2)

FILE *fopen(char *path, char *mode);
int fclose(FILE *f);
int fgetc(FILE *f);
int fputc(int c, FILE *f);
int ungetc(int c, FILE *f);
size_t fread(void *buf, size_t size, size_t n, FILE *f);
size_t fwrite(void *buf, size_t size, size_t n, FILE *f);
char *fgets(char *s, int n, FILE *f);
int fputs(char *s, FILE *f);
int feof(FILE *f);
int ferror(FILE *f);
int fflush(FILE *f);

/* 緩衝の指定 (C89 7.9.5.5 / 7.9.5.6。第 25 世代)。
 *
 * **我々の FILE は緩衝しない** (ファイル頭の註)。setvbuf は無緩衝 (_IONBF)
 * の要求だけに応じ，緩衝 (_IOFBF / _IOLBF) の要求には「応じられない」と
 * 非 0 を返す (7.9.5.6 が認める返し方である)。setbuf は setvbuf を呼ぶだけで，
 * 緩衝を頼まれても無緩衝のままになる。出力の中身は変わらない。
 *
 * BUFSIZ は setbuf に渡す器の大きさの約束である (C89 は 256 以上を求める)。
 * 我々は器を使わないので，値は約束としてだけ意味を持つ。
 *
 * GCC の gcc/ は BUFSIZ が定義されているかで <stdio.h> を読んだかを判断し，
 * asm_out_file / dump_file などの宣言をその下に置く
 * (docs/stage017-gcc.md 8.11) */
#define _IOFBF 0
#define _IOLBF 1
#define _IONBF 2
#define BUFSIZ 512
int setvbuf(FILE *f, char *buf, int mode, size_t size);
void setbuf(FILE *f, char *buf);

/* putc は **マクロとして**置く。
 *
 * C89 7.9.1 は「この見出しで宣言する関数は，マクロとしても実装して
 * よい」と定めており，7.9.7.8 は putc について「関数ではなくマクロと
 * して実装してよい」と名指ししている。
 *
 * 関数宣言では無効である。**ビルドチェーンの前置部が 1 引数の putc を
 * primitive として持っている** (stage015/cc15ab.sc の bireg())。器の
 * 組込みが勝つので，2 引数の呼出しは引数個数の不一致 (5) になる。
 * 前置部の名前を替えると成果物がすべて変わるので，そこには触れない。
 *
 * **限界: 関数としては使えない。** C89 7.9.1 が認める `(putc)(c, f)` の
 * 形と `&putc` は，マクロが展開されないので前置部の 1 引数 putc に
 * 当たって 5 で落ちる。GCC 4.7.4 の libiberty / libcpp はどちらの形も
 * 使っていない (呼出しの形だけ)。**会ってから足す**
 * (docs/stage017-gcc.md 8.3 の 8)。 */
#define putc(c, f) fputc((c), (f))

/* getc も同じ理由でマクロにする (第 24 世代)。
 *
 * **前置部は 0 引数の getc を持っている** (標準入力から 1 バイト)。
 * 1 引数の呼出しは引数個数の不一致 (5) になる —— putc と同じ形の
 * 衝突で，違うのは組込みの引数が 1 個ではなく 0 個であることだけ。
 * 7.9.7.5 は getc を「関数ではなくマクロとして実装してよい」と名指し
 * している。
 *
 * **これは第 24 世代で初めて見えた不足である。** libcpp/files が
 * `struct stat` の st_mode で先に止まっていたので，その先にある
 * `getc (f)` まで届いていなかった (docs/stage017-gcc.md 8.5)。
 *
 * 限界は putc と同じ —— `(getc)(f)` と `&getc` は展開されないので
 * 前置部の 0 引数 getc に当たる。 */
#define getc(f) fgetc((f))

int getchar(void);
int putchar(int c);
int puts(char *s);
int printf(char *fmt, ...);
int snprintf(char *buf, size_t size, char *fmt, ...);
int vsnprintf(char *buf, size_t size, char *fmt, va_list ap);
int sscanf(char *s, char *fmt, ...);
int vsscanf(char *s, char *fmt, va_list ap);
long ftell(FILE *f);
int fseek(FILE *f, long off, int whence);
FILE *fdopen(int fd, char *mode);
int remove(char *path);
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
int sprintf(char *buf, char *fmt, ...);
int vfprintf(FILE *f, char *fmt, va_list ap);
int vsprintf(char *buf, char *fmt, va_list ap);
int fprintf(FILE *f, char *fmt, ...);

/* ---- 第 26 世代 (docs/stage017-gcc.md 8.15) ---- */
int fileno(FILE *f);
/* 同じ FILE の枠で開き直す。前の記述子は閉じる */
FILE *freopen(char *path, char *mode, FILE *f);

/* 第 29 世代 (src/misc29.c) */
void perror(char *s);
int vprintf(char *fmt, va_list ap);
/* 第 29 世代 (posix/sys29.c)。rename は kernel32 の rename (507) を包む。
 * popen と pclose は命令の入出力を一時ファイルで中継する ("r" の命令は
 * popen の中で終わり，"w" の命令は pclose で走る。sys29.c の註) */
int rename(char *oldpath, char *newpath);
FILE *popen(char *cmd, char *mode);
int pclose(FILE *f);

#endif
