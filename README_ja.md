# WhateverXe-Enhanced

[English](README.md) · [Português (Brasil)](README.pt-BR.md)

**Intel Xe-LP搭載Hackintoshで、より快適で信頼性の高いグラフィックス体験を目指します。**

[WhateverXe](https://github.com/b00t0x/WhateverXe)を基にした独立したオープンソースフォークです。

[![Download experimental E5](https://img.shields.io/badge/Download-E5%20experimental-blue?style=for-the-badge)](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5)

## 特長

- **画質:** 一部の開発版では、基準機のグラデーションと色の段差の改善を観察しました。
- **操作感:** ウィンドウ移動やアニメーションの引っかかりを減らすことを目標としています。
- **信頼性:** 防御的な実装と実機での描画検証を重視します。
- **グラフィックス:** 基準機でMetal 2とHDMI映像を確認しました。

開発版の画質改善は、現在の公開E5にすべて含まれているわけではありません。

## 現在の状況

E5 0.8.6は試験版として公開中です。E1〜E6の成果を統合した最初の安定版v1.0.0は開発中です。停止、シャットダウン時の色異常、HDMI音声、長時間スリープ復帰、画面の乱れ、操作感は引き続き検証・改善の対象です。

## 対応機種と導入

主な基準機はAcer Aspire 5 A515-57（Core i5-12450H、Intel Xe-LP UHD）です。macOS SequoiaとTahoeで個別の試験を行いました。他の構成は個別の検証が必要です。

[試験版E5をダウンロード](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5) · [公開版一覧](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases)

選択した公開版の手順に従い、互換性のあるLiluとGraphicsを使用してください。起動可能なEFIバックアップを保持し、WhateverGreenとWhateverXeを併用しないでください。

## 技術情報・開発者向け

**[技術ガイドと開発計画 →](docs/TECHNICAL-GUIDE.ja.md)**

詳細な検証、ロードマップ、セキュリティと安定版の条件を確認できます。

[上流プロジェクト](https://github.com/b00t0x/WhateverXe) · [BSD-3-Clauseライセンス](LICENSE.txt) · [クレジット](docs/TECHNICAL-GUIDE.ja.md#ライセンスとクレジット)
