# crt0.s --- プロセスの入口と syscall (docs/stage020-cxx.md 2 章)
# SPDX-License-Identifier: Apache-2.0
#
# kernel32 は [argc][argv...][0][envp...][0] を指す sp で _start に入る
# (Linux と同じ形)。.bss は ELF を載せる時に 0 で埋められている。

    .text
    .globl _start
    .type _start, @function
_start:
    lw a0, 0(sp)
    addi a1, sp, 4
    slli t0, a0, 2
    add a2, a1, t0
    addi a2, a2, 4
    andi sp, sp, -16
    li ra, 0
    call __libc_start           # 戻らない
    .size _start, .-_start

# int sys_ecall(int n, int a, int b, int c): a7 = n，a0〜a2 = a・b・c
    .globl sys_ecall
    .type sys_ecall, @function
sys_ecall:
    mv a7, a0
    mv a0, a1
    mv a1, a2
    mv a2, a3
    ecall
    ret
    .size sys_ecall, .-sys_ecall
