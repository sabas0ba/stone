/* 64 bit に収まらない 10 進の整数リテラル。我々もホストも誤りにする
 * (tools/diff17.sh)。docs/stage019-linux.md 12.3。 */
int putc(int c);

int main(void) {
  putc(18446744073709551616 > 0 ? 'y' : 'n');
  return 0;
}
