/* a.cc と b.cc が共に読む定義 */
extern "C" int printf (const char *, ...);

template <typename T> struct table { static const T v[8]; };
/* 結合した実行形式の中のこの並びを数えて，1 つだけ残ったことを見る */
template <typename T> const T table<T>::v[8] = { 'C', 'O', 'M', 'D', 'A', 'T', '-', '1' };
template <typename T> T twice (T x) { return x + x + T (table<char>::v[0]); }
inline int counter () { int n = 0; for (int i = 0; i < 8; i++) n += table<char>::v[i]; return n; }
struct base { virtual ~base () {} virtual int f () { return 1; } };
template <typename T> struct der : base { int f () { return (int) sizeof (T) + twice (1); } };
