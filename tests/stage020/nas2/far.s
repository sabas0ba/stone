# 遠い条件分岐の試験 (docs/stage020-cxx.md 2 章)。±4 KiB に届かない分岐は，条件を
# 逆にした分岐と j の組になる。分岐の行き先を far.expect と比べる (verify/nas2far.sh)。far.expect を
# 作った時の .text は，llvm-mc 18 の出力とバイト単位で同じである
	.macro	n1 i
	addi	a0, a0, \i
	.endm
	.macro	n4 i
	addi	a0, a0, \i
	addi	a0, a0, \i
	addi	a0, a0, \i
	addi	a0, a0, \i
	.endm
	.macro	n16 i
	n4	\i
	n4	\i
	n4	\i
	n4	\i
	.endm
	.macro	n64 i
	n16	\i
	n16	\i
	n16	\i
	n16	\i
	.endm
	.macro	n256 i
	n64	\i
	n64	\i
	n64	\i
	n64	\i
	.endm
	.text
f:
	beq	a0, a1, .Lend
	bltz	a2, 9f
	bgtu	a3, a4, .Lend
	bnez	a0, .Lmid
1:
.Lback:
	n256	1
	n256	1
	n16	1
	n16	1
	n16	1
	n16	1
	n16	1
	n1	1
	n1	1
	n1	1
	n1	1
	n1	1
	n1	1
	n1	1
	n1	1
.Lmid:
	blez	a1, .Lback
	bgeu	a1, a2, 1b
	n256	2
	n16	2
	n16	2
	n16	2
	n16	2
	n16	2
	n16	2
	n16	2
	n16	2
	n16	2
	n16	2
	n16	2
	n16	2
	n16	2
	n16	2
	n16	2
	n1	2
	n1	2
	n1	2
	n1	2
	bne	a5, a6, 1b
	ble	a5, a6, f
	j	1b
	n256	9
	n16	9
	n16	9
	n16	9
	n16	9
	n16	9
	n16	9
	n16	9
	n16	9
	n16	9
	n16	9
	n1	9
	n1	9
	n1	9
	n1	9
	.balign	16
.Lend:
9:
	beqz	a0, g
	ret
g:
	ret
	# 届く境目: 前へ 4094 バイト以内，後ろへ 4096 バイト以内
	beq	a0, a1, .Lnear
	n256	3
	n256	3
	n256	3
	n16	3
	n16	3
	n16	3
	n16	3
	n16	3
	n16	3
	n16	3
	n16	3
	n16	3
	n16	3
	n16	3
	n16	3
	n16	3
	n16	3
	n16	3
	n1	3
	n1	3
	n1	3
	n1	3
	n1	3
	n1	3
	n1	3
	n1	3
	n1	3
	n1	3
	n1	3
	n1	3
	n1	3
	n1	3
.Lnear:
	bne	a0, a1, .Lfar
	n256	4
	n256	4
	n256	4
	n16	4
	n16	4
	n16	4
	n16	4
	n16	4
	n16	4
	n16	4
	n16	4
	n16	4
	n16	4
	n16	4
	n16	4
	n16	4
	n16	4
	n16	4
	n1	4
	n1	4
	n1	4
	n1	4
	n1	4
	n1	4
	n1	4
	n1	4
	n1	4
	n1	4
	n1	4
	n1	4
	n1	4
	n1	4
	n1	4
.Lfar:
	n256	5
	n256	5
	n256	5
	n256	5
	blt	a0, a1, .Lfar
	bge	a0, a1, .Lfar
	# 延びた分岐が次の分岐を届かなくする
	beq	a2, a3, .Lx
	beq	a2, a3, .Ly
	n256	6
	n256	6
	n256	6
	n16	6
	n16	6
	n16	6
	n16	6
	n16	6
	n16	6
	n16	6
	n16	6
	n16	6
	n16	6
	n16	6
	n16	6
	n16	6
	n16	6
	n16	6
	n1	6
	n1	6
	n1	6
	n1	6
	n1	6
	n1	6
	n1	6
	n1	6
	n1	6
	n1	6
	n1	6
	n1	6
	n1	6
.Lx:
	addi	a0, a0, 7
.Ly:
	addi	a0, a0, 8
	.size	f, .-f
