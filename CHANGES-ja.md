# 修正内容 (2026-12-17)

## 直した不具合
- UEFI: `.inf` に `[Protocols]` がなかった / `ZeroMem` のライブラリ指定がなかった / EDK II にない `<string.h>` を使っていた / `.dsc` がなかった。`GM20B.inf` は最上位へ移動し、`GM20B.dsc` と `tools/build-uefi.sh` を追加。
- Windows: `<ntstrsafe.h>` の include 漏れ。ログ先の `C:` 固定をやめ、`gm20b_win_run()` の `log_path` 引数で指定できるようにした(NULL なら `\SystemRoot\GM20B.txt`)。
- Windows / Linux: GPU 通電中にレジスタのマッピングをしていた(Linux は失敗すると通電のまま終了)。通電前にまとめてマッピングするよう変更。
- Linux: 実行中の Ctrl-C などで通電のまま終了できた。実行中は SIGINT/SIGTERM/SIGHUP/SIGPIPE を無視。
- mmio モード: Falcon の準備待ちがタイムアウトすると未初期化の値をログに出していた。

## 追加
- 公開ヘッダに C++ 用の `extern "C"`、GitHub Actions のビルド定義。

## 確認したこと
- `make test` / `make template`、Linux 版(x86-64 と arm64)、UEFI 版のビルド。
- UEFI 版を QEMU で `go` 実行し、`WRONG_SOC` で止まることを確認。
- Windows 版は MinGW のヘッダで型チェックしただけ(MinGW にない関数が2つあり、WDK でのビルドは未確認)。

## 確認していないこと
- 実機での動作(どの版も未実行)。電源シーケンスと I2C の手順は変えていません。

ライセンスは元のまま(コアは MIT、`power/` `tools/` `platform/` `tests/` は GPL-2.0-only)です。

## 著者表記
- 各ソースファイルの先頭に、GM20B のダンプと実機ログの著者として steck0714 を追記。上流(NVIDIA など)の表記はそのままです。

## ライセンス対応 (2026-12-17)
- hekate の著作者 (naehrwert, CTCaer) の表記を `power/`、`platform/tegra_i2c.*`、`THIRD-PARTY.txt` に追加。
- 実行ファイルにソースとライセンスを添える `tools/package.sh` と `docs/DISTRIBUTING-ja.md` を追加し、Actions の成果物を `dist/` に変更。

## 点検と修正 (2026-12-17 追加)
- `.gitgnore` を `.gitignore` に直した(綴り間違いで `build/` などが無視されていなかった)。
- `Makefile` の `.PHONY` から存在しない `check-uefi-sources` を削除。
- `gm20b_falcon_exec`: DMEM のサイズ検査 `words * 4` が 2^30 語以上でオーバーフローして素通りしていたのを、割り算で比べる形に変更。
- `gm20b_tool_run`: 範囲外の `mode` を電源投入の前に `BAD_ARG` で拒否(Windows 版は呼び出し側の整数をそのまま渡すため)。
- `gm20b_status_name`: 名前表と enum の個数がずれたらコンパイルエラーになる検査を追加。
- `tools/build-uefi.sh` / `tools/package.sh`: 実行権限がなく README の手順どおりに起動できなかったので付与。引数がないときは使い方を表示。
- `tools/package.sh`: EDK II をリポジトリ内に置いた場合(CI)に `source.tar.gz` へ EDK II が丸ごと入るのを除外。`.gitignore` に `dist/` と `edk2/` を追加。
- `.github/workflows/build.yml` が README と上の記述にあるのに存在しなかったので追加。
- クレジット: `src/privring.c`(NVIDIA 2014)、`src/falcon.c`(NVIDIA 2016)、`tools/falcon_mmio.asm`(Red Hat 2011)に上流の著作権行を追加。`THIRD-PARTY.txt` 4 に Red Hat の MIT 表記を追加。上流の表記(nouveau 2件、hekate 3件、`com.fuc`)を実物と照合した。EDK II との併用の注意を `docs/LICENSING.md` と `docs/DISTRIBUTING-ja.md` に追記。

## 元の GpuPing(`winx-test` の `clean/gpuping`、`ba87bde`)との照合 (2026-12-17)
- 一致を確認: `ping_code`(20バイト)と `mmio_code`(108バイト)の機械語、電源・クロック・PMIC の定数、Falcon のオフセット、MMIO の対象レジスタ一覧、I2C の転送処理。移植で値が変わった箇所は無かった。
- `docs/PROVENANCE.md` の「全部新規に書いた」という記述を、実際の関係(GpuPing の再構成・一部は同一)に訂正。MIT 部分が作者自身の GpuPing コードの再ライセンスであること、元の履歴の作者が steck0714 と Claude だけであることを `docs/LICENSING.md` に追記。`GM20B.inf` などの表記が元(BSD-2-Clause-Patent)と違う点も追記。
- `src/privring.c`、`src/falcon.c`: NVIDIA の MIT 全文をファイル冒頭に埋め込み(元の `privring.c` と同じ形。ファイル単体で配っても表記が残る)。
- `THIRD-PARTY.txt`: 元の CREDITS にある出典(Switchroot nvgpu の `platform_gk20a_tegra.c`、`switch-l4t-platform-t210-nx`、hekate の HIDREV 判定)を追加。
- `dump` モード: PMC の +0x64 と +0x180〜0x1ff を読まない(元の GpuPing と同じ。実機で動いた読み方に合わせた)。
- `asm/falcon_ping.asm`: envytools のコミット(f102b82)を元どおり記載。

## 再点検と修正 (2026-12-17 追加 2)
- `gm20b_tool_run`: 通電後の BOOT_0 が GM20B の ID でなくても `RESULT: OK` になっていた。`NO_ANSWER` を返す。
- `gm20b_power_off`: 復元中の一時的な I2C エラー1回で、GPU レールが入ったまま終わることがあった。復元全体を最大3回試す。
- `gm20b_falcon_mmio`: Falcon 側プログラムは待ちがタイムアウトしたエントリも完了と数えるため、アクセスが通らなくても OK になった。`MMIO_CTRL` の bit31 が残っていれば失敗にする。
- UEFI / Windows: モードの検証より前にログを削除・上書きしていた(typo でハング時のログが消える)。検証を先にした。
- Linux: Ctrl-\ (SIGQUIT) で通電のまま終了、Ctrl-Z (SIGTSTP) で通電のまま停止できた。実行中は両方無視。
- 回帰テストを `tests/test_host.c` に追加(上の1〜3)。実機では未確認。

## 実機ログとの照合 (2026-12-17 追加 3)
- 参照: W4T-Windows-Drivers `winx-test` の `clean/gpuping/logs/20261213-erista`(GpuPing 0.7、7モード)。
- `dump`: PMC の存在しないレジスタは `0xBAD00200` を返すのに `0xbadf` しか見ておらず、値として出力してエラー 0 件と数えていた。`0xbad0xxxx` もエラー扱いにした。
- `gm20b_falcon_exec`: 実機では開始前から `UC_CTRL=0x10`(停止)なので、OK は実行の証明にならないことをヘッダに明記。
- テストに実機の値を追加: 電源 ON/OFF(GPU クロックが最初から ON)、開始前から停止状態の Falcon、`0xBAD00200` の dump。

## GpuPing 0.8 の実機ログとの照合 (2026-12-19)
- 参照: 実機の GpuPing 0.8 ログ 7 本(`dry` / `go` / `info` / `falcon` / `dump` / `fecs` / `ring`、Erista、**2026-12-19 に取得**。0.7 の記録は 2026-12-13)。`logs/20261219-erista-0.8/` に保存した。同じ個体(2026-12-13 の 0.7 と 2026-12-19 の 0.8 は同じ Switch)。`mmio` のログはまだ無い。
- 照合した結果、電源の各ステップの値(`0xB0C1`、`0xBF`、`0x09`、`0x02070000`、`0x21000000`、`0x01000000`)、`BOOT_0=0x12B000A1`、`PMC_ENABLE=0xC0012020`、PTOP 6 件、Falcon の CAPS(PMU `0x400CC060` / FECS `0x20202060` / GPCCS `0x20101838`)、リング初期化の書き込み値、復元ステージ 7 は、コードと、0.7(2026-12-13)から取ってリポジトリに記録してある値のどれとも一致した。0.7 のログそのものは見ていない。コードの値は変えていない。
- 0.8 でも PMC ブロックの `error reads in block` は 0 のままで、`0xBAD00200` を数えていないことを確認(出力された 206 行が `0xBAD00200`)。`docs/STATUS.md` を「0.7 と 0.8」に直した。
- `docs/STATUS.md`: `dump` のエラー数(PMU 342 / FECS 223 / GPCCS 223)、リング初期化後の `0x120058 = 0`、`PMC_ENABLE` が `0xC0012020` に戻ることを追記。
- `tests/test_host.c`: 偽ハードに GPCCS を追加し、リング初期化前は応答しないようにした。`fecs` モードが `FALCON_DID_NOT_RUN`、`ring` モードが `OK`(どちらも電源と `PMC_ENABLE` が元に戻る)になることを、0.8 のログどおりに確認する回帰テストを追加。`dump` の飛ばし読み(+0x64 と +0x180〜0x1ff)を除くと 256 − 33 = 223 になる件数もテストに追加。
- 実機では未実行。上のテストは偽ハードでの手順の確認だけ。
- `gm20b_tool_run`: `dry` が成功したとき `RESULT: OK` と出力していた(何も実行していないのに OK と読める)。0.8 のログ(`1-dry.txt`)と同じ `RESULT: CHECKS_PASSED (dry run)` を出す。戻り値は `GM20B_OK` のまま。
- `gm20b_falcon_exec`: 開始直後は UC_CTRL が開始前の「停止」ビットのままのことがある(実機で開始前から `0x10`)ので、長く動くプログラム(`mmio` モード)の完了を待たずに結果を読むおそれがあった。開始後に停止ビットが落ちるのを最大 100 µs 待ってから完了待ちに入る。20 バイトの ping は従来どおり(待ち時間が増えるだけ)。長く動くプログラムでの実機確認はまだ。
- `README.md` のレイアウト表に `logs/` を追加。
- 静的解析(`gcc -fanalyzer -Wconversion -Wshadow` など)と ASan/UBSan 付きテストで、他の指摘は出なかった。EDK II のタグ `edk2-stable202611` が実在することも確認。

## GpuPing 0.9 の実機ログ(mmio / survey)の反映 (2026-12-19 追加)
- 参照: `logs/20261219-erista-0.9/`(Erista、9 モード。`mmio` と `survey` は初めて取れたログ)。消えていた `logs/20261219-erista-0.8` への STATUS.md のリンクを 0.9 に直した。
- `mmio` の読み取り先を 0.9 と同じにした(FECS 13 件、GPCCS 6 件。PTIMER、PMC_ENABLE、PGRAPH の `0x400100` / `0x400500` を追加)。Falcon が `0xBADFxxxx` を返した読みには `(error value: not reachable from this Falcon)` を付ける。
- 新モード `survey`(読み取りのみ。ring の後、0.9 と同じブロック表を走査し、`PMC_ENABLE` を最後に戻す)を追加。UEFI / Linux / Windows / テンプレートの usage と範囲検査も更新。
- `docs/STATUS.md`: `mmio` と `survey` で分かったこと(GR は Falcon から読み書きできる、GR の外は Falcon からは `0xBADF1100`、PFB/MC・CE・FBPA は読めない、PRAMIN は全部 `0xFFFFFFFF`)を追記し、次の候補を更新。
- テスト: モード名、survey(電源と PMC_ENABLE が戻る)、範囲外のモード、mmio の件数(13 + 6)。偽ハードの GPCCS の CAPS を実機の値にした。実機で動かしたのは GpuPing 0.9 で、このリポジトリのコードは未実行。

## GpuPing 0.9.2 / 0.9.3 の反映 (2026-12-20 追加)
- 参照: W4T-Windows-Drivers `clean/gpuping/` の 0.9.1〜0.9.3。実機ログは `logs/20261220-erista-0.9.2/`(9 本、`soc` は完走)と `logs/20261220-erista-0.9.1-soc-froze/`(Host1x を先頭から読んで固まったログ)。
- `mmio`: 項目を FECS 16 / GPCCS 9 に(0.9.2 で実機完走、Falcon 経由とホストで一致)。`survey`: PBDMA(PFIFO 有効)、PFB MMU、TPC1、PGRAPH の続き等のブロックと 10 ms / 100 ms の PTIMER を追加。
- 新モード `soc`(読み取りのみ、GPU は起動しない)。電源・クロック・リセットが揃ったユニットだけ、1 レジスタずつ読む前にログ。Host1x は状態のみ+同期レジスタ 9 か所の単独読み。
  実機で動いたのは表示 A / DSI と Host1x 状態のみ。表示 B / DSI-B / VIC / NVDEC / NVJPG / SOR と Host1x 単独読みは **未実行**。
- Linux / Windows の移植: `soc` 用の MMIO 窓を追加(任意扱い。マップできなければ 0xffffffff 読みで他モードは影響なし)。MC 窓が付いたので、`survey` の MC flush 行も初めて実値になる(以前は窓外で 0xffffffff)。
- テスト: soc の電源・クロック・リセット判定(止まっているユニットを読まない)を偽ハードで確認。判定を壊すと失敗することも確認。ホストテスト、ASan/UBSan、arm64 クロス、UEFI ビルドは通過。実機は未実行。

## GpuPing 0.9.3 の実機ログの反映 (2026-12-25 追加)
- 参照: `logs/20261225-erista-0.9.3/`(10 本。`soc` は SOR0 の最初のレジスタ `0x54540000` で固まったログ)。
- `soc`: SOR0 / SOR1 を状態のみに(ゲート 0x110 を通っても固まった。Host1x に続く 2 例目)。テストは「SOR0 を読むと落ちる」ことを確認済み。
- `mmio`: FECS 20 / GPCCS 13 項目(Falcon 経由の値はホストと、エラー値も含めて一致)。`survey`: `0x405000` `0x410000` `0x501000` `0x503000`、CE2、他 Falcon の探索(`probe`)、CE0/1/2 の PMC_ENABLE 試験(`ce`)を追加。CE2 の bit 21 は立つが読みはエラー、CE0/1 の bit 6/7 は立たない。
- PTIMER は 614.4 MHz(ARM タイマーとの比較、W4T 側の測定)。PRAMIN 窓の試験は W4T の GpuPing のみ(このライブラリには ARM タイマーとテストページの口が無いので未移植)。
- ホストテスト、ASan/UBSan を通過。実機は未実行。

## MC エラー記録の読み直し (2026-12-25)
- 0.9.1〜0.9.3 の `soc` ログの `0x70019008 = 0x20000058` は、Linux の定義では GPU の読み出し(`gpusrd`)の EMEM デコードエラー、アドレス 0。GPU の読みは MC まで届いていると読める(記録された時期は不明)。`docs/STATUS.md` に追記。
- 切り分け用の `mc` モードは W4T の GpuPing 0.9.5 に追加(実機未実行)。このライブラリへは結果を見てから移植する。

## 2026-12-25 GpuPing 0.9.3 の別の回の実機ログ
- `logs/20261225-erista-0.9.3-b/` を追加(前の回と違いがあった 4 本)。
- この回は PRAMIN 窓で RAM の読み書きが成功(16/16)。前の回は 0/16。原因は不明で、`docs/STATUS.md` に両方を記録。
- コードは変えていません。

## 2026-12-25 GpuPing 0.9.5 の実機ログ
- `logs/20261225-erista-0.9.5/` に 11 本を追加し、`docs/STATUS.md` に結果を記録。コードは変えていません。

## 2026-12-25 PRAMIN 失敗の原因（GpuPing 0.9.6c）
- これまでの PRAMIN の失敗は、GpuPing のキャッシュ書き戻し漏れ（MdePkg の AArch64 `BaseCacheMaintenanceLib` が空実装）。修正版では 10 ページすべて 16/16。
- `docs/STATUS.md` に記録。このライブラリのコードは変えていません。GpuPing 0.9.7 は実機未確認。
