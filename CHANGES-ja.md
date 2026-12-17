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
