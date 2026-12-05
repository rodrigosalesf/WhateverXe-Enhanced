# WhateverXe-Enhanced

> **E6統合状況（2026年12月4日）:** 基準機Acer Aspire A515-57でCI #591の初期実機検証をST1設定で実施し、通常の操作感を確認しました。長時間の安定性は観察中です。公開ダウンロードは引き続き試験版E5であり、安定版の公開ではありません。[検証結果と制限事項](docs/E6-CI591-QUALIFICATION.md)。

[English](README.md) · [Português (Brasil)](README.pt-BR.md)

**Intel Xe-LP搭載Hackintoshで、より快適で信頼性の高いグラフィックス体験を目指します。**

[WhateverXe](https://github.com/b00t0x/WhateverXe)を基にした独立したオープンソースフォークです。

[![Download experimental E5](https://img.shields.io/badge/Download-E5%20experimental-blue?style=for-the-badge)](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5)

## 特長

- **画質:** グラデーションを滑らかにし、色の段差を軽減することを目標とします。
- **操作感:** ウィンドウ移動やアニメーションの引っかかりを減らすことを目標としています。
- **信頼性:** 防御的な実装と実機での描画検証を重視します。
- **グラフィックス:** 対応構成でMetal 2とHDMI映像を目指します。

E6の画質開発は、現在の公開E5にすべて含まれているわけではありません。

## 現在の状況

E5 0.8.6は試験版として公開中です。E1〜E6の成果を統合した最初の安定版v1.0.0は開発中です。停止、シャットダウン時の色異常、HDMI音声、長時間スリープ復帰、画面の乱れ、操作感は引き続き検証・改善の対象です。

## 対応範囲

対象は一部のIntel Xe-LP内蔵GPUです。以下はE5の上流参照情報であり、Enhanced v1.0.0独自の認定結果ではありません。

| GPUファミリー | 上流での状況 |
| --- | --- |
| Tiger Lake-U（48/80 EU）、Alder Lake-N（16/24 EU）、Twin Lake（32 EU）、Alder Lake-H（96 EU）、Alder Lake-S（UHD 770）、Raptor Lake-U（48 EU） | 実機確認済み構成 |
| 対応IDのその他のTiger Lake-U/H35/H45、Alder Lake-N/Twin Lake、Alder Lake-H/P/U/S/HX、Raptor Lake-H/P/U/S/HX | 動作を期待できるが実機未検証 |
| Rocket Lake-S | 表示制御の追加実装が必要 |
| Xe-LPG（Meteor Lakeを含む）、Xe2以降 | 対応予定なし |

[対応macOS・GPU](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/README_ja.md#対応範囲) · [確認済み機能と既知の問題](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/README_ja.md#動作確認済みの機能と既知の問題) · [デバイス選択](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/docs/device-selection.md)

**MIPI DSI（試験的）:** 上流の対応範囲は、検証済みのGPD MicroPC 2およびCHUWI MiniBook X N100/U300の内蔵パネルに限ります。他の機器での動作を期待しないでください。[E5の対応情報](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/README_ja.md#動作確認済みの機能と既知の問題)を参照してください。

HDMI音声、長時間スリープ復帰と操作の安定性は引き続き検証対象です。

## ダウンロードと導入

[試験版E5をダウンロード](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5) · [公開版一覧](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases)

OpenCore、Lilu 1.7.2以降、互換性のあるWhateverXe Graphics、AMFIAnchorとInjectorが必要です。選択した公開版の[導入手順](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/README_ja.md#インストール)と[設定](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/README_ja.md#設定)を確認してください。起動可能なEFIバックアップを保持し、WhateverGreenとWhateverXeを併用しないでください。AMFIは有効に保ちます。

## 技術情報・開発者向け

**[技術ガイドと開発計画 →](docs/TECHNICAL-GUIDE.ja.md)**

詳細な検証、ロードマップ、セキュリティと安定版の条件を確認できます。

<details>
<summary>ビルドとテスト（開発者向け）</summary>

公開E5のソースは[E5ソースタグ](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/v0.8.6-enhanced-e5)を参照してください。統合開発ソースの詳細は[ドライバー資料](README.driver.ja.md)を参照してください。macOS、Xcode Command Line Tools、Python 3.9以上、MacKernelSDK、Lilu 1.7.2開発用ヘッダー／ライブラリが必要です。

```sh
python3 tools/build.py --release
python3 tools/test.py
```

[詳細なビルド手順](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/README_ja.md#ビルドとテスト) · [テスト契約](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/tests/README.md)

</details>

## SAST Tools

[PVS-Studio](https://pvs-studio.com/en/pvs-studio/?utm_source=website&utm_medium=github&utm_campaign=open_source) - static code analyzer for Enterprise (C, C++, C#, Go, and Java) and Web (JS and TS) development.

[上流プロジェクト](https://github.com/b00t0x/WhateverXe) · [BSD-3-Clauseライセンス](LICENSE.txt) · [クレジット](docs/TECHNICAL-GUIDE.ja.md#ライセンスとクレジット)
