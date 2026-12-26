/* predef-ncc2.h --- ncc2 が前もって定義するマクロ (docs/stage020-cxx.md 2 章)
 *
 * GCC 4.6.4 と名乗る点と対象の値は stage019/predef-rv32-gcc46.h (Linux を訳す
 * ncc1 のもの) と同じである。違いは次の 2 つ。
 *
 *   - __OPTIMIZE__ を定義しない。ncc2 は展開をしないので，展開を前提にした
 *     見出しの定義を選ばせない
 *   - C++ では __GNUG__ を定義する。例外と実行時型情報は無いので，
 *     __EXCEPTIONS と __GXX_RTTI は定義しない
 *
 * __cplusplus (199711L) と __STDC_HOSTED__ は前処理器が自分で定義する。
 */

/* 版 */
#define __GNUC__ 4
#define __GNUC_MINOR__ 6
#define __GNUC_PATCHLEVEL__ 4
#define __VERSION__ "4.6.4 (stone)"
#define __GNUC_GNU_INLINE__ 1
/* __STDC_HOSTED__ は cpp が自分で定義する */

/* 対象 */
#define __riscv 1
#define __riscv_xlen 32
#define __riscv_mul 1
#define __riscv_div 1
#define __riscv_muldiv 1
#define __riscv_atomic 1
#define __riscv_float_abi_soft 1
#define __riscv_cmodel_medlow 1
#define __ILP32__ 1
#define _ILP32 1
#define __ELF__ 1

/* -std=gnu89 の GNU/Linux の処理系は linux / unix も定義する */
#define __linux__ 1
#define __linux 1
#define __gnu_linux__ 1
#define linux 1
#define __unix__ 1
#define __unix 1
#define unix 1

/* 型の大きさと範囲 */
#define __CHAR_BIT__ 8
#define __CHAR_UNSIGNED__ 1
#define __SIZEOF_SHORT__ 2
#define __SIZEOF_INT__ 4
#define __SIZEOF_LONG__ 4
#define __SIZEOF_LONG_LONG__ 8
#define __SIZEOF_POINTER__ 4
#define __SIZEOF_SIZE_T__ 4
#define __SIZEOF_PTRDIFF_T__ 4
#define __SIZEOF_WCHAR_T__ 4
#define __SIZEOF_WINT_T__ 4
#define __SIZEOF_FLOAT__ 4
#define __SIZEOF_DOUBLE__ 8
#define __SIZEOF_LONG_DOUBLE__ 16
#define __SCHAR_MAX__ 127
#define __SHRT_MAX__ 32767
#define __INT_MAX__ 2147483647
#define __LONG_MAX__ 2147483647L
#define __LONG_LONG_MAX__ 9223372036854775807LL
#define __WCHAR_MAX__ 2147483647
#define __SIZE_TYPE__ unsigned int
#define __PTRDIFF_TYPE__ int
#define __WCHAR_TYPE__ int
#define __WINT_TYPE__ unsigned int
#define __INTMAX_TYPE__ long long int
#define __UINTMAX_TYPE__ long long unsigned int
#define __BIGGEST_ALIGNMENT__ 16

/* バイト順 */
#define __ORDER_LITTLE_ENDIAN__ 1234
#define __ORDER_BIG_ENDIAN__ 4321
#define __ORDER_PDP_ENDIAN__ 3412
#define __BYTE_ORDER__ __ORDER_LITTLE_ENDIAN__

/* C++ */
#ifdef __cplusplus
#define __GNUG__ 4
#define __GXX_WEAK__ 1
#endif
