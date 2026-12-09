# WhateverXe-Enhanced

[English](README.md) · [Português (Brasil)](README.pt-BR.md)

**Intel Xe-LP搭載Hackintoshで、より快適で信頼性の高いグラフィックス体験を目指します。**

[WhateverXe](https://github.com/b00t0x/WhateverXe)を基にした独立したオープンソースフォークです。

[![Download CI739 Community Preview](https://img.shields.io/badge/Download-CI739%20Preview-blue?style=for-the-badge)](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/enhanced-ci739-preview)

![WhateverXe-Enhanced — project concept](docs/images/WhateverXe-pagina-inicial.png)

*プロジェクトのコンセプト画像（ポルトガル語）です。実際のサイトのスクリーンショットではありません。公開試験版はCI739で、CI741は別の開発候補です。*

## 新機能 — CI739 Community Preview

**WhateverXe-Enhanced 0.8.7 · 公開試験版。** CI486以降のEnhanced開発と上流0.8.7の選択した修正を統合しました。

| 分野 | 試験版の内容 |
| --- | --- |
| 画質 | パネルに応じたディザリングと表示保護。従来の短時間試験では主観的な改善を報告。 |
| 操作感・HiDPI | Display13のスケーリング、MBUS、CDCLK、watermark修正。 |
| 安定性 | CSB・送信履歴の制限、GGTT、RPSとscanoutの検証。 |
| Safari/WebGL | Graphics 0.4.6のCS依存ファイルを限定的に許可。WebGL 2の実機検証は未完了。 |
| 動画 | 対応Tahoe構成で任意のH.264 SurfacePitch試験修正。 |
| 診断 | メモリ収集の制限とcallback遅延測定の改善。性能向上の証明ではありません。 |

**[CI739をダウンロード](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/enhanced-ci739-preview)** · [CI739](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48184776050) · [Engineering Quality #668](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48184780733) · [復旧用CI486](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-ci486)

CI741のForceWake CCS0は含まれず、[PR #75](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/75)で検証中です。高度なMetalの研究は停止中です。長時間安定性、スリープ、HDMI音声、実機性能は未認定です。このビルドの光学測定、FPS、省電力向上は未確認です。

## 画質：グラデーション、色、透明効果

![Illustrative comparison of gradients, colors and transparency](docs/images/WhateverXe-degrades-cores.png)

*画質改善の目標を示す生成イラストです。実測による比較画像ではなく、結果はハードウェアや設定により異なります。*

## 対応範囲

対象は一部のIntel Xe-LP内蔵GPUです。以下はE5の上流参照情報であり、Enhanced v1.0.0独自の認定結果ではありません。

| GPUファミリー | 上流での状況 |
| --- | --- |
| Tiger Lake-U（48/80 EU）、Alder Lake-N（16/24 EU）、Twin Lake（32 EU）、Alder Lake-H（96 EU）、Alder Lake-S（UHD 770）、Raptor Lake-U（48 EU） | 実機確認済み構成 |
| 対応IDのその他のTiger Lake-U/H35/H45、Alder Lake-N/Twin Lake、Alder Lake-H/P/U/S/HX、Raptor Lake-H/P/U/S/HX | 動作を期待できるが実機未検証 |
| Rocket Lake-S | 表示制御の追加実装が必要 |
| Xe-LPG（Meteor Lakeを含む）、Xe2以降 | 対応予定なし |

[対応macOS・GPU](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README_ja.md#対応範囲) · [確認済み機能と既知の問題](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README_ja.md#動作確認済みの機能と既知の問題) · [デバイス選択](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/docs/device-selection.md)

**MIPI DSI（試験的）:** 上流の対応範囲は、検証済みのGPD MicroPC 2およびCHUWI MiniBook X N100/U300の内蔵パネルに限ります。他の機器での動作を期待しないでください。[試験版の対応情報](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README_ja.md#動作確認済みの機能と既知の問題)を参照してください。

HDMI音声、長時間スリープ復帰と操作の安定性は引き続き検証対象です。

## ダウンロードと導入

[CI739試験版をダウンロード](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/enhanced-ci739-preview) · [公開版一覧](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases)

OpenCore、Lilu 1.7.2以降、[WhateverXe Graphics 0.4.6](https://github.com/b00t0x/WhateverXe-Graphics/releases/tag/v0.4.6)、AMFIAnchorとInjectorが必要です。選択した公開版の[導入手順](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README_ja.md#インストール)と[設定](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README_ja.md#設定)を確認してください。起動可能なEFIバックアップを保持し、WhateverGreenとWhateverXeを併用しないでください。AMFIは有効に保ちます。

## 愛好家向け

[デバイス一覧](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/docs/device-selection.md)でPCI IDを確認し、RELEASEとSHA256SUMSを確認してください。復旧可能なEFIを保持し、画面の乱れや停止があれば元に戻してください。[Issues](https://github.com/rodrigosalesf/WhateverXe-Enhanced/issues)への報告にはビルド、OS、GPU、再現手順、匿名化したログを添えてください。

<details>
<summary>開発候補のイメージ — CI741</summary>

![CI741 development candidate artwork](docs/images/WhateverXe-banner-release.png)

*CI741開発候補のイメージであり、公開版CI739ではありません。ForceWake CCS0と実機検証は継続中です。*

</details>

## 開発者向け

**[技術ガイドと開発計画 →](docs/TECHNICAL-GUIDE.ja.md)**

詳細な検証、ロードマップ、セキュリティと安定版の条件を確認できます。

<details>
<summary>ビルドとテスト（開発者向け）</summary>

ホームページのブランチではなく、[CI739ソースタグ](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/enhanced-ci739-preview)を使用します。macOS、Xcode Command Line Tools、Python 3.9以上、MacKernelSDK、Lilu 1.7.2開発用ヘッダー／ライブラリが必要です。

```sh
python3 tools/build.py --release
python3 tools/test.py
```

[詳細なビルド手順](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README_ja.md#ビルドとテスト) · [テスト契約](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/tests/README.md)

</details>

## SAST Tools

[PVS-Studio](https://pvs-studio.com/en/pvs-studio/?utm_source=website&utm_medium=github&utm_campaign=open_source) - static code analyzer for Enterprise (C, C++, C#, Go, and Java) and Web (JS and TS) development.

[上流プロジェクト](https://github.com/b00t0x/WhateverXe) · [BSD-3-Clauseライセンス](LICENSE.txt) · [クレジット](docs/TECHNICAL-GUIDE.ja.md#ライセンスとクレジット)
