# WhateverXe-Enhanced — 技術ガイド

[← ホームへ](../README_ja.md)
[English](../README.md) · [Português (Brasil)](TECHNICAL-GUIDE.pt-BR.md)

Intel Xe-LP内蔵GPU向けの独立したWhateverXeフォークです。安定性、画質、性能、安全な開発および再現可能な検証を重視します。上流の[WhateverXe](https://github.com/b00t0x/WhateverXe)と比較し、実測で確認された改善のみを主張します。

現在の公開版は[E5 0.8.6（試験版）](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5)です。最初の安定版v1.0.0は開発目標であり、未公開・未認定です。E1〜E6の成果を一つの製品版に統合します。

## 開発計画

| モジュール | 内容 |
| --- | --- |
| 1.0.01 | E1〜E6の統合、既存修正の監査、基準構成の固定。 |
| 1.0.02 | GPUスケジューラー、CSB12、HWSP/MMIO、停止と復旧。 |
| 1.0.03 | シャットダウン時の赤いAppleロゴの原因調査と修正。 |
| 1.0.04 | 画面の乱れ、色、ディザリング、輝度、ICC、外部画面。 |
| 1.0.05 | ウィンドウ操作、フレーム間隔、遅延フレームと応答性。 |
| 1.0.06 | HDMI音声、EDID/ELD、実際の音声再生、再接続。 |
| 1.0.07 | 長時間スリープと復帰、HibernationFixupの比較調査。 |
| 1.0.08 | 周波数、RPS、RC6、DC5/DC6、電力と温度。 |
| 1.0.09 | Metal 2、画像・計算の出力確認、対応する動画処理。 |
| 1.0.10 | コード品質、静的解析、依存関係、セキュリティ、ファジング。 |
| 1.0.11 | ABI、UUID、SHA-256、SBOM、ビルドの由来、ロールバック。 |
| 1.0.12 | 自動試験と実機試験を完了し、一つの安定版を公開。 |

[詳細な英語版ロードマップ](TECHNICAL-GUIDE.md#roadmap-to-v100)に作業ブロック、終了条件、GitHub/GitLabでの独立検証とセキュリティ方針を記載しています。実機での証拠とCI・ホスト試験は区別します。

## 実機での観察と制限

Acer Aspire A515-57、i5-12450H、Xe-LP 8086:46A3、Sequoia 15.8.3とTahoe 26.7.3を別々に試験しました。Sequoiaでの歴史的なE4試験では計算・描画それぞれ20,000回の出力確認に成功しました。FPS測定ではなく、当時の正確なE4バイナリーUUIDは未確認です。TahoeでE6の一部構成の画質改善を観察しましたが、CSB12拒否と停止が再現され、HDMI音声や長時間スリープ復帰も未認定です。

[CI #322の基準ソース](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/e6/ci322-baseline)から選択的に修正を統合します。画質が悪化したCI #328を無条件に採用しません。

## 安定版の条件

既知の重大な再現可能な不具合の解決、実機での画面・音声・スリープ・描画・性能検証、必須CI成功、依存関係と成果物の由来・ハッシュ・復旧手段の確認が必要です。未達の場合は安定版として公開しません。将来の全ての不具合がないことを保証するものではありません。

## ダウンロードと対応範囲

[公開版一覧](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases)から対応する試験版と導入手順を確認してください。開発版を安定版として使用しないでください。起動可能なEFIバックアップを保持し、互換性のあるGraphicsとLiluを使用してください。上流の[対応範囲と既知の問題](https://github.com/b00t0x/WhateverXe)はEnhanced独自の認定結果ではありません。

## ライセンスとクレジット

WhateverXeはWhateverGreenの著作権表示とBSD-3-Clauseライセンスを継承しています。[LICENSE.txt](../LICENSE.txt)を参照してください。LiluとMacKernelSDKは別の依存コンポーネントです。

Xeグラフィックスの取り組みを公開している[JulioNectar/XPS13Plus](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe)に感謝します。同リポジトリのcompiler adapterとLLVM bridgeを、WhateverXe GraphicsのOS標準AIR変換の参考にしました。

内蔵パネルの対応では、[WhateverXe-RaptorLakeP](https://github.com/samranahmad09/WhateverXe-RaptorLakeP)、[X1Carbon-G11](https://github.com/dssoftx/Hackintosh-X1Carbon-G11-IrisXe-Tahoe)、XPS13Plus、[Linux i915の表示ソース](https://github.com/torvalds/linux/tree/v6.12/drivers/gpu/drm/i915/display)も、ハードウェアの挙動と実装の比較に参照しています。

eDPの起動引継ぎ・初期化の修正では、[ann0see](https://github.com/ann0see/WhateverXe/tree/522c0a1bd60b9beac66e00dfd7414823680639dd)、[belugaa-01](https://github.com/belugaa-01/WhateverXe-Patched)、[Thatisjigen](https://github.com/Thatisjigen/WhateverXe)、[zsz-of](https://github.com/zsz-of/WhateverXe)の報告とpatchも参照しています。

MiniBook Xの任意設定60 Hzのパネルタイミングには、[minibookx-ctlの表示ガイド](https://github.com/ishad0w/minibookx-ctl/blob/main/docs/guide/display.md)も参照しています。

表示復帰時のIRQ再設定とGGTT復元では[jkbuha/WhateverXe](https://github.com/jkbuha/WhateverXe)を参照しました。AUX輝度制御の調査では[JulioNectar](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe)も参照しています。VESA実装はLinux DRMのプロトコル上の事実に基づき、NootedGreenのコードはコピーしていません。
