/* kernel33.c --- 簡易 OS のカーネル (Stage 20 の世代)
 *
 * kernel32 の写しに **fd の複製** を入れたものである
 * (docs/stage020-cxx.md 2 章)。
 *
 * ---- 何を直したか ----
 *
 * kernel32 は「開いたファイルの記述」を fd 0〜2 だけに持ち，fd 3 以上は
 * 項目番号と位置を fd ごとに持っていた。fd を複製して位置を共有する形を
 * 表せないので，dup と dup2 が無かった。GCC の collect2 は，リンカの出力を
 * ファイルで受けるために fd 1 と 2 を付け替えて子を起動する。
 *
 * kernel33 は fd をすべて記述の番号 (fdd) で持ち，記述に参照の数 (odref) を
 * 付ける。端末も項目番号 -1 の記述である。足した syscall は Linux と同じ
 * 番号と意味を持つ。
 *
 *   dup  (23)  いちばん小さい空きの fd に，同じ記述を結ぶ
 *   dup3 (24)  指した fd に結ぶ。開いていれば先に閉じる。同じ fd どうしは
 *              EINVAL。flags は見ない (exec が無いので CLOEXEC に意味が無い)
 *
 * あわせて fd 0〜2 も close・lseek・fstat ができるようになった。kernel32
 * では EBADF だった。open と dup は，閉じた fd 0〜2 も空きとして使う。
 * 端末への lseek は ESPIPE，fstat は EBADF である。子は fd 0〜2 だけを継ぐ。
 *
 * 以下は kernel32 の説明である。
 *
 * ---- kernel32 ----
 *
 * kernel31 の写しに **標準入出力の位置の共有** と，spawn の **追記と
 * 複製** を入れたものである (docs/stage019-linux.md 11.5)。
 *
 * ---- 何を直したか ----
 *
 * kernel31 までは fd 0〜2 の結び先と位置をプロセスごとに持ち，spawn は
 * 親の値を子へ写し，子が終わると親の値を spawn の前へ戻していた。子が
 * 継いだ出力へ書いても**親の位置は進まない**ので，親が後で書くと子の
 * 書いた分を上書きした。Unix では親子が「開いたファイルの記述」を共有し，
 * 位置も共有する。
 *
 * kernel32 は fd 0〜2 を**記述の表** (odent・odpos) の番号で持つ。spawn で
 * 引き継いだ fd は親と同じ記述を指すので，子が書けば親の位置も進む。
 * つなぎ替えた fd には新しい記述を積み，子が終わると積んだ分を下ろす
 * (spawn の入れ子と同じ順で積んで下ろすので，参照の数を数えなくてよい)。
 * fd 2 は spawn (500) と，err が 0 の spawn2・spawn3 でも親から継ぐ
 * (kernel31 は端末に戻していた)。
 *
 *   spawn4 (506)  spawn3 の記録 {path, argv, in, out, err, envp} に flags を
 *                 足した 7 語を受ける。flags は次の和である
 *                   1  out を追記で開く。切り詰めず，書くたびに終わりへ
 *                      足す (O_APPEND と同じ。sh の >>)
 *                   2  err を同じく追記で開く (2>>)
 *                   4  err が 0 のとき，子の fd 2 を親の fd 1 と同じ記述に
 *                      する (継いだ標準出力への 2>&1)
 *                   8  out が 0 のとき，子の fd 1 を親の fd 2 と同じ記述に
 *                      する (継いだ標準エラーへの >&2)
 *                 名前で結ぶ 2>&1 は，シェルが同じ名前を out と err の両方に
 *                 追記で渡せば足りる (書くたびに終わりへ足すので混ざらない)
 *   getpid (172)  走っているプロセスの番号を返す。最初のプロセスが 1 で，
 *                 spawn のたびに 1 ずつ増やした番号を子に付ける (Linux と
 *                 同じ番号の syscall。番号を使い回さない)
 *   rename (507)  a0 の経路の項目を a1 の経路へ移す。第 19 世代の S5 で
 *                 足した (docs/stage019-linux.md 12.1)。RV32 の Linux に
 *                 あるのは 5 引数の renameat2 (276) だけで，前置部の汎用の
 *                 スタブは 3 引数までしか渡さないので，spawn と同じく独自の
 *                 番号にした
 *
 * spawn の入れ子は 32 段まで (MAXDEP。第 19 世代の S5 で 8 から 16，32 へ
 * 広げた。docs/stage019-linux.md 12.10・12.12)。Kbuild は make → sh → make
 * → sh → 台本 → コンパイラの包み → ncc → npp1 と 9 段を超えて入れ子にし，
 * 深いディレクトリ (drivers/video/fbdev/omap2/omapfb/displays) では make と
 * sh が 7 段ずつ重なって 16 段を超える。深さごとの表 (pidof・sbase・時間) と
 * 記述の表 (NOD = 3 * MAXDEP) も合わせて広げた。
 *
 * 以下は kernel31 の説明である。
 *
 * ---- kernel31 ----
 *
 * kernel30 の写しに **環境変数** を入れたものである
 * (docs/stage019-linux.md 10.5)。
 *
 * ---- 何を足したか ----
 *
 * 子のスタックを Linux と同じ [argc][argv...][0][envp...][0] にした。
 * 前置部は argc と argv しか読まないので，既存のプログラムはそのまま動く。
 *
 *   spawn3  (504)  spawn2 の記録 {path, argv, in, out, err} に envp を
 *                  足した 6 語を受ける。envp が 0 なら引き継ぐ
 *   getenvp (505)  走っているプロセスが受け取った envp の番地を返す
 *                  (libc27 の environ の初期値)
 *
 * spawn (500) と spawn2 (501) の子は，呼んだプロセスが受け取った環境を
 * そのまま受け取る (Unix で environ を変えずに exec した時と同じ)。
 * libc26 で組んだ sh2 も，mk21 から受けた環境を自分の子へ渡す。
 *
 * 環境の文字列は引数と同じ器 (NARGS バイト，NARGV 語) に写す。引数と
 * 環境の語数の和が NARGV を，文字列の全長が NARGS を超えたら E2BIG で
 * 落とす。最初のプロセス (boot) の環境は空である。
 *
 * 以下は kernel30 の説明である。
 *
 * ---- kernel30 ----
 *
 * kernel29 の写しに **spawn の引数の上限の拡大** を入れたものである
 * (docs/stage019-linux.md 9 章)。syscall も配置も変えていない。
 *
 * ---- なぜ広げたか ----
 *
 * Linux 5.4 の Kbuild がドライバ ncc (gcc) に渡す命令行は最大 87 語・
 * 2.2 KB ある (rv32-stone の全単位の .cmd から数えた)。kernel29 は
 * 64 語・4096 バイトまでしか写さず，65 語目で E2BIG を返す。上限を
 *
 *   NARGV   64   -> 1024 語
 *   NARGS   4096 -> 32768 バイト
 *
 * とした。ar や ld に多くの .o を並べる命令 (S3 以降で mk が直接起動する)
 * にも余裕を持たせる。引数はユーザスタックの上端 (USP) の下に写すので，
 * フレームスタック 16 MiB のうち 36 KiB を占める。
 *
 * 以下は kernel29 の説明である。
 *
 * ---- kernel29 ----
 *
 * kernel28 の写しに **RAM 2 GiB の配置** を入れたものである
 * (docs/stage017-gcc.md 8.15)。syscall は 1 つも変えていない。
 *
 * ---- なぜ広げたか ----
 *
 * GCC の cc1 を stone の OS の上で走らせ，gcc/ の全単位を host の cc1 と
 * 突き合わせると，gcc/insn-recog の -O2 だけが記憶域を使い果たした
 * (`out of memory allocating 3709048 bytes after a total of 115527232
 * bytes`)。ユーザ領域 256 MiB のうち cc1 のイメージが 142 MB を占め，
 * ヒープは約 115 MB しか残らない。host の cc1 はこの単位で 373 MB を使う。
 *
 * ---- 配置 ----
 *
 * QEMU を -m 2G で起こし，RAM を 0x8000_0000〜0xffff_ffff とする。
 * M モードの RV32 が引ける番地は 32 bit なので，これが上限である。
 * **0x8600_0000 より下は 1 バイトも動かしていない** (ld16 の前置部に
 * 焼き込まれている。kernel19 / kernel25 と同じ制約)。
 *
 *   UBRKMAX  0x9600_0000 -> 0xc600_0000   ヒープの上限 (256 MiB -> 1 GiB)
 *   USP      0x9700_0000 -> 0xc700_0000   フレームスタックの上端 (16 MiB は同じ)
 *   SAVEA    0x9700_0000 -> 0xc700_0000   spawn の退避領域
 *   SAVETOP  0xa000_0000 -> 0xe000_0000   同上限 (144 MiB -> 400 MiB)
 *   SFSA     0xa000_0000 -> 0xe000_0000   sfs イメージ (窓は 512 MiB のまま)
 *   SFSTOP   0xc000_0000 -> (廃止)        上端は 2^32 で，32 bit に入らない
 *
 * 窓の大きさは SFSSZ (0x2000_0000) で持つ。上端の番地を定数にすると
 * 0 に回り込むので，起動時の大きさの検査は SFSSZ と比べる。
 *
 * ---- 回り込みを直した検査 ----
 *
 * sys_spawn の退避領域の検査は `savecur + 304 + imgsz + stksz > SAVETOP`
 * だった。kernel28 までは左辺が最大でも 0x9700_0000 + 256 MiB で 2^32 に
 * 届かなかったが，ユーザ領域が 1 GiB になると 0xc700_0000 + 0x4000_0000
 * が 32 bit を回り込み，**足りないのに通る**。引き算の向きに直した
 * (`imgsz + stksz + 304 > SAVETOP - savecur`。左辺は 1 GiB 余りで回り込まない)。
 *
 * ---- 以下は kernel28 の註である ----
 *
 * kernel27 の写しに **fstat2 (503)** を 1 本足したものである
 * (docs/stage017-gcc.md 8.15)。既存の呼出しは 1 つも変えていない。
 *
 * ---- 記述子で stat する ----
 *
 * statat2 (502) は経路で表の項目を引く。fstat2 は記述子が指す項目
 * (fdd) を引き，statat2 と同じ 5 語を out へ書く。
 *
 * **開いたまま消したファイルも答えられる。** unlinkat は開いている項目の
 * 名前と親だけを消し，実体を残す (F_DEL)。経路からは引けなくなるが，
 * 記述子からは今までどおり読み書きでき，fstat2 も同じ項目を引く。
 * libc26 の第 1 版は open が控えた経路を stat していたので，消した後は
 * ENOENT になっていた (自動レビューの指摘)。
 *
 * 0 / 1 / 2 (端末) は表の項目を持たないので EBADF である。
 *
 * ---- 以下は kernel27 の註である ----
 *
 * kernel26 の写しに **times (153)** を 1 本足したものである
 * (docs/stage017-gcc.md 8.9)。既存の呼出しは 1 つも変えていない。
 *
 * ---- 何を数えるか ----
 *
 * プロセスごとに 4 つの時間を持つ。Linux の struct tms と同じ意味である。
 *
 *   utime   U モードで走っていた時間
 *   stime   そのプロセスの syscall を処理していた時間
 *   cutime  終了した子の utime + cutime の合計
 *   cstime  終了した子の stime + cstime の合計
 *
 * **CPU は 1 つで，走るプロセスは常に最も深い 1 つである** (spawn は
 * 親を退避して子を走らせ，子が終わるまで親は動かない)。したがって
 * トラップの出入りで goldfish RTC を読み，差をその時点の深さへ足せば
 * 各プロセスの時間になる。
 *
 *   トラップに入った時刻 - 前回トラップを出た時刻   -> utime
 *   トラップを出る時刻 - トラップに入った時刻       -> stime
 *
 * 数えないものが 1 つある。**タイマ割込みを使っていない**ので，
 * syscall を 1 度も呼ばずに走り続けるプロセスの utime は次の
 * トラップまで足されない。足されるのが遅れるだけで，失われはしない
 * (差は前回の時刻から取るので)。
 *
 * ---- 単位 ----
 *
 * 内部ではナノ秒を u32 2 語で持ち，times を呼ばれたときだけ tick
 * (1 tick = 10 ms。_SC_CLK_TCK = 100) へ割る。**割るのは 1 か所だけ**で，
 * 足し算の側に端数の丸めを持ち込まない。100 は Linux の USER_HZ と
 * 同じ値である。
 *
 * times の戻り値は起動してからの tick 数である。POSIX は「過去の
 * ある時点から」としか言っておらず，差だけに意味がある。
 *
 * ---- 経路の上限を定義どおりにした ----
 *
 * PATHMAX は「終端を除いて 255」と定義し，器も PATHMAX + 1 バイト
 * 取っていたが，写す側 (cpystr) に渡す容量が PATHMAX だった。
 * cpystr は容量の中に NUL が見つからなければ失敗するので，**実際に
 * 通るのは 254 バイトまで**で，定義より 1 バイト短かった。第 27 世代で
 * 容量を器の大きさ (PATHMAX + 1) に揃え，255 バイト + NUL を通す。
 *
 * これで libc25 の PATH_MAX (NUL を含む) が 256 になり，POSIX の最小値
 * _POSIX_PATH_MAX (256) を満たす。254 バイトまでの経路の扱いは
 * kernel26 と変わらない。
 *
 * ---- 以下は kernel26 から引き継いだ註である ----
 *
 * kernel25 の写しに **statat2 (502)** を 1 本足しただけのものである
 * (docs/stage017-gcc.md 8.5)。sfs も配置も経路の長さも kernel25 と
 * 同じで，既存の呼出しは 1 つも変えていない。
 *
 * ---- なぜ 79 を広げずに 1 本足したか ----
 *
 * `statat` (79) は out へ u32 4 語を書くと**約束している**。語を
 * 5 つに増やすと，4 語のバッファを渡している既存の実行形式で隣が上書きされる
 * —— 通ったうえで壊れる類で，libc23 で組んだ成果物がすべてこれに
 * あたる。**約束は変えない。新しい約束は新しい番号で配る。**
 *
 * 足したのは `st_ino` に使う値である。sfs の表の項目番号がそのまま
 * 「同じファイルか」の判定に使える —— `libiberty/fdmatch` と
 * `libiberty/getpwd` が `(st_dev, st_ino)` の組で見る。
 *
 * ---- 以下は kernel25 から引き継いだ註である ----
 *
 * kernel24 の写しに**sfs4 と新しい配置と広い経路**を入れたものである
 * (docs/stage017-gcc.md 7 章)。変えたのは #define と，起動時に読む
 * magic と，イメージの大きさの検査だけである。
 *
 *   sfs4      表項目が 72 -> 128 バイトになり，名前の枠が 48 -> 104
 *             バイト (終端を除いて 103) に広がった。名前より後ろの
 *             6 語の並びは sfs3 と同じで，頭の 32 バイトも同じ
 *   SFSA      0x8400_0000 -> 0xa000_0000。ウィンドウが 32 MiB -> 512 MiB
 *   PATHMAX   経路を受ける器が 63 -> 255 バイト (statat / spawn)
 *
 * **名前を広げただけでは足りない。** 名前 1 段が 103 バイト持てても，
 * 経路を受ける器が 63 バイトなら，92 バイトの名前は根に置いても
 * stat できない。GCC 4.7.4 の木は最長の経路が 131 バイト・深さ 12
 * なので，そこに余りを足して 255 にした。
 *
 * **なぜ広げたか。** GCC 4.7.4 の配布木を測ると，名前の最長が 92
 * バイト，47 バイトを超えるものが 248 個あり，最小のイメージが
 * 473,459,336 バイト要る (tests/stage017/expected/gcc47-tree.txt)。
 * sfs3 と kernel24 では名前も容量も届かない。
 *
 * **なぜ退避領域より上へ移したか。** 0x8600_0000 より下は 1 バイトも
 * 動かせない。トラップフレーム (0x8370_0000)・カーネルスタック
 * (0x8380_0000)・ユーザイメージのロード先 (0x8600_0000) は ld16 の前置部に
 * 機械語として焼き込まれているからである (kernel19 と同じ制約)。
 * 上へ伸ばすしかなく，SAVETOP (0xa000_0000) の先が唯一の空きである。
 * RAM を 512 MiB から 1 GiB へ広げ，0xa000_0000〜0xc000_0000 を
 * sfs に当てた。
 *
 *   SFSA    0x8400_0000 -> 0xa000_0000   sfs イメージ
 *   SFSTOP  (新)           0xc000_0000   その上端 = RAM の終わり
 *
 * **0x8400_0000〜0x8600_0000 の 32 MiB が空いた。** 0x8100_0000〜
 * 0x8370_0000 と合わせ，当面は使わない。
 *
 * **イメージがウィンドウに入らなければ起動しない。** 頭の大きさの欄を見て，
 * ウィンドウを超えるなら 'S' を出して止まる。黙って載せると，はみ出した先は
 * 何も無い番地なので，書いた中身が消える。
 *
 * kernel24 (第 4 部の 1) は時刻を入れた世代である。以下はそれ以前
 * からの引き継ぎ。
 *
 *   sfs3          表項目が 64 -> 72 バイトになり，末尾に更新時刻
 *                 (epoch からのナノ秒) を u32 2 本で持つ
 *   goldfish RTC  0x101000 を読んで今の時刻を得る
 *   statat (79)   長さ・更新時刻・種別を返す
 *
 * **秒に直さずナノ秒のまま持つ。** 秒にするには 64 bit の除算が要り，
 * 我々の C は 32 bit である。比較は上位語 -> 下位語の 2 段で済むので，
 * make が要るぶんにはこれで足りる (11.2)。
 *
 * **TIME_LOW を読むと TIME_HIGH が固定される** 仕様なので，必ず
 * 下位から読む。逆に読むと桁上がりの瞬間に 1 秒ずれた値が出る。
 *
 * 立てる場所は 2 つだけである (11.4)。
 *
 *   sfsmk     作ったとき
 *   sfswrite  書いたとき。**0 バイトの書込みでも更新する**
 *             (`> file` で切り詰めるのも変更である)
 *
 * 読み出しでは触らない (atime は持たない)。
 *
 * kernel23 (第 2 部) は引数の数と長さを広げた世代である。以下はそれ
 * 以前からの引き継ぎ。
 *
 * kernel22 の写しに**引数の数と長さの拡張**を入れたものである
 * (docs/stage017-cc.md 8 章)。
 *
 *   引数の数    8 -> 64
 *   引数の全長  511 -> 4095 バイト
 *
 * これが要るのは書庫を作るからである。`ar rcs libc.a` に libc の 8 つ
 * のメンバを並べると語数は 11 になる。kernel22 は
 *
 *     while (kargc < 8) { ... }
 *
 * と書いていて，**溢れたぶんを黙って捨てていた**。ar は受け取った
 * 8 語だけを見てメンバ 5 個の書庫を作り，0 を返して終わる。呼んだ側からは
 * 成功に見えるのに中身が足りない。我々の台帳でいう bad である
 * (docs/stage016-os.md 9.4)。数を増やすだけでは同じ罠が先へ動く
 * だけなので，**溢れたら E2BIG で落とす**ことを併せて入れる。
 *
 * kernel22 (Stage 16 第 4 部の 3) は kernel21 の写しに**空装置
 * /dev/null** を入れた世代である。以下はそれ以前からの引き継ぎ。
 *
 * kernel21 (第 4 部の 2) の写しに**空装置 /dev/null** を入れたもので
 * ある (docs/stage016-os.md 11.5)。
 *
 *   /dev/null   読めば必ず 0 バイト，書けば必ず全部受け取って捨てる
 *
 * これが要るのは configure が
 *   $cc $OPT1 $OPT2 -o a.out -c -xc - < /dev/null > cc_msg.txt 2>&1
 * と書くからである。**空装置から読む**ので，「開けないから捨てる」
 * では済まない。開けなければ spawn が ENOENT で落ちる。
 *
 * 空のふつうのファイルを 1 つ置くのでは駄目である。読む側は確かに
 * 0 バイトを得るが，**書くと中身が溜まる**。溜まった後に読めば以前
 * 書いたものが返る。動くように見えて意味が違う，我々が何度も遭遇した
 * 型の誤りになる。そこで項目に印 (F_NULL) を付け，sfsread と
 * sfswrite の 2 箇所でだけ振り分ける。/dev と /dev/null は起動時に
 * 無ければ作る。イメージの側に用意を求めない。
 *
 * kernel21 (第 4 部の 2) は標準エラーのつなぎ替えを入れた世代である。
 * 以下はそれ以前からの引き継ぎ。
 *
 * kernel20 (第 4 部の 1) の写しに**標準エラーのつなぎ替え**を入れた
 * ものである (docs/stage016-os.md 10.5)。
 *
 *   spawn2 (501)  spawn (500) と同じだが，記録が 5 語で err を持つ
 *
 * 500 番はそのまま残す。記録の長さが違うので**番号を分けないと，古い
 * 呼び手が積んだ 4 語の記録の後ろを読んでしまう**。
 *
 * これが要るのは sh2 が 2>&1 を実装できないからである。configure は
 *   diff $TMPH config.h >/dev/null 2>&1
 * のように標準エラーを捨てる/集める書き方をしており，つなぎ替えが
 * 無いと端末へ漏れる。
 *
 * kernel20 (第 4 部の 1) はファイルの削除を入れた世代である。以下は
 * それ以前からの引き継ぎ。
 *
 * kernel19 (第 3 部) の写しに**ファイルの削除**を入れたものである
 * (docs/stage016-os.md 9.4)。
 *
 *   unlinkat (35)  項目を未使用に戻す。データの空き領域は詰めない
 *
 * 詰めないのは，詰めると全項目の dataoff を書き換えることになり，
 * **開いている fd が指す位置がずれる**からである。代償は「作っては
 * 消すを繰り返すとイメージを使い切る」ことだが，それは ENOSPC で
 * はっきり失敗するので bad ではない。
 *
 * 削除はディレクトリには適用されない (中身が残るため)。空のディレクトリは
 * 第 19 世代の S4 で unlinkat の AT_REMOVEDIR として足した (rmdirent)。
 *
 * 第 4 部はシェルにパイプを入れるのが本題で，そのパイプは一時ファイルで
 * 中継する。**削除が無いと一時ファイルが溜まる一方になる**ので，
 * これが基盤になる。
 *
 * kernel19 (第 3 部) は記憶域を 14 MB から 256 MB へ広げた世代である。
 * 以下はそれ以前からの引き継ぎ。
 *
 * kernel18 (第 2 部) の写しに**記憶域の拡張**を入れたものである
 * (docs/stage016-os.md 8 章)。変えたのは配置の #define 4 つだけで，
 * コードは 1 行も違わない。
 *
 *   UBRKMAX  0x86e0_0000 -> 0x9600_0000   ヒープの上限 (14 MB -> 256 MB)
 *   USP      0x8700_0000 -> 0x9700_0000   フレームスタックの上端
 *   SAVEA    0x8100_0000 -> 0x9700_0000   spawn の退避領域
 *   SAVETOP  0x8370_0000 -> 0xa000_0000   同上限
 *
 * **0x8600_0000 より下は 1 バイトも動かしていない。** トラップフレーム
 * (0x8370_0000)・カーネルスタック (0x8380_0000)・ユーザイメージのロード先
 * (0x8600_0000) は ld16 の前置部に機械語として焼き込まれており，動かす
 * とリンカの世代が要るからである (8.2)。広げるのは上だけにした。
 *
 * 退避領域 (144 MB) がヒープ (256 MB) より小さいのは意図した釣り合い
 * である (8.4)。足りなければ sys_spawn が ENOMEM を返す。
 *
 * 0x8100_0000〜0x8370_0000 は退避領域を移した跡が空いている。当面は
 * 使わない (sfs2 を 32 MB より大きくしたくなったときの行き先)。
 *
 * kernel18 (第 2 部) はディレクトリの操作を入れた世代である。以下は
 * それ以前からの引き継ぎ。
 *
 * kernel17 (第 1 部) の写しに**ディレクトリの操作**を入れたものである
 * (docs/stage016-os.md 7 章)。
 *
 *   作業ディレクトリ  cwd を 1 つ持つ。walk は先頭が / ならルートから，
 *                     そうでなければ cwd から辿る。. は動かず，.. は
 *                     親へ上がる (ルートの親はルート自身)
 *   getdents64 (61)   ディレクトリの項目を Linux と同じ形で返す。
 *                     ディレクトリの記述では odpos が「次に見る表の索引」
 *                     の意味になるので，read / write は EISDIR で拒む
 *   mkdirat (34)      ディレクトリを作る (RV32 に mkdir は無い)
 *   chdir (49) / getcwd (17)
 *
 * cwd は spawn の退避レコードにも入れた。子は親の cwd を引き継いで
 * 始まり，子が chdir しても親は動かない (Unix と同じ)。
 *
 * kernel17 (第 1 部) は sfs2 の経路解決を入れた世代である。以下は
 * それ以前からの引き継ぎ。
 *
 * stage013/kernel.c を出発点に，2 つの不足を解消したものである
 * (docs/stage014-external.md 13 章)。機能は足していない。
 *
 *   sfs の上書き  既存ファイルを元の割付けより長く書き直しても隣接
 *                 ファイルを壊さない。割付けに収まらない書込みは末尾へ
 *                 引っ越してから行い，カーソルは決して巻き戻らない
 *                 (kernel13 は隣を上書きし，カーソルも巻き戻した)
 *   ELF の検査    セグメントのロード先がユーザ領域に収まることを確かめて
 *                 から複写する。壊れた ELF でカーネル・退避領域を
 *                 上書きできない。spawn の資源検査も出力ファイルの
 *                 切詰めより前へ移した
 *
 * kernel13 から引き継ぐもの: spawn (500) による逐次実行と親のイメージの退避，
 * fd 0 / fd 1 のつなぎ替え，fd 0 の read の待ち合わせ。
 *
 * kernel16 (第 6 部): **PT_LOAD をすべて載せる**。kernel15 までは
 * プログラムヘッダの 1 本目だけを見ていた。tcc が生成する実行形式は
 * R / RX / RW の 3 本に分かれるので，1 本目だけでは走らない
 * (docs/stage015-tcc.md 12.11)。
 *
 * それ以外の設計は stage012 のまま: M モードで走り，共有領域の sfs から
 * ELF 実行形式を読み，U モードのユーザプロセスとして走らせる。syscall は
 * RV32 Linux 互換の番号で受け，独自の拡張 (spawn) だけを 500 番台に置く。
 *
 * C では書けないもの (mtvec 設定・レジスタ退避・mret・PMP) はすべて
 * リンカの 'K' 前置部が機械語で持つ。本ファイルは普通の C89 である。
 *
 * 前置部から呼ばれる関数:
 *   main()   起動直後。ユーザプロセスを仕立てて urun へ渡す
 *   ktrap()  trap 入口から。トラップフレームを見て syscall を処理する
 */

/* 前置部が提供する (getc は UART をブロックして待つ 1 バイト読み) */
int putc(int c);
int getc(void);
int exit(int code);
int urun(void);

/* メモリ配置 (docs/stage012-os.md 4.3 / 5.5, docs/stage013-tools.md 3.2) */
#define TFA     0x83700000      /* トラップフレーム */
#define SAVEA   0xc7000000      /* spawn の退避領域 (ここから上へ積む) */
#define SAVETOP 0xe0000000      /* 退避領域の上限 (= sfs の窓の始まり) */
#define SFSA    0xe0000000      /* 共有領域 (sfs イメージ) */
#define SFSSZ   0x20000000      /* その大きさ。上端は 2^32 = RAM の終わり */

/* 経路の上限 (終端を除く)。**名前の上限より深い理由がある。**
 * 名前 1 段が 103 バイト持てても，経路を受ける器が 63 バイトしか
 * 無ければ，その名前は stat も spawn もできない。GCC 4.7.4 の木は
 * 最長の経路が 131 バイト・深さ 12 なので，そこに余りを足して 255 と
 * した (器は 256 バイト。カーネルスタックは 0x8380_0000 にある) */
#define PATHMAX 255
#define UBASE   0x86000000      /* ユーザイメージのロード位置 */
#define USP     0xc7000000      /* ユーザのフレームスタック上端 */
#define UBRKMAX 0xc6000000      /* brk の上限 */
#define UARTA   0x10000000      /* UART */
/* goldfish-rtc (QEMU virt の device tree に rtc@101000 として居る)。
 * +0 が epoch からのナノ秒の下位 32 bit，+4 が上位 32 bit */
#define RTCA    0x00101000
#define RTC_LO  0
#define RTC_HI  4

/* sfs4 の表 (docs/stage017-gcc.md 7 章)。sfs3 との違いは**名前の枠が
 * 48 -> 104 バイトに広がり，項目が 72 -> 128 バイトになった**ことだけ
 * である。128 は 2 の冪なので，索引から位置を出す算術が軽くなる。
 * 以下は sfs3 からの引き継ぎ。
 *
 * sfs3 の表 (docs/stage017-cc.md 11.3)。sfs2 との違いは**項目が
 * 64 -> 72 バイトになり，末尾に更新時刻が付いた**ことだけである。
 * 以下は sfs2 からの引き継ぎ。
 *
 * sfs2 の表 (docs/stage016-os.md 6.3)。sfs1 との違いは
 * **名前が 52 -> 48 に縮み，空いた 4 バイトが親の索引になった**こと。
 * 項目は 64 バイトのままなので算術は変わらない */
#define ENTSZ   128
#define E_NAME  0
#define NAMEMAX 103
#define E_PAR   104
#define E_OFF   108
#define E_LEN   112
#define E_FLAG  116
#define F_USED  1
#define F_DIR   2
/* 消されたが，まだ開いている fd が指している項目 (第 4 部の 1)。
 * F_USED は立てたままにするので sfsmk が再利用しない。名前と親は
 * 消してあるので経路からは引けない。最後の fd が閉じたとき解放する */
#define F_DEL   4
/* 空装置 (第 4 部の 3)。読めば 0 バイト，書けば捨てる。表の上では
 * ふつうの項目と同じに見えるので，ls も cd も getdents64 も何も
 * 知らなくてよい。振り分けるのは sfsread と sfswrite の 2 箇所だけ */
#define F_NULL  8

/* 更新時刻 (epoch からのナノ秒)。**秒に直さない** (11.2) */
#define E_MTLO  120
#define E_MTHI  124

/* syscall 番号。Linux 互換 (stage012-os.md 5.4) と独自の拡張
 * (500 番台。stage013-tools.md 3.2) */
#define SYS_OPENAT 56
#define SYS_CLOSE  57
#define SYS_DUP    23             /* kernel33 */
#define SYS_DUP3   24
#define SYS_READ   63
#define SYS_WRITE  64
#define SYS_EXIT   93
#define SYS_LSEEK  62
#define SYS_BRK    214
#define SYS_SPAWN  500
#define SYS_SPAWN2 501
/* 第 2 部で足したディレクトリ操作 (docs/stage016-os.md 7.2) */
#define SYS_GETCWD    17
#define SYS_MKDIRAT   34
#define SYS_UNLINKAT  35
#define SYS_CHDIR     49
#define SYS_GETDENTS  61
/* 第 4 部の 1 で足した。長さ・更新時刻・種別だけを返す。
 * **持っていない欄 (許可・所有者) は返さない** (11.5) */
#define SYS_STATAT    79
/* 第 26 世代で足した。statat の 4 語に**表の項目番号**を 1 語足した
 * 形を返す。79 の約束は変えていない (ファイル頭の註) */
#define SYS_STATAT2   502
#define SYS_FSTAT2    503
/* kernel31 で足した。spawn3 は spawn2 の記録に envp を 1 語足した 6 語を
 * 受ける。getenvp は走っているプロセスが受け取った envp の番地を返す */
#define SYS_SPAWN3    504
#define SYS_GETENVP   505
/* kernel32 で足した。spawn4 は spawn3 の記録に flags を 1 語足した 7 語を
 * 受ける。getpid は Linux と同じ番号である */
#define SYS_SPAWN4    506
#define SYS_GETPID    172
/* 第 19 世代の S5 で足した。名前の付け替え (sys_rename) */
#define SYS_RENAME    507
#define SP_OAPP  1                      /* out を追記で開く */
#define SP_EAPP  2                      /* err を追記で開く */
#define SP_E1    4                      /* err が 0 なら fd 2 を親の fd 1 に */
#define SP_O2    8                      /* out が 0 なら fd 1 を親の fd 2 に */
/* 第 27 世代で足した。Linux と同じ番号・同じ形 (struct tms の 4 語を
 * 書き，起動からの tick を返す) */
#define SYS_TIMES     153

/* 1 tick のナノ秒数 (100 Hz) */
#define TICKNS  10000000

/* getdents64 の 1 件の形 (Linux と同じ)。64 bit の欄は 32 bit の語
 * 2 本として書く。カーネルは 32 bit なので上位は常に 0 である */
#define D_INO    0              /* u64 */
#define D_OFF    8              /* s64 */
#define D_RECLEN 16             /* u16 */
#define D_TYPE   18             /* u8 */
#define D_NAME   19
#define DT_DIR   4
#define DT_REG   8

/* errno (負値で返す) */
#define ENOENT   2
#define E2BIG    7
#define ENOEXEC  8
#define EBADF    9
#define ENOMEM   12
#define EEXIST   17
#define EBUSY    16
#define ENOTDIR  20
#define EISDIR   21
#define EINVAL   22
#define EMFILE 24
#define ESPIPE 29
#define ENOSPC   28
#define ERANGE   34
#define ENOSYS   38
#define ENOTEMPTY 39
#define ENAMETOOLONG 36

/* unlinkat の flags (Linux と同じ値) */
#define AT_REMOVEDIR 0x200

#define NFD 16
#define MAXDEP 32

int tblo;                       /* 表の先頭 (sfs 内オフセット) */
int tbln;                       /* 表の件数 */
/* 作業ディレクトリ (表の項目番号。0 = ルート)。プロセスは一度に 1 つ
 * しか走らないので，カーネルが 1 つ持てば足りる (7.3) */
int cwd;
int fdd[16];                    /* fd -> 記述の番号 (-1 = 未使用)。NFD 個 */

unsigned ubrk;                  /* ユーザの break */

/* 開いたファイルの記述 (kernel33)。複製した fd と，親から継いだ fd 0〜2 は同じ
 * 記述を指し，位置を共有する。odent は sfs の項目番号で，-1 は端末である。
 * ディレクトリの odpos は「次に見る表の索引」になる (getdents64)。
 * odref は指している fd の数 (親が退避しているものも数える)。0 なら空き。
 * NOD は MAXDEP * NFD で，尽きることは無い */
#define NOD 512
int odent[512];
int odpos[512];
int odapp[512];                 /* 1 なら書くたびに終わりへ足す (追記) */
int odref[512];
/* プロセスの番号 (kernel32)。pidof[d] は深さ d のプロセスの番号，
 * pidlast は最後に付けた番号 */
int pidof[33];                   /* MAXDEP + 1 段 */
int pidlast;

/* spawn の入れ子。sbase[d] は深さ d の親の退避レコードの先頭 */
int depth;
unsigned savecur;
unsigned sbase[32];              /* MAXDEP 段 */

/* 深さごとの時間 (ナノ秒。下位語 / 上位語)。深さは 0〜MAXDEP の 33 段。
 * 退避レコードに入れないのは，**子が走っている間も親の欄は動かない**
 * から (親の欄に足すのは子が終わったときだけ) */
unsigned tul[33];                /* utime */
unsigned tuh[33];
unsigned tsl[33];                /* stime */
unsigned tsh[33];
unsigned tcul[33];               /* cutime */
unsigned tcuh[33];
unsigned tcsl[33];               /* cstime */
unsigned tcsh[33];
unsigned tlastl;                /* 最後にトラップを出た時刻 */
unsigned tlasth;
unsigned tbootl;                /* 起動した時刻 (times の戻り値の起点) */
unsigned tbooth;

/* spawn / boot の引数の写し。親のイメージは子の配置で消えるので，文字列は
 * 先にカーネル側へ写す (docs/stage013-tools.md 3.2) */
#define NARGV   1024            /* 引数の数の上限 (kernel29 は 64) */
#define NARGS   32768           /* 引数文字列の全長 (kernel29 は 4096) */
char kargs[NARGS];              /* 引数文字列の連結 (NUL 区切り) */
int kargo[NARGV];               /* kargs 内の各引数の開始位置 */
int kargc;
/* 環境の写し (kernel31)。文字列は引数の後ろに続けて kargs に置き，
 * 開始位置は kargo[kargc] から kenvc 個を使う。引数と環境の語数の和が
 * NARGV を超えたら E2BIG にする */
int kenvc;

/* 初期スタックの先頭 (argc の位置)。setupstack が置く場所は固定である */
#define SP0     (USP - NARGS - (16 + NARGV * 4))

/* 絶対アドレスの 32 bit 読み書き。アドレスは 0x8000_0000 以上なので
 * unsigned で扱う (int だと負数になり比較を誤る) */
unsigned ld4(unsigned a) { return *(unsigned *)a; }
/* 16 bit 読み。ELF の e_phnum / e_phentsize に要る。境界が保証されない
 * ので 1 バイトずつ組む */
unsigned ld2(unsigned a) {
  return (*(char *)a & 255) | ((*(char *)(a + 1) & 255) << 8);
}
int st4(unsigned a, unsigned v) { *(unsigned *)a = v; return 0; }

/* 語単位の複写。n は 4 の倍数 */
int wcopy(unsigned d, unsigned s, unsigned n) {
  unsigned k;
  for (k = 0; k < n; k = k + 4) *(unsigned *)(d + k) = *(unsigned *)(s + k);
  return 0;
}

/* 第 4 部の 1 で足したもの。sys_close が定義より前で呼ぶので宣言しておく */
int inuse(int i);
int freeent(int i);

/* 表の項目 i の絶対アドレス */
unsigned ent(int i) { return SFSA + tblo + i * ENTSZ; }

/* 今の時刻 (epoch からのナノ秒) を lo / hi へ。
 *
 * **必ず下位から読む。** goldfish は TIME_LOW を読んだ瞬間の上位語を
 * 固定して TIME_HIGH に見せる。逆に読むと桁上がりの瞬間に 1 秒ずれる */
void rtcnow(unsigned *lo, unsigned *hi) {
  *lo = *(volatile unsigned *)(RTCA + RTC_LO);
  *hi = *(volatile unsigned *)(RTCA + RTC_HI);
}

/* ---- 時間の計上 (第 27 世代) ----
 *
 * ナノ秒は u32 2 語で持つ。我々の C は 32 bit なので，桁上がりと
 * 桁借りは下位語の比較で出す */

/* (*l, *h) += (bl, bh) */
void add64(unsigned *l, unsigned *h, unsigned bl, unsigned bh) {
  unsigned s;
  s = *l + bl;
  *h = *h + bh + (s < bl);      /* 下位語が回り込んだら桁上がり */
  *l = s;
}

/* (*dl, *dh) = (al, ah) - (bl, bh) */
void sub64(unsigned al, unsigned ah, unsigned bl, unsigned bh,
           unsigned *dl, unsigned *dh) {
  *dl = al - bl;
  *dh = ah - bh - (al < bl);    /* 下位語で借りたら上位語から 1 */
}

/* ナノ秒 (l, h) を tick に直す。**割り算はここ 1 か所だけ**である。
 *
 * 64 bit を 32 bit の定数で割る筆算を 1 bit ずつ行う。余りは常に
 * TICKNS 未満 (< 2^24) なので，1 bit 左へずらしても溢れない。商は
 * 32 bit に収まる前提である (2^32 tick は 497 日) */
unsigned ticks(unsigned l, unsigned h) {
  unsigned q;
  unsigned r;
  unsigned b;
  int i;
  q = 0;
  r = 0;
  for (i = 63; i >= 0; i--) {
    if (i >= 32) b = (h >> (i - 32)) & 1;
    else b = (l >> i) & 1;
    r = (r << 1) | b;
    q = q << 1;
    if (r >= TICKNS) {
      r = r - TICKNS;
      q = q | 1;
    }
  }
  return q;
}

/* 深さ d の 4 つの時間を 0 にする。spawn で子が始まるとき */
void tclear(int d) {
  tul[d] = 0;
  tuh[d] = 0;
  tsl[d] = 0;
  tsh[d] = 0;
  tcul[d] = 0;
  tcuh[d] = 0;
  tcsl[d] = 0;
  tcsh[d] = 0;
}

/* 終わった子 (深さ c) の時間を親 (深さ p) の cutime / cstime へ足す。
 * 足すのは子自身の分と，**子がさらに待った孫の分**の両方である
 * (POSIX: 待った子の utime と cutime の合計) */
void tfold(int c, int p) {
  add64(&tcul[p], &tcuh[p], tul[c], tuh[c]);
  add64(&tcul[p], &tcuh[p], tcul[c], tcuh[c]);
  add64(&tcsl[p], &tcsh[p], tsl[c], tsh[c]);
  add64(&tcsl[p], &tcsh[p], tcsl[c], tcsh[c]);
}

/* times (153)。out が 0 でなければ struct tms の 4 語を書く。
 * 返すのは起動からの tick 数 */
int sys_times(unsigned out) {
  unsigned nl;
  unsigned nh;
  unsigned dl;
  unsigned dh;
  if (out != 0) {
    st4(out, ticks(tul[depth], tuh[depth]));
    st4(out + 4, ticks(tsl[depth], tsh[depth]));
    st4(out + 8, ticks(tcul[depth], tcuh[depth]));
    st4(out + 12, ticks(tcsl[depth], tcsh[depth]));
  }
  rtcnow(&nl, &nh);
  sub64(nl, nh, tbootl, tbooth, &dl, &dh);
  return (int)ticks(dl, dh);
}

/* 項目 i に今の時刻を書く */
void touchent(int i) {
  unsigned lo;
  unsigned hi;
  rtcnow(&lo, &hi);
  st4(ent(i) + E_MTLO, lo);
  st4(ent(i) + E_MTHI, hi);
}

/* 項目の名前が s の [0, n) と一致し，そこで終わっているか。
 * 経路の 1 段ぶんを切り出さずに比べるための形である */
int nameeqn(unsigned e, char *s, int n) {
  char *p;
  int i;
  p = (char *)e;
  if (n > NAMEMAX) return 0;
  for (i = 0; i < n; i++)
    if (p[i] != s[i]) return 0;
  return p[n] == 0;
}

/* 親 par の中から名前 s[0..n) を持つ項目を引く。無ければ -1 */
int childof(int par, char *s, int n) {
  int i;
  unsigned e;
  for (i = 0; i < tbln; i++) {
    e = ent(i);
    if ((ld4(e + E_FLAG) & F_USED) == 0) continue;
    if (ld4(e + E_FLAG) & F_DEL) continue;      /* 消された項目は引けない */
    if (i == 0) continue;               /* 索引 0 はルート (親は自分自身) */
    if ((int)ld4(e + E_PAR) != par) continue;
    if (nameeqn(e + E_NAME, s, n)) return i;
  }
  return -1;
}

/* 経路を辿る。stop が 1 なら**最後の 1 段の手前まで**で止め，
 * その親を返す (作成に使う)。見つからなければ -1。
 * 返した後 *lastp は最後の段の先頭を，*lastn はその長さを指す。
 *
 * 出発点は先頭の文字で決まる (7.3)。/ で始まればルート，そうでなければ
 * 作業ディレクトリである。第 1 部との違いはここだけで，あとは . と ..
 * の 2 段が増えただけである */
int walk(char *path, int stop, char **lastp, int *lastn) {
  int cur;
  int i;
  int st;
  int n;
  i = 0;
  if (path[0] == '/') {
    cur = 0;                            /* 絶対経路はルートから */
    while (path[i] == '/') i = i + 1;   /* 先頭の / は読み飛ばす */
  } else {
    cur = cwd;                          /* 相対経路は作業ディレクトリから */
  }
  *lastp = path + i;
  *lastn = 0;
  while (path[i]) {
    st = i;
    while (path[i] && path[i] != '/') i = i + 1;
    n = i - st;
    while (path[i] == '/') i = i + 1;   /* 続く / をまとめて読み飛ばす */
    if (n == 0) continue;               /* 空の段 ("a//b" の中) は無視 */
    if (path[i] == 0 && stop) {         /* これが最後の段 */
      *lastp = path + st;
      *lastn = n;
      return cur;
    }
    /* . は動かない。.. は親へ上がる。**ルートの親はルート自身**なので
     * /.. は / になる (Linux と同じ)。親は必ずディレクトリなので，
     * この 2 段では下の「ファイルを途中に挟む」検査は要らない */
    if (n == 1 && path[st] == '.') continue;
    if (n == 2 && path[st] == '.' && path[st + 1] == '.') {
      cur = (int)ld4(ent(cur) + E_PAR);
      continue;
    }
    cur = childof(cur, path + st, n);
    if (cur < 0) return -1;
    if ((ld4(ent(cur) + E_FLAG) & F_DIR) == 0 && path[i]) return -1;
    *lastp = path + st;
    *lastn = n;
  }
  return cur;
}

/* 経路で表を引く。見つからなければ -1 */
int sfsfind(char *path) {
  char *lp;
  int ln;
  return walk(path, 0, &lp, &ln);
}

/* 新しい項目を作る。データはカーソル位置から追記で伸ばす (4.2)。
 * 親のディレクトリは既に無ければならない */
int sfsmk(char *path, int isdir) {
  int i;
  int j;
  int par;
  char *nm;
  int nn;
  unsigned e;
  par = walk(path, 1, &nm, &nn);
  if (par < 0) return -1;
  if (nn == 0 || nn > NAMEMAX) return -1;
  /* 最後の段が . や .. なら作れない。walk は最後の段を辿らずに返すので，
   * ここで弾かないと ".." という名前の項目ができてしまう */
  if (nn == 1 && nm[0] == '.') return -1;
  if (nn == 2 && nm[0] == '.' && nm[1] == '.') return -1;
  if ((ld4(ent(par) + E_FLAG) & F_DIR) == 0) return -1;
  for (i = 0; i < tbln; i++) {
    e = ent(i);
    if ((ld4(e + E_FLAG) & F_USED) == 0) {
      for (j = 0; j < nn; j++) *(char *)(e + j) = nm[j];
      *(char *)(e + j) = 0;
      st4(e + E_PAR, (unsigned)par);
      st4(e + E_OFF, ld4(SFSA + 16));   /* カーソル */
      st4(e + E_LEN, 0);
      if (isdir) st4(e + E_FLAG, F_USED + F_DIR);
      else st4(e + E_FLAG, F_USED);
      touchent(i);                      /* 作ったときに立てる (11.4) */
      return i;
    }
  }
  return -1;
}

/* 互換の名前 (呼び手を変えずに済ませる) */
int sfsnew(char *path) { return sfsmk(path, 0); }

/* /dev と /dev/null を用意する (第 4 部の 3)。既にあれば触らない。
 *
 * **イメージの側に置くのではなくカーネルが作る。** イメージは host の
 * ディレクトリを写したものなので「これは装置である」と書き表せない。
 * 空のふつうのファイルを置くと，書いた分が溜まる別物になる。
 *
 * 作れなかったとき (表が満杯) は黙って諦める。空装置が無いだけで
 * 起動そのものは通るし，使う側は open が ENOENT で失敗するので
 * 気づける */
int mknull(void) {
  int d;
  int i;
  d = sfsfind("/dev");
  if (d < 0) {
    d = sfsmk("/dev", 1);
    if (d < 0) return -1;
  }
  if ((ld4(ent(d) + E_FLAG) & F_DIR) == 0) return -1;
  i = sfsfind("/dev/null");
  if (i < 0) {
    i = sfsnew("/dev/null");
    if (i < 0) return -1;
  }
  st4(ent(i) + E_LEN, 0);
  st4(ent(i) + E_FLAG, ld4(ent(i) + E_FLAG) | F_NULL);
  return 0;
}

/* UART から 1 バイト取る。用意が無ければ -1 */
int uartrx(void) {
  char *u;
  u = (char *)UARTA;
  if ((u[5] & 1) == 0) return -1;
  return u[0] & 255;
}

/* ---- sfs ファイルの読み書き (fd 経由・つなぎ替えの両方から使う) ---- */

/* 項目 ei の pos から n バイト読む。返り値は読めたバイト数 */
int sfsread(int ei, int pos, unsigned buf, int n) {
  int i;
  unsigned off;
  int len;
  /* 空装置は常に終端 (第 4 部の 3) */
  if (ld4(ent(ei) + E_FLAG) & F_NULL) return 0;
  off = ld4(ent(ei) + E_OFF);
  len = (int)ld4(ent(ei) + E_LEN);
  if (pos >= len) return 0;
  if (n > len - pos) n = len - pos;
  for (i = 0; i < n; i++) *(char *)(buf + i) = *(char *)(SFSA + off + pos + i);
  return n;
}

/* 4 バイト境界へ切上げる */
unsigned rup4(unsigned v) { return (v + 3) / 4 * 4; }

/* 項目 ei が need バイトを持てるようにする。0 = 成功，-1 = 領域不足。
 *
 * 追記割付けの決まり: 各項目は [off, off + rup4(len)) を占め，カーソルは
 * 常に「使用済みの末尾」を指す。したがって
 *
 *     off + rup4(len) == カーソル   ⇔   この項目が最後の割付け
 *
 * である。最後の割付けならその場で伸ばしてよい。そうでなければ後ろに
 * 別の項目がいるので，末尾へ引っ越してから伸ばす。カーソルは決して
 * 巻き戻さない。
 *
 * kernel13 はこの区別をせず off + pos へ無条件に書き，カーソルを
 * off + pos + n へ無条件に置いていた。そのため (1) 元の割付けより長く
 * 書き直すと隣接ファイルを壊し，(2) 末尾でない項目を伸ばすとカーソルが
 * 巻き戻って以後の新規作成が既存データに重なった (#44)。*/
int sfsgrow1(int ei, int need) {
  unsigned e;
  unsigned off;
  unsigned cur;
  unsigned tot;
  unsigned nw;
  int len;
  int i;
  e = ent(ei);
  off = ld4(e + E_OFF);
  len = (int)ld4(e + E_LEN);
  cur = ld4(SFSA + 16);
  tot = ld4(SFSA + 4);
  nw = rup4((unsigned)need);
  if ((unsigned)need <= rup4((unsigned)len)) return 0;  /* 今の割付けに収まる */
  if (off + rup4((unsigned)len) == cur) {               /* 末尾なので伸ばすだけ */
    if (nw > tot - off) return -1;
    st4(SFSA + 16, off + nw);
    return 0;
  }
  /* 末尾へ引っ越す。中身 (len バイト) を移してから新しい位置を記録する */
  if (nw > tot - cur) return -1;
  for (i = 0; i < len; i++)
    *(char *)(SFSA + cur + i) = *(char *)(SFSA + off + i);
  st4(e + E_OFF, cur);
  st4(SFSA + 16, cur + nw);
  return 0;
}

/* ---- 詰め直し (Stage 19 S5 段 4。docs/stage019-linux.md 12.12) ----
 *
 * 割付けはカーソルから追記で伸ばすだけで，消した項目の領域も，引っ越した
 * 項目の元の領域も再び使わない。Kbuild 全体は単位ごとに一時ファイル
 * (前処理の結果・アセンブリ) を作って消すので，書いた量の合計が窓の
 * 512 MiB を超える。そこで伸ばす先が足りないとき，使っている領域を
 * 表の後ろへ詰め直し，カーソルを下げてからもう一度試す。
 *
 * 詰めるのは F_USED の項目のうち長さが 0 でないもの (消されたがまだ開いて
 * いる F_DEL の項目も含む)。ディレクトリと空装置は長さ 0 なので動かない。
 * 長さ 0 の項目は新しいカーソルの位置に置き直す (sfsmk と同じ)。
 * 項目の番号も長さも変えず，開いている fd の位置もそのまま使える。
 * 領域は互いに重ならないので，位置の小さい順に前へ写せば上書きしない。
 *
 * 位置の順に並べる索引の置き場は，spawn の退避領域の空き (savecur から
 * SAVETOP まで) の上端を借りる。システムコールの中なので，ほかに使う者は
 * いない。足りなければ詰めない (伸ばす側は ENOSPC を返す) */

/* 索引の列 a[0..n) を項目の位置 (E_OFF) の小さい順に並べる (ヒープ整列) */
void packsift(unsigned *a, int root, int n) {
  int c;
  unsigned t;
  while (root * 2 + 1 < n) {
    c = root * 2 + 1;
    if (c + 1 < n && ld4(ent((int)a[c + 1]) + E_OFF) > ld4(ent((int)a[c]) + E_OFF))
      c = c + 1;
    if (ld4(ent((int)a[root]) + E_OFF) >= ld4(ent((int)a[c]) + E_OFF)) return;
    t = a[root];
    a[root] = a[c];
    a[c] = t;
    root = c;
  }
}

void packsort(unsigned *a, int n) {
  int i;
  unsigned t;
  for (i = n / 2 - 1; i >= 0; i = i - 1) packsift(a, i, n);
  for (i = n - 1; i > 0; i = i - 1) {
    t = a[0];
    a[0] = a[i];
    a[i] = t;
    packsift(a, 0, i);
  }
}

/* 使っている領域を表の直後から詰め直す。0 = 詰めた，-1 = 置き場が無い */
int sfspack(void) {
  unsigned *a;
  unsigned e;
  unsigned dst;
  unsigned off;
  unsigned w;
  unsigned fl;
  unsigned k;
  int n;
  int i;
  if ((unsigned)tbln * 4 + 16 > SAVETOP - savecur) return -1;
  a = (unsigned *)(SAVETOP - (unsigned)tbln * 4);
  n = 0;
  for (i = 1; i < tbln; i++) {
    e = ent(i);
    fl = ld4(e + E_FLAG);
    if ((fl & F_USED) == 0) continue;
    if (ld4(e + E_LEN) == 0) continue;
    a[n] = (unsigned)i;
    n = n + 1;
  }
  packsort(a, n);
  dst = rup4((unsigned)tblo + (unsigned)tbln * ENTSZ);
  for (i = 0; i < n; i++) {
    e = ent((int)a[i]);
    off = ld4(e + E_OFF);
    w = rup4(ld4(e + E_LEN));
    if (off != dst) {
      for (k = 0; k < w; k = k + 4) st4(SFSA + dst + k, ld4(SFSA + off + k));
      st4(e + E_OFF, dst);
    }
    dst = dst + w;
  }
  /* 長さ 0 の項目はカーソルに置き直す */
  for (i = 1; i < tbln; i++) {
    e = ent(i);
    fl = ld4(e + E_FLAG);
    if ((fl & F_USED) == 0) continue;
    if (ld4(e + E_LEN) == 0) st4(e + E_OFF, dst);
  }
  st4(SFSA + 16, dst);
  return 0;
}

/* 項目 ei が need バイトを持てるようにする。足りなければ詰め直して
 * もう一度だけ試す */
int sfsgrow(int ei, int need) {
  if (sfsgrow1(ei, need) == 0) return 0;
  if (sfspack() < 0) return -1;
  return sfsgrow1(ei, need);
}

/* 項目 ei の pos へ n バイト書く。返り値は書けたバイト数か -errno */
int sfswrite(int ei, int pos, unsigned buf, int n) {
  int i;
  unsigned e;
  unsigned off;
  int len;
  e = ent(ei);
  /* 空装置は全部受け取って捨てる。E_LEN は 0 のままなので，後から
   * 読んでも何も出てこない (第 4 部の 3)。**時刻も立てない** ——
   * 中身を持たないものに更新時刻は無い */
  if (ld4(e + E_FLAG) & F_NULL) return n;
  /* **0 バイトの書込みでも立てる。** `> file` で切り詰めるのも変更で
   * ある。ここを n > 0 で括ると「切り詰めたのに古いまま」になり，
   * make が作り直しを飛ばす (11.4) */
  touchent(ei);
  len = (int)ld4(e + E_LEN);
  if (pos + n > len) {
    if (sfsgrow(ei, pos + n) < 0) return 0 - ENOSPC;
  }
  off = ld4(e + E_OFF);                 /* 引っ越したかもしれない */
  /* len を飛び越して書く場合，間は 0 で埋める (旧領域の残りが見えない
   * ようにする)。現状の fd はこの形にならないが，意味を決めておく */
  for (i = len; i < pos; i++) *(char *)(SFSA + off + i) = 0;
  for (i = 0; i < n; i++) *(char *)(SFSA + off + pos + i) = *(char *)(buf + i);
  if (pos + n > len) st4(e + E_LEN, (unsigned)(pos + n));
  return n;
}

/* ---- syscall ---- */

/* fd の指す記述の番号。開いていなければ -1 */
int fdod(int fd) {
  if (fd < 0 || fd >= NFD) return -1;
  return fdd[fd];
}

/* 記述を 1 つ作って番号を返す。空きが無ければ -1 */
int odnew(int e, int pos, int app) {
  int d;
  for (d = 0; d < NOD; d++) {
    if (odref[d] == 0) {
      odent[d] = e;
      odpos[d] = pos;
      odapp[d] = app;
      odref[d] = 1;
      return d;
    }
  }
  return -1;
}

/* 記述 d の参照を 1 つ減らす。最後の参照で，消されるのを待っていた項目なら
 * ここで解放する */
int odput(int d) {
  int i;
  odref[d] = odref[d] - 1;
  if (odref[d] > 0) return 0;
  i = odent[d];
  if (i >= 0 && (ld4(ent(i) + E_FLAG) & F_DEL) && !inuse(i)) freeent(i);
  return 0;
}

int sys_write(int fd, unsigned buf, int n) {
  int i;
  int w;
  int d;
  if (n < 0) return 0 - EINVAL;
  d = fdod(fd);
  if (d < 0) return 0 - EBADF;
  if (odent[d] < 0) {                   /* 端末 */
    for (i = 0; i < n; i++) putc(*(char *)(buf + i) & 255);
    return n;
  }
  if (ld4(ent(odent[d]) + E_FLAG) & F_DIR) return 0 - EISDIR;
  if (odapp[d]) odpos[d] = (int)ld4(ent(odent[d]) + E_LEN);
  w = sfswrite(odent[d], odpos[d], buf, n);
  if (w < 0) return w;                  /* 領域不足。位置は進めない */
  odpos[d] = odpos[d] + w;
  return w;
}

/* 読み書き位置を動かす (第 4 部で追加。SEEK_SET/CUR/END = 0/1/2)。
 * 端末には位置が無い */
int sys_lseek(int fd, int off, int whence) {
  int base;
  int d;
  d = fdod(fd);
  if (d < 0) return 0 - EBADF;
  if (odent[d] < 0) return 0 - ESPIPE;
  base = 0;
  if (whence == 1) base = odpos[d];
  else if (whence == 2) base = (int)ld4(ent(odent[d]) + E_LEN);
  else if (whence != 0) return 0 - EINVAL;
  if (base + off < 0) return 0 - EINVAL;
  odpos[d] = base + off;
  return odpos[d];
}

int sys_read(int fd, unsigned buf, int n) {
  int i;
  int c;
  int d;
  if (n < 0) return 0 - EINVAL;
  d = fdod(fd);
  if (d < 0) return 0 - EBADF;
  if (odent[d] < 0) {
    /* UART: 最初の 1 バイトは届くまで待ち，あとは届いている分だけ返す
     * (docs/stage013-tools.md 3.4)。入力の終わりは約束 (EOT) で表す */
    for (i = 0; i < n; i++) {
      if (i == 0) c = getc();
      else c = uartrx();
      if (c < 0) return i;
      *(char *)(buf + i) = c;
    }
    return n;
  }
  /* ディレクトリの記述では odpos が「次に見る表の索引」の意味になる
   * (getdents64)。ふつうの read を通すと位置が混ざるので拒む */
  if (ld4(ent(odent[d]) + E_FLAG) & F_DIR) return 0 - EISDIR;
  n = sfsread(odent[d], odpos[d], buf, n);
  odpos[d] = odpos[d] + n;
  return n;
}

int sys_openat(int dirfd, unsigned path, int flags) {
  int i;
  int fd;
  i = sfsfind((char *)path);
  if (i < 0) {
    if ((flags & 64) == 0) return 0 - ENOENT;   /* O_CREAT が無い */
    i = sfsnew((char *)path);
    if (i < 0) return 0 - ENOMEM;
  } else if (ld4(ent(i) + E_FLAG) & F_DIR) {
    /* ディレクトリは読み出し (getdents64) のためだけに開ける。
     * 書き込みや切詰めを許すと表を壊す (第 2 部) */
    if (flags & (1 | 2 | 64 | 512)) return 0 - EISDIR;
  } else if (flags & 512) {                     /* O_TRUNC */
    st4(ent(i) + E_LEN, 0);
    touchent(i);                /* 切詰めも変更である (11.4) */
  }
  for (fd = 0; fd < NFD; fd++) {
    if (fdd[fd] < 0) {
      fdd[fd] = odnew(i, 0, 0);
      if (fdd[fd] < 0) return 0 - ENOMEM;
      return fd;
    }
  }
  return 0 - ENOMEM;
}

int sys_close(int fd) {
  int d;
  d = fdod(fd);
  if (d < 0) return 0 - EBADF;
  fdd[fd] = -1;
  odput(d);
  return 0;
}

/* fd の複製 (kernel33)。同じ記述を指すので，位置を共有する */
int sys_dup(int fd) {
  int d;
  int k;
  d = fdod(fd);
  if (d < 0) return 0 - EBADF;
  for (k = 0; k < NFD; k++) {
    if (fdd[k] < 0) {
      fdd[k] = d;
      odref[d] = odref[d] + 1;
      return k;
    }
  }
  return 0 - EMFILE;
}

int sys_dup3(int fd, int to) {
  int d;
  int old;
  d = fdod(fd);
  if (d < 0 || to < 0 || to >= NFD) return 0 - EBADF;
  if (fd == to) return 0 - EINVAL;
  old = fdd[to];
  fdd[to] = d;
  odref[d] = odref[d] + 1;
  if (old >= 0) odput(old);
  return to;
}

/* ---- ディレクトリの操作 (第 2 部。docs/stage016-os.md 7 章) ---- */

/* 作業ディレクトリを移す */
int sys_chdir(unsigned path) {
  int i;
  i = sfsfind((char *)path);
  if (i < 0) return 0 - ENOENT;
  if ((ld4(ent(i) + E_FLAG) & F_DIR) == 0) return 0 - ENOTDIR;
  cwd = i;
  return 0;
}

/* 経路の長さ・更新時刻・種別を out へ書く (第 4 部の 1。11.5)。
 *
 * out の配置 (u32 4 語):
 *   0  長さ (バイト)
 *   4  更新時刻 (ナノ秒) の下位 32 bit
 *   8  同 上位 32 bit
 *   12 種別 (1 = ディレクトリ, 2 = ふつうのファイル)
 *
 * **許可・所有者は返さない。** 持っていない欄を 0 で埋めて名前だけ
 * 揃えると，呼び手が「見た」つもりになる。無いものは無いままにする */
int sys_statat(int dirfd, unsigned path, unsigned out) {
  char p[PATHMAX + 1];
  int i;
  unsigned e;
  (void)dirfd;                          /* 常に AT_FDCWD 相当 */
  if (cpystr(p, path, PATHMAX + 1) < 0) return 0 - E2BIG;
  i = sfsfind(p);
  if (i < 0) return 0 - ENOENT;
  e = ent(i);
  st4(out + 0, ld4(e + E_LEN));
  st4(out + 4, ld4(e + E_MTLO));
  st4(out + 8, ld4(e + E_MTHI));
  st4(out + 12, (ld4(e + E_FLAG) & F_DIR) ? 1 : 2);
  return 0;
}

/* statat の 4 語に**表の項目番号**を 1 語足して out へ書く (第 26 世代)。
 *
 * out の配置 (u32 5 語):
 *   0  長さ (バイト)
 *   4  更新時刻 (ナノ秒) の下位 32 bit
 *   8  同 上位 32 bit
 *   12 種別 (1 = ディレクトリ, 2 = ふつうのファイル)
 *   16 **表の項目番号 + 1** (呼び手が st_ino に使う)
 *
 * **+1 して配る。** 根の項目番号は 0 で，0 を「番号が無い」の意で
 * 使う呼び手がある。1 から始めれば，どのファイルの番号も 0 にならない。
 *
 * 項目番号は sfs の 1 つの巻の中で一意であり，名前を変えても追い続け
 * られる。**同じファイルか**の判定はこれで足りる (fdmatch / getpwd)。
 *
 * 許可・所有者は 79 と同じく返さない。持っていないものは持っていない */
int sys_statat2(int dirfd, unsigned path, unsigned out) {
  char p[PATHMAX + 1];
  int i;
  unsigned e;
  (void)dirfd;                          /* 常に AT_FDCWD 相当 */
  if (cpystr(p, path, PATHMAX + 1) < 0) return 0 - E2BIG;
  i = sfsfind(p);
  if (i < 0) return 0 - ENOENT;
  e = ent(i);
  st4(out + 0, ld4(e + E_LEN));
  st4(out + 4, ld4(e + E_MTLO));
  st4(out + 8, ld4(e + E_MTHI));
  st4(out + 12, (ld4(e + E_FLAG) & F_DIR) ? 1 : 2);
  st4(out + 16, (unsigned)(i + 1));
  return 0;
}

/* 記述子 fd が指す項目について statat2 と同じ 5 語を out へ書く (第 28 世代) */
int sys_fstat2(int fd, unsigned out) {
  int i;
  unsigned e;
  i = fdod(fd);
  if (i < 0 || odent[i] < 0) return 0 - EBADF;
  i = odent[i];
  e = ent(i);
  st4(out + 0, ld4(e + E_LEN));
  st4(out + 4, ld4(e + E_MTLO));
  st4(out + 8, ld4(e + E_MTHI));
  st4(out + 12, (ld4(e + E_FLAG) & F_DIR) ? 1 : 2);
  st4(out + 16, (unsigned)(i + 1));
  return 0;
}

/* 作業ディレクトリの経路を buf へ書く。返り値は NUL を含む長さ
 * (Linux の getcwd と同じ)。**親を辿れるのは sfs2 だから**であって，
 * sfs1 にはそもそも親が無かった (7.3) */
int sys_getcwd(unsigned buf, int size) {
  int stk[64];                          /* 根までの項目番号 (下から順に) */
  int ns;
  int i;
  int k;
  int p;
  unsigned e;
  ns = 0;
  i = cwd;
  while (i != 0) {                      /* ルート (0) の親はルート自身 */
    if (ns >= 64) return 0 - ENOMEM;
    stk[ns] = i;
    ns = ns + 1;
    i = (int)ld4(ent(i) + E_PAR);
  }
  if (ns == 0) {                        /* ルートにいる */
    if (size < 2) return 0 - ERANGE;
    *(char *)buf = '/';
    *(char *)(buf + 1) = 0;
    return 2;
  }
  p = 0;
  for (k = ns - 1; k >= 0; k = k - 1) { /* 根の側から並べ直す */
    if (p + 1 >= size) return 0 - ERANGE;
    *(char *)(buf + p) = '/';
    p = p + 1;
    e = ent(stk[k]) + E_NAME;
    i = 0;
    while (*(char *)(e + i)) {
      if (p + 1 >= size) return 0 - ERANGE;
      *(char *)(buf + p) = *(char *)(e + i);
      p = p + 1;
      i = i + 1;
    }
  }
  *(char *)(buf + p) = 0;
  return p + 1;
}

/* ディレクトリを作る。RV32 に mkdir は無く mkdirat だけである */
/* ファイルを消す。項目を未使用に戻すだけで，データの空き領域は詰めない
 * (docs/stage016-os.md 9.4 の D1)。
 *
 * 開いている fd がその項目を指していても表からは消える。fd 側は
 * 記述に番号を持ったままなので読み書きは続く —— これは Unix の
 * 「開いている間は消えない」に近い振舞いで，一時ファイルの常套手段
 * (作って開いてすぐ消す) がそのまま通る */
/* 項目 i を指している fd があるか */
int inuse(int i) {
  int k;
  /* 親が退避している fd の記述も，参照を持つので含まれる (kernel33) */
  for (k = 0; k < NOD; k++) if (odref[k] > 0 && odent[k] == i) return 1;
  return 0;
}

/* 項目を本当に解放する (名前・親・長さ・flags をすべて消す)。
 * データの空き領域は詰めない (docs/stage016-os.md 9.4 の D1) */
int freeent(int i) {
  unsigned e;
  e = ent(i);
  st4(e + E_FLAG, 0);
  st4(e + E_PAR, 0);
  st4(e + E_LEN, 0);
  st4(e + E_OFF, 0);
  st4(e + E_MTLO, 0);           /* 空いた枠に古い時刻を残さない */
  st4(e + E_MTHI, 0);
  *(char *)(e + E_NAME) = 0;
  return 0;
}

/* 空のディレクトリ i を消す。
 *
 * 断る場合:
 *   ディレクトリでない          ENOTDIR
 *   子が残っている               ENOTEMPTY (消されたがまだ開いている項目は
 *                                親を 0 にしてあるので子に数えない)
 *   誰かの作業ディレクトリである EBUSY (走っているプロセスと，spawn で
 *                                退避している親のすべて)
 *   fd が指している              EBUSY (走っているプロセスの fd と，退避
 *                                している親の fd のすべて)
 *
 * 作業ディレクトリや fd を残したまま消すと，その項目番号が後で別の
 * ファイルに割り当たり，**黙って別の物を指す**。Linux は消えた
 * ディレクトリを指し続けられるが，sfs2 の項目番号にはその余地が無いので
 * 断る */
int rmdirent(int i) {
  unsigned e;
  int k;
  int d;
  e = ent(i);
  if ((ld4(e + E_FLAG) & F_DIR) == 0) return 0 - ENOTDIR;
  for (k = 1; k < tbln; k++) {
    unsigned c;
    c = ent(k);
    if ((ld4(c + E_FLAG) & F_USED) != 0 && (ld4(c + E_FLAG) & F_DEL) == 0
        && (int)ld4(c + E_PAR) == i)
      return 0 - ENOTEMPTY;
  }
  if (cwd == i || inuse(i)) return 0 - EBUSY;
  for (d = 0; d < depth; d++) {
    if ((int)ld4(sbase[d] + 292) == i) return 0 - EBUSY;
    for (k = 0; k < NFD; k++)
      if ((int)ld4(sbase[d] + 132 + k * 4) == i) return 0 - EBUSY;
  }
  freeent(i);
  return 0;
}

/* ディレクトリでない項目 i を表から消す (unlinkat と rename が使う) */
int dropent(int i) {
  unsigned e;
  e = ent(i);
  if (inuse(i)) {
    /* まだ開いている。**名前と親だけ消して実体は残す。**
     * 経路からは引けなくなるが，その fd からは読み書きできる ——
     * Unix の「開いている間は消えない」である。一時ファイルの常套手段
     * (作って開いてすぐ消す) がこれに依る。
     *
     * F_USED を落とさないのは sfsmk に再利用させないためである。
     * 落とすと，まだ読んでいる fd の下で別のファイルが同じ項目に
     * 割り当たり，**黙って別の中身が読める**ことになる */
    st4(e + E_PAR, 0);
    *(char *)(e + E_NAME) = 0;
    st4(e + E_FLAG, ld4(e + E_FLAG) | F_DEL);
    return 0;
  }
  freeent(i);
  return 0;
}

int sys_unlinkat(int dirfd, unsigned path, int flags) {
  int i;
  unsigned e;
  i = sfsfind((char *)path);
  if (i < 0) return 0 - ENOENT;
  if (i == 0) return 0 - EBUSY;                 /* ルートは消せない */
  e = ent(i);
  /* AT_REMOVEDIR は空のディレクトリを消す (rmdir)。Kbuild の try-run が
   * `rm -rf .tmp_$$` で作業用のディレクトリを片づけるのに要る
   * (docs/stage019-linux.md 11.9) */
  if (flags & AT_REMOVEDIR) return rmdirent(i);
  /* ディレクトリは中身が残るので unlink では消さない (Linux と同じ) */
  if (ld4(e + E_FLAG) & F_DIR) return 0 - EISDIR;
  return dropent(i);
}

/* 項目 old を経路 new へ移す (POSIX の rename)。項目の名前と親を書き換える
 * だけで，データと更新時刻は動かさない。kconf1 と Kbuild の補助プログラムが
 * 書き終えた一時ファイルを本来の名前へ置くのに使う。
 *
 * new が既にあるとき:
 *   old と同じ項目        何もしない
 *   old がファイル        new がファイルなら消してから移す (開いていれば
 *                         unlinkat と同じく実体を残す)。ディレクトリなら EISDIR
 *   old がディレクトリ    new が空のディレクトリなら消してから移す
 *                         (rmdirent の断り方に従う)。ファイルなら ENOTDIR
 *
 * 断る場合 (上のほか):
 *   old が無い                       ENOENT
 *   old がルート                     EBUSY
 *   new の親が無い                   ENOENT
 *   new の親がディレクトリでない     ENOTDIR
 *   new の最後の段が . か ..         EINVAL
 *   new の最後の段が長すぎる         ENAMETOOLONG
 *   ディレクトリを自分の下へ移す     EINVAL
 *
 * 置き換えは 1 つの syscall の中で終わるので，途中の状態を他のプロセスが
 * 見ることは無い (POSIX の「new は常にどちらかを指す」) */
int sys_rename(unsigned oldp, unsigned newp) {
  int i;
  int j;
  int par;
  int a;
  int k;
  int r;
  char *nm;
  int nn;
  unsigned e;
  i = sfsfind((char *)oldp);
  if (i < 0) return 0 - ENOENT;
  if (i == 0) return 0 - EBUSY;
  par = walk((char *)newp, 1, &nm, &nn);
  if (par < 0) return 0 - ENOENT;
  if (nn == 0) return 0 - ENOENT;
  if (nn > NAMEMAX) return 0 - ENAMETOOLONG;
  if (nn == 1 && nm[0] == '.') return 0 - EINVAL;
  if (nn == 2 && nm[0] == '.' && nm[1] == '.') return 0 - EINVAL;
  if ((ld4(ent(par) + E_FLAG) & F_DIR) == 0) return 0 - ENOTDIR;
  e = ent(i);
  if (ld4(e + E_FLAG) & F_DIR) {
    /* 移す先の親から根まで辿り，i を通るなら自分の下である */
    a = par;
    while (a != 0) {
      if (a == i) return 0 - EINVAL;
      a = (int)ld4(ent(a) + E_PAR);
    }
  }
  j = childof(par, nm, nn);
  if (j == i) return 0;
  if (j >= 0) {
    if (ld4(e + E_FLAG) & F_DIR) {
      if ((ld4(ent(j) + E_FLAG) & F_DIR) == 0) return 0 - ENOTDIR;
      r = rmdirent(j);
      if (r < 0) return r;
    } else {
      if (ld4(ent(j) + E_FLAG) & F_DIR) return 0 - EISDIR;
      dropent(j);
    }
  }
  for (k = 0; k < nn; k++) *(char *)(e + E_NAME + k) = nm[k];
  *(char *)(e + E_NAME + k) = 0;
  st4(e + E_PAR, (unsigned)par);
  return 0;
}

int sys_mkdirat(int dirfd, unsigned path, int mode) {
  if (sfsfind((char *)path) >= 0) return 0 - EEXIST;
  if (sfsmk((char *)path, 1) < 0) return 0 - ENOENT;
  return 0;
}

/* ディレクトリの項目を読み出す。記述の odpos を「次に見る表の索引」として
 * 使い回す (ディレクトリの fd では読み書き位置の意味を持たない)。
 *
 * . と .. は返さない。sfs2 に実体が無く，POSIX も「dot / dot-dot を
 * 返すかどうかは未規定」としている */
int sys_getdents64(int fd, unsigned buf, int n) {
  int par;
  int od;
  int i;
  int k;
  int p;
  int nl;
  int rl;
  unsigned e;
  od = fdod(fd);
  if (od < 0 || odent[od] < 0) return 0 - EBADF;
  par = odent[od];
  if ((ld4(ent(par) + E_FLAG) & F_DIR) == 0) return 0 - ENOTDIR;
  p = 0;
  i = odpos[od];
  if (i < 1) i = 1;                     /* 索引 0 はルート自身 */
  while (i < tbln) {
    e = ent(i);
    /* F_DEL は「消されたがまだ開いている」項目である。親を 0 にして
     * あるので，除かないとルートの一覧に空の名前で現れてしまう */
    if ((ld4(e + E_FLAG) & F_USED) != 0 && (ld4(e + E_FLAG) & F_DEL) == 0
        && (int)ld4(e + E_PAR) == par) {
      nl = 0;
      while (*(char *)(e + E_NAME + nl)) nl = nl + 1;
      rl = (D_NAME + nl + 1 + 7) / 8 * 8;       /* 8 バイト境界へ */
      if (p + rl > n) {
        /* 1 件も入らないなら器が小さすぎる。0 を返すと呼び手が
         * 「終わり」と読んでしまうので，はっきり誤りとして返す */
        if (p == 0) return 0 - EINVAL;
        break;                          /* この件は次回に回す */
      }
      st4(buf + p + D_INO, (unsigned)i);
      st4(buf + p + D_INO + 4, 0);
      st4(buf + p + D_OFF, (unsigned)(i + 1));
      st4(buf + p + D_OFF + 4, 0);
      *(char *)(buf + p + D_RECLEN) = rl & 255;
      *(char *)(buf + p + D_RECLEN + 1) = (rl >> 8) & 255;
      if ((ld4(e + E_FLAG) & F_DIR) != 0) *(char *)(buf + p + D_TYPE) = DT_DIR;
      else *(char *)(buf + p + D_TYPE) = DT_REG;
      for (k = 0; k < nl; k++)
        *(char *)(buf + p + D_NAME + k) = *(char *)(e + E_NAME + k);
      *(char *)(buf + p + D_NAME + nl) = 0;
      p = p + rl;
    }
    i = i + 1;
  }
  odpos[od] = i;
  return p;
}

/* Linux 生の brk: 成否によらず「新しいブレーク」を返す */
unsigned sys_brk(unsigned a) {
  if (a >= ubrk && a < UBRKMAX) ubrk = a;
  return ubrk;
}

/* 16 進 8 桁で出す (診断用) */
int phex(unsigned v) {
  int i;
  int d;
  for (i = 7; i >= 0; i = i - 1) {
    d = (int)((v >> (i * 4)) & 15);
    if (d < 10) putc('0' + d);
    else putc('a' + d - 10);
  }
  return 0;
}

/* ---- プロセスの配置 ---- */

/* 項目 i が載せられる ELF かを検べる。1 = 可，0 = 否。
 *
 * kernel13 は先頭 2 バイトしか見ずに p_vaddr / p_filesz / p_memsz を
 * そのまま信じて複写していた。壊れた ELF はユーザ領域の外——カーネル
 * 本体や spawn の退避領域——を上書きできた (#49)。載せる前にここで
 * 「ファイルの中に収まっているか」と「ロード先がユーザ領域か」を確かめる。
 *
 * 引き算はすべて「引かれる側が大きいこと」を確かめてから行う。
 * unsigned なので a + b > c の形は桁あふれで通ってしまう */
int elfok(int i) {
  unsigned src;
  unsigned flen;
  unsigned ph;
  unsigned pnum;
  unsigned pesz;
  unsigned k;
  unsigned e;
  unsigned poff;
  unsigned pva;
  unsigned fsz;
  unsigned msz;
  flen = ld4(ent(i) + E_LEN);
  if (flen < 52) return 0;                      /* ELF ヘッダに足りない */
  src = SFSA + ld4(ent(i) + E_OFF);
  if ((*(char *)src & 255) != 127) return 0;
  if (*(char *)(src + 1) != 'E') return 0;
  if (*(char *)(src + 2) != 'L') return 0;
  if (*(char *)(src + 3) != 'F') return 0;
  ph = ld4(src + 28);                           /* e_phoff */
  pesz = ld2(src + 42);                         /* e_phentsize */
  pnum = ld2(src + 44);                         /* e_phnum */
  if (pesz < 32) return 0;
  if (pnum == 0) return 0;
  if (ph > flen) return 0;
  if ((flen - ph) / pesz < pnum) return 0;      /* PH の表がファイルの外 */
  for (k = 0; k < pnum; k = k + 1) {
    e = ph + k * pesz;
    if (ld4(src + e) != 1) continue;            /* PT_LOAD 以外は載せない */
    poff = ld4(src + e + 4);
    pva = ld4(src + e + 8);
    fsz = ld4(src + e + 16);
    msz = ld4(src + e + 20);
    if (fsz > msz) return 0;                    /* ファイル上のサイズがメモリ上のサイズを超える */
    if (poff > flen || flen - poff < fsz) return 0;   /* 中身がファイルの外 */
    if (msz > UBRKMAX - UBASE) return 0;        /* ユーザ領域より大きい */
    if (pva < UBASE) return 0;                  /* ロード先が下に外れる */
    if (pva > UBRKMAX - msz) return 0;          /* ロード先が上に外れる */
  }
  return 1;
}

/* ELF 実行形式を配置する。返り値は entry (失敗なら 0) */
unsigned loadelf(int i) {
  unsigned src;
  unsigned ph;
  unsigned pnum;
  unsigned pesz;
  unsigned n;
  unsigned e;
  unsigned poff;
  unsigned pva;
  unsigned fsz;
  unsigned msz;
  unsigned k;
  unsigned top;
  if (!elfok(i)) return 0;
  src = SFSA + ld4(ent(i) + E_OFF);
  ph = ld4(src + 28);                   /* e_phoff */
  pesz = ld2(src + 42);
  pnum = ld2(src + 44);
  top = UBASE;
  for (n = 0; n < pnum; n = n + 1) {
    e = ph + n * pesz;
    if (ld4(src + e) != 1) continue;    /* PT_LOAD 以外 */
    poff = ld4(src + e + 4);
    pva = ld4(src + e + 8);
    fsz = ld4(src + e + 16);
    msz = ld4(src + e + 20);
    for (k = 0; k < fsz; k++) *(char *)(pva + k) = *(char *)(src + poff + k);
    while (k < msz) { *(char *)(pva + k) = 0; k = k + 1; }
    if (pva + msz > top) top = pva + msz;
  }
  ubrk = top;
  return ld4(src + 24);                 /* e_entry */
}

/* kargs / kargo / kargc の引数列と kenvc 個の環境を積んだユーザスタックを
 * 作り，その先頭 (argc の位置) を返す。配置は Linux と同じ
 * [argc][argv...][0][envp...][0] で，文字列の実体は USP - NARGS から置く。
 * 前置部は argc と argv だけを sp から読む (docs/stage012-os.md 5.5)。
 * envp は libc27 が getenvp (505) で番地を訊いて読む */
unsigned setupstack(void) {
  unsigned w;
  unsigned sp;
  int i;
  int j;
  int k;
  w = USP - NARGS;
  /* 文字列 NARGS + argc 1 語 + argv と envp で NARGV 語 + 番兵 2 語。
   * 端数は切り上げて 16 の倍数にしてある */
  sp = SP0;
  st4(sp, (unsigned)kargc);
  for (k = 0; k < kargc + kenvc; k++) {
    /* argv の番兵の 1 語を飛ばして envp を置く */
    i = k;
    if (k >= kargc) i = k + 1;
    st4(sp + 4 + i * 4, w);
    j = kargo[k];
    while (kargs[j]) {
      *(char *)w = kargs[j];
      w = w + 1;
      j = j + 1;
    }
    *(char *)w = 0;
    w = w + 1;
  }
  st4(sp + 4 + kargc * 4, 0);
  st4(sp + 8 + (kargc + kenvc) * 4, 0);
  return sp;
}

/* 走っているプロセスの envp の番地 (505)。初期スタックの形は setupstack が
 * 決めているので，argc から求まる */
unsigned sys_getenvp(void) {
  return SP0 + 8 + ld4(SP0) * 4;
}


/* ---- spawn (docs/stage013-tools.md 3.2) ---- */

/* ユーザ空間の文字列を d (容量 cap) へ写す。収まれば長さ，長すぎれば -1 */
int cpystr(char *d, unsigned s, int cap) {
  int i;
  for (i = 0; i < cap; i++) {
    d[i] = *(char *)(s + i);
    if (d[i] == 0) return i;
  }
  return -1;
}

/* 環境を kargs の n バイト目から写す。envp は利用者の空間の番地の表。
 * 0 なら呼んだプロセス自身が受け取った環境を引き継ぐ (spawn 500 / 501 は
 * 常にこれ)。kenvc を立て，次の位置を返す。溢れたら -E2BIG */
int copyenv(unsigned envp, int n) {
  unsigned p;
  int i;
  if (envp == 0) envp = sys_getenvp();
  kenvc = 0;
  for (;;) {
    p = ld4(envp + kenvc * 4);
    if (p == 0) break;
    if (kargc + kenvc >= NARGV) return 0 - E2BIG;
    kargo[kargc + kenvc] = n;
    i = cpystr(kargs + n, p, NARGS - 1 - n);
    if (i < 0) return 0 - E2BIG;
    n = n + i + 1;
    kenvc = kenvc + 1;
  }
  return n;
}

/* 親のイメージを退避して子を配置する。返り値は 0 か -errno。
 * 退避レコードの配置 (バイト): +0 tf 33 語, +132 fdd 16 語 (kernel33),
 * +276 ubrk/sp/imgsz/stksz の 4 語, +292 cwd 1 語 (第 2 部),
 * +196〜+272 と +296・+300 は空き (kernel32 までの fdpos など),
 * +304 からイメージ [UBASE, ubrk) とフレームスタック [sp, USP) の複写 */
/* 記録の語数を表す。0 は spawn (500) の 4 語，1 は spawn2 (501) の
 * 5 語 (err つき)，2 は spawn3 (504) の 6 語 (err と envp つき)，
 * 3 は spawn4 (506) の 7 語 (err と envp と flags つき) である */
static int spawnerr;

/* つなぎ替えの名前 nm を出力として開き，項目番号を返す。追記でなければ
 * 切り詰める。位置は *pos に返す (追記なら終わり，そうでなければ 0) */
static int openout(char *nm, int app, int *pos) {
  int e;
  e = sfsfind(nm);
  if (e < 0) {
    e = sfsnew(nm);
    if (e < 0) return 0 - ENOMEM;
    *pos = 0;
    return e;
  }
  if (app) {
    *pos = (int)ld4(ent(e) + E_LEN);
    return e;
  }
  st4(ent(e) + E_LEN, 0);                       /* 切詰め */
  touchent(e);
  *pos = 0;
  return e;
}

/* 子に継がせる fd k の記述。参照を 1 つ増やす。閉じていれば -1 */
static int inherit(int k) {
  int d;
  d = fdd[k];
  if (d >= 0) odref[d] = odref[d] + 1;
  return d;
}

int sys_spawn(unsigned sa) {
  unsigned *tf;
  char path[PATHMAX + 1];
  char name[PATHMAX + 1];
  unsigned argvp;
  unsigned p;
  int ci;
  int ie;
  int oe;
  int opos;
  int ee;
  int epos;
  int fl;
  int sf0;
  int sf1;
  int sf2;
  int i;
  int n;
  unsigned b;
  unsigned imgsz;
  unsigned psp;
  unsigned stksz;
  unsigned entry;

  tf = (unsigned *)TFA;
  if (depth >= MAXDEP) return 0 - ENOMEM;
  if (cpystr(path, ld4(sa), PATHMAX + 1) < 0) return 0 - E2BIG;
  ci = sfsfind(path);
  if (ci < 0) return 0 - ENOENT;
  /* 親を壊す前に，載せられる ELF であることを確かめる。elfok が通れば
   * 後段の loadelf は失敗しない */
  if (!elfok(ci)) return 0 - ENOEXEC;

  /* 退避領域が足りるかも先に検べる。つなぎ替えの解決は出力ファイルを
   * 切り詰めるので，その前に「起動できない」と判る失敗は済ませておく
   * (kernel13 は切詰めの後で ENOMEM を返し，起動しないのに出力ファイル
   * だけが空になった。#49) */
  imgsz = (ubrk - UBASE + 3) / 4 * 4;
  psp = tf[1] / 4 * 4;
  stksz = USP - psp;
  /* 引き算の向きに注意 (第 29 世代)。左辺を足し上げると 32 bit を回り込む */
  if (imgsz + stksz + 304 > SAVETOP - savecur) return 0 - ENOMEM;
  /* 記述の表の空きも同じく先に見る。新しく作るのは 3 つまでである */
  n = 0;
  for (i = 0; i < NOD; i++) if (odref[i] == 0) n = n + 1;
  if (n < 3) return 0 - ENOMEM;
  fl = 0;
  if (spawnerr == 3) fl = (int)ld4(sa + 24);

  /* 引数をカーネル側へ写す。argv が 0 なら {path} 相当 */
  argvp = ld4(sa + 4);
  kargc = 0;
  n = 0;
  if (argvp == 0) {
    kargo[0] = 0;
    for (i = 0; path[i]; i++) kargs[i] = path[i];
    kargs[i] = 0;
    kargc = 1;
    n = i + 1;
  } else {
    for (;;) {
      p = ld4(argvp + kargc * 4);
      if (p == 0) break;
      /* **溢れたら黙って捨てず落とす。** kernel22 はここが
       * while (kargc < 8) で，9 語目から先を捨てて 0 を返していた */
      if (kargc >= NARGV) return 0 - E2BIG;
      kargo[kargc] = n;
      i = cpystr(kargs + n, p, NARGS - 1 - n);
      if (i < 0) return 0 - E2BIG;
      n = n + i + 1;
      kargc = kargc + 1;
    }
    if (kargc == 0) return 0 - EINVAL;
  }

  /* 環境を写す (kernel31)。spawn3 (504) は 6 語目の envp を使い，0 なら
   * 500 / 501 と同じく呼んだプロセスが受け取った環境を引き継ぐ。
   * 500 / 501 の記録は 6 語目を持たないので**読んではいけない** */
  p = 0;
  if (spawnerr >= 2) p = ld4(sa + 20);
  n = copyenv(p, n);
  if (n < 0) return n;

  /* つなぎ替えの解決 (kernel32)。名前が 0 の fd は親と同じ記述を指す
   * (位置を共有する)。名前があれば開いて新しい記述を積む。
   * 入力の名前は出力を切り詰める前に引く (無ければ何も変えずに落ちる) */
  ie = -1;
  p = ld4(sa + 8);
  if (p != 0) {
    if (cpystr(name, p, PATHMAX + 1) < 0) return 0 - E2BIG;
    ie = sfsfind(name);
    if (ie < 0) return 0 - ENOENT;
  }
  oe = -1;
  opos = 0;
  p = ld4(sa + 12);
  if (p != 0) {
    if (cpystr(name, p, PATHMAX + 1) < 0) return 0 - E2BIG;
    oe = openout(name, fl & SP_OAPP, &opos);
    if (oe < 0) return oe;
  }
  /* 標準エラー。spawn2 (501) 以降のときだけ 5 語目を見る。
   * spawn (500) は記録が 4 語なので**読んではいけない** (後ろは別のもので
   * ある)。名前を写せないときは kernel31 と同じく継ぐ */
  ee = -1;
  epos = 0;
  if (spawnerr) {
    p = ld4(sa + 16);
    if (p != 0 && cpystr(name, p, PATHMAX + 1) >= 0) {
      ee = openout(name, fl & SP_EAPP, &epos);
      if (ee < 0) return ee;
    }
  }
  /* ここから先は失敗しない。子の fd 0〜2 の記述を決める */
  if (ie >= 0) sf0 = odnew(ie, 0, 0);
  else sf0 = inherit(0);
  if (oe >= 0) sf1 = odnew(oe, opos, (fl & SP_OAPP) != 0);
  else if (fl & SP_O2) sf1 = inherit(2);
  else sf1 = inherit(1);
  if (ee >= 0) sf2 = odnew(ee, epos, (fl & SP_EAPP) != 0);
  else if (fl & SP_E1) sf2 = inherit(1);
  else sf2 = inherit(2);

  /* 親を退避する (大きさと空きは検査済み) */
  b = savecur;
  sbase[depth] = b;
  wcopy(b, TFA, 132);
  /* 親の fd の参照は，退避している間も数えたままにする */
  for (i = 0; i < NFD; i++) st4(b + 132 + i * 4, (unsigned)fdd[i]);
  st4(b + 276, ubrk);
  st4(b + 280, psp);
  st4(b + 284, imgsz);
  st4(b + 288, stksz);
  /* 作業ディレクトリも親のものへ戻す。子が chdir しても親は動かない
   * (Unix と同じ)。子は親の cwd を引き継いで始まる */
  st4(b + 292, (unsigned)cwd);
  st4(b + 296, 0);
  st4(b + 300, 0);
  wcopy(b + 304, UBASE, imgsz);
  wcopy(b + 304 + imgsz, psp, stksz);
  savecur = b + 304 + imgsz + stksz;
  depth = depth + 1;

  /* 子を配置する。ELF は検査済みなのでここでは失敗しない */
  entry = loadelf(ci);
  for (i = 0; i < 33; i++) tf[i] = 0;
  tf[1] = setupstack();
  tf[31] = entry;
  for (i = 3; i < NFD; i++) fdd[i] = -1;
  fdd[0] = sf0;
  fdd[1] = sf1;
  fdd[2] = sf2;
  pidlast = pidlast + 1;
  pidof[depth] = pidlast;
  return 0;
}

/* 子の exit。親を復元し，親の a0 へ渡す終了コードを返す */
int spexit(int code) {
  unsigned b;
  unsigned imgsz;
  unsigned psp;
  unsigned stksz;
  int i;
  depth = depth - 1;
  b = sbase[depth];
  wcopy(TFA, b, 132);
  /* 子が開いたままの fd を閉じ，親の fd へ戻す。親と共有していた記述は
   * 参照が残るので，子が進めた位置が親に残る (kernel32) */
  for (i = 0; i < NFD; i++) {
    if (fdd[i] >= 0) odput(fdd[i]);
    fdd[i] = -1;
  }
  for (i = 0; i < NFD; i++) fdd[i] = (int)ld4(b + 132 + i * 4);
  ubrk = ld4(b + 276);
  psp = ld4(b + 280);
  imgsz = ld4(b + 284);
  stksz = ld4(b + 288);
  cwd = (int)ld4(b + 292);
  wcopy(UBASE, b + 304, imgsz);
  wcopy(psp, b + 304 + imgsz, stksz);
  savecur = b;
  return code & 255;
}

/* ---- トラップ ---- */

/* トラップフレーム: tf[0]=x1 ... tf[30]=x31, tf[31]=mepc, tf[32]=mcause */
int ktrap(void) {
  unsigned *tf;
  unsigned n;
  int r;
  int d0;                       /* 入ったときの深さ */
  unsigned el;                  /* 入った時刻 */
  unsigned eh;
  unsigned xl;                  /* 出る時刻 */
  unsigned xh;
  unsigned dl;
  unsigned dh;
  tf = (unsigned *)TFA;
  if (tf[32] != 8) {            /* U モードからの ecall 以外は想定外 */
    /* 原因と PC を出して停止する。mcause の意味は RISC-V 特権仕様の表
     * (1 = 命令アクセス例外, 2 = 不正命令, 5 = ロード, 7 = ストア)。
     * 続けて ra (x1) を出す (kernel28)。関数の入口近くで落ちたときは
     * 呼び手の戻り先を指すので，GCC の cc1 のような大きなプログラムで
     * どこから呼ばれたかを辿れる */
    putc('!');
    phex(tf[32]);
    putc(' ');
    phex(tf[31]);
    putc(' ');
    phex(tf[0]);
    putc('\n');
    exit(9);
  }
  tf[31] = tf[31] + 4;          /* ecall の次から再開する */
  /* 入った時刻。前回出てからの時間はこのプロセスが U モードで使った */
  d0 = depth;
  rtcnow(&el, &eh);
  sub64(el, eh, tlastl, tlasth, &dl, &dh);
  add64(&tul[d0], &tuh[d0], dl, dh);
  n = tf[16];                   /* a7 = 番号 */
  r = 0;
  if (n == SYS_WRITE) r = sys_write((int)tf[9], tf[10], (int)tf[11]);
  else if (n == SYS_READ) r = sys_read((int)tf[9], tf[10], (int)tf[11]);
  else if (n == SYS_OPENAT) r = sys_openat((int)tf[9], tf[10], (int)tf[11]);
  else if (n == SYS_CLOSE) r = sys_close((int)tf[9]);
  else if (n == SYS_DUP) r = sys_dup((int)tf[9]);
  else if (n == SYS_DUP3) r = sys_dup3((int)tf[9], (int)tf[10]);
  else if (n == SYS_LSEEK) r = sys_lseek((int)tf[9], (int)tf[10], (int)tf[11]);
  else if (n == SYS_BRK) r = (int)sys_brk(tf[9]);
  else if (n == SYS_SPAWN) { spawnerr = 0; r = sys_spawn(tf[9]); }
  else if (n == SYS_SPAWN2) { spawnerr = 1; r = sys_spawn(tf[9]); spawnerr = 0; }
  else if (n == SYS_SPAWN3) { spawnerr = 2; r = sys_spawn(tf[9]); spawnerr = 0; }
  else if (n == SYS_SPAWN4) { spawnerr = 3; r = sys_spawn(tf[9]); spawnerr = 0; }
  else if (n == SYS_GETPID) r = pidof[depth];
  else if (n == SYS_GETENVP) r = (int)sys_getenvp();
  else if (n == SYS_GETDENTS) r = sys_getdents64((int)tf[9], tf[10], (int)tf[11]);
  else if (n == SYS_MKDIRAT) r = sys_mkdirat((int)tf[9], tf[10], (int)tf[11]);
  else if (n == SYS_UNLINKAT) r = sys_unlinkat((int)tf[9], tf[10], (int)tf[11]);
  else if (n == SYS_RENAME) r = sys_rename(tf[9], tf[10]);
  else if (n == SYS_CHDIR) r = sys_chdir(tf[9]);
  else if (n == SYS_GETCWD) r = sys_getcwd(tf[9], (int)tf[10]);
  else if (n == SYS_STATAT) r = sys_statat((int)tf[9], tf[10], tf[11]);
  else if (n == SYS_STATAT2) r = sys_statat2((int)tf[9], tf[10], tf[11]);
  else if (n == SYS_FSTAT2) r = sys_fstat2((int)tf[9], tf[10]);
  else if (n == SYS_TIMES) r = sys_times(tf[9]);
  else if (n == SYS_EXIT) {
    if (depth > 0) r = spexit((int)tf[9]);      /* 子の終わり。親へ戻る */
    else exit((int)tf[9]);
  }
  else r = 0 - ENOSYS;
  tf[9] = (unsigned)r;          /* a0 = 結果 (spawn 直後は子の a0。未使用) */

  /* 出る時刻。入ってからの時間は**入ったときのプロセス**の stime である
   * (spawn でも exit でも，処理したのは呼んだ側の syscall である) */
  rtcnow(&xl, &xh);
  sub64(xl, xh, el, eh, &dl, &dh);
  add64(&tsl[d0], &tsh[d0], dl, dh);
  if (depth < d0) tfold(d0, depth);     /* 子が終わった */
  else if (depth > d0) tclear(depth);   /* 子が始まった */
  tlastl = xl;
  tlasth = xh;
  return 0;
}

/* ---- 起動 ---- */

int main(void) {
  unsigned *tf;
  unsigned entry;
  int i;
  int b;
  int n;
  int used;
  unsigned isz;
  char name[64];

  if (ld4(SFSA) != 0x34736673) {        /* 'sfs4' */
    putc('?');
    putc('\n');
    return 1;
  }
  /* ウィンドウに入らないイメージは載せない。引き算の向きに注意 ---
   * SFSA + 大きさ で比べると 32 bit を回り込んで通ってしまう。
   * 両辺を unsigned に揃えるのは，符号つきで比べると 2^31 以上の
   * でたらめな大きさが負数になって通り抜けるからである */
  isz = ld4(SFSA + 4);
  if (isz > (unsigned)SFSSZ) {
    putc('S');
    putc('\n');
    return 1;
  }
  tblo = (int)ld4(SFSA + 8);
  tbln = (int)ld4(SFSA + 12);
  for (i = 0; i < NFD; i++) fdd[i] = -1;
  cwd = 0;                              /* 起動時の作業ディレクトリはルート */
  /* 標準入出力は端末で始まる。3 つで 1 つの記述を共有する */
  for (i = 0; i < NOD; i++) odref[i] = 0;
  fdd[0] = odnew(-1, 0, 0);
  fdd[1] = fdd[0];
  fdd[2] = fdd[0];
  odref[fdd[0]] = 3;
  depth = 0;
  pidof[0] = 1;
  pidlast = 1;
  savecur = SAVEA;
  /* 時間の計上 (第 27 世代)。全段を 0 にし，起動時刻を記録する。
   * 大域変数が 0 で始まることには頼らない */
  for (i = 0; i <= MAXDEP; i++) tclear(i);
  rtcnow(&tbootl, &tbooth);
  mknull();                             /* /dev/null (第 4 部の 3) */

  /* 起動するプログラムは sfs 内の boot に 1 行で書く。空白で区切り，
   * 引数として渡す (docs/stage013-tools.md 3.5) */
  b = sfsfind("boot");
  if (b < 0) { putc('B'); putc('\n'); return 1; }
  n = (int)ld4(ent(b) + E_LEN);
  if (n > 63) n = 63;
  for (i = 0; i < n; i++) name[i] = *(char *)(SFSA + ld4(ent(b) + E_OFF) + i);
  while (n > 0 && (name[n - 1] == '\n' || name[n - 1] == '\r')) n = n - 1;
  name[n] = 0;

  kargc = 0;
  kenvc = 0;                            /* 最初のプロセスの環境は空 */
  used = 0;
  i = 0;
  while (kargc < NARGV) {
    while (name[i] == ' ' || name[i] == '\t') i = i + 1;
    if (name[i] == 0) break;
    kargo[kargc] = used;
    while (name[i] != 0 && name[i] != ' ' && name[i] != '\t') {
      kargs[used] = name[i];
      used = used + 1;
      i = i + 1;
    }
    kargs[used] = 0;
    used = used + 1;
    kargc = kargc + 1;
  }
  if (kargc == 0) { putc('N'); putc('\n'); return 1; }

  i = sfsfind(kargs);                   /* 最初の語 (kargo[0] = 0) */
  if (i < 0) { putc('N'); putc('\n'); return 1; }
  entry = loadelf(i);
  if (entry == 0) { putc('L'); putc('\n'); return 1; }

  /* トラップフレームを仕立てて U モードへ渡す */
  tf = (unsigned *)TFA;
  for (i = 0; i < 33; i++) tf[i] = 0;
  tf[1] = setupstack();                 /* x2 = sp */
  tf[31] = entry;                       /* mepc */
  /* ここから先が最初のプロセスの utime になる */
  rtcnow(&tlastl, &tlasth);
  urun();
  return 0;
}
