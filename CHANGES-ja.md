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
