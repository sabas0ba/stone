/* app30.lds --- stone の OS の実行形式の割付け (docs/stage020-cxx.md 2 章)
 *
 * kernel32 は 0x8600_0000 以上に置く ELF を読む。.init_array の境は libc30 の
 * posix/start.c が読む。
 */
ENTRY(_start)
SECTIONS
{
  . = 0x86000000;
  .text : { *(.text .text.*) }
  .rodata : { *(.rodata .rodata.*) }
  . = ALIGN(16);
  .init_array : {
    __init_array_start = .;
    KEEP(*(.init_array .init_array.*))
    __init_array_end = .;
  }
  .data : { *(.data .data.* .sdata .sdata.*) }
  . = ALIGN(16);
  .bss : { *(.sbss .sbss.* .bss .bss.*) *(COMMON) }
  _end = .;
}
