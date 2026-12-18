# WhateverXe-Enhanced — 技術ガイド

[← ホームへ](../README_ja.md)
[English](../README.md) · [Português (Brasil)](TECHNICAL-GUIDE.pt-BR.md)

## HDMI 音声と VP9 ハードウェア再生

**[ダウンロード 0.9.0 · Acer 1](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.9.0-enhanced-acer.1)** · [SimpleHDA 66](https://github.com/rodrigosalesf/SimpleHDA-Enhanced/releases/tag/v1.0.3-acer66.1) · [ソース](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/v0.9.0-enhanced-acer.1)

Acer Aspire 5 A515-57 で Safari と Chrome の 4K60 再生とテレビの HDMI 音声を確認しました。内蔵スピーカーとヘッドホンには別配布の SimpleHDA レイアウト 66 を使用しました。

**Intel 8086:46A3 · 1025:1616 · macOS Tahoe 26.7.3 · Graphics 0.4.6**

この構成向けの試験版です。VP9 には XeVP9 と信頼されたローカル署名が必要です。kext 単独では動作しません。AV1・VP8 の新規対応はありません。

起動可能な復旧用 USB EFI を用意し、AMFI を有効に維持してください。OpenCore、Lilu 1.7.2 以降、Graphics 0.4.6 と AMFIAnchor が必要です。WhateverGreen との併用は禁止です。SHA256SUMS を確認してください。

HDMI を先にテストし、署名済みドライバの準備後に VP9 を有効にしてください。TGLDmic は独立して維持し、外部 AppleALC は併用しません。復元時は EFI に加えて VA バンドルと設定も元に戻してください。

| 項目 | OpenCore · boot-args |
| --- | --- |
| HDMI · Intel 8086:281C | `-wex-hdmi-audio -wex-audio-wake -wex-audio-pinbuf` |
| VP9 · XeVP9 717b5d1 | `-wex-acer-vp9` |
| SimpleHDA · ALC256 | `shdaid=66` |

### VideoToolbox · ハードウェア必須

| Codec | 確認済みフレーム |
| --- | --- |
| VP9 P0 / P2 · 640×360 | 30/30 + 30/30 · MD5 |
| VP9 P0 · 3840×2160 60 fps | 60/60 · MD5 |
| H.264 / HEVC Main10 | 30/30 + 30/30 · decode |

短い動画での検証です。連続再生性能と HDR は未確認です。

```sh
git clone --branch v0.9.0-enhanced-acer.1 https://github.com/rodrigosalesf/WhateverXe-Enhanced.git
cd WhateverXe-Enhanced
python3 tools/build.py --release
python3 tools/test.py
ioreg -lw0 | grep -E 'WEXAcerVP9Advertised|IOGVAXDecode|SimpleHDAPlatformDelivered'
system_profiler SPAudioDataType
```

[b00t0x · WhateverXe](https://github.com/b00t0x/WhateverXe) · [Acidanthera · WhateverGreen, Lilu, AppleALC](https://github.com/acidanthera) · Kohaku & [jkbuha · HDMI](https://github.com/jkbuha/WhateverXe-contrib/commit/94b8fb60da84079d33e33ace2134d4a9d28cc88a) · [rodgod-rr · XeVP9](https://github.com/rodgod-rr/XeVP9/tree/717b5d1e182443258da5bebe6b57624fe834cb74) · [#295](https://github.com/b00t0x/WhateverXe/issues/295) · laobamac (SimpleHDA) · lgs3137 (ALC256) · TGLDmic & Enhanced contributors

<details>
<summary>過去の資料 · CI739 と開発計画</summary>

Intel Xe-LP内蔵GPU向けの独立したWhateverXeフォークです。安定性、画質、性能、安全な開発および再現可能な検証を重視します。上流の[WhateverXe](https://github.com/b00t0x/WhateverXe)と比較し、実測で確認された改善のみを主張します。

現在の公開版は[CI739 Community Preview 0.8.7（試験版）](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/enhanced-ci739-preview)です。最初の安定版v1.0.0は開発目標であり、未公開・未認定です。E1〜E6の成果を一つの製品版に統合します。

## CI739と再現可能な検証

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

[研究資料ACC-01–32](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/docs/intel-macos-driver-research/docs/research)、[統合ブランチ](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/codex/next-release)、[正確なソース](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/enhanced-ci739-preview)、[テスト契約](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/tests/README.md)を参照してください。OS、PCI ID、UUID、依存関係、電源条件と負荷を記録してください。ホスト試験・donor replay・実機を区別し、PVS-StudioとOpenSSF Scorecardは未実行と記録します。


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

## 検証範囲

公開CI739は試験版です。Metal 2、画質、描画、動画機能を検証対象とし、停止、シャットダウン時の色異常、HDMI音声、長時間スリープ復帰と操作感は未解決の課題です。CIとホスト試験は実機での動作を証明しません。個別機器の観察記録と内部調査は公開手順に含めません。

## 安定版の条件

既知の重大な再現可能な不具合の解決、実機での画面・音声・スリープ・描画・性能検証、必須CI成功、依存関係と成果物の由来・ハッシュ・復旧手段の確認が必要です。未達の場合は安定版として公開しません。将来の全ての不具合がないことを保証するものではありません。

## ダウンロードと対応範囲

[公開版一覧](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases)から対応する試験版と導入手順を確認してください。開発版を安定版として使用しないでください。起動可能なEFIバックアップを保持し、互換性のあるGraphicsとLiluを使用してください。上流の[対応範囲と既知の問題](https://github.com/b00t0x/WhateverXe)はEnhanced独自の認定結果ではありません。

## 公開版の設定・互換性・ビルド

CI739公開ソースの[導入](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README_ja.md#インストール)、[設定](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README_ja.md#設定)、[対応範囲](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README_ja.md#対応範囲)、[既知の問題](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README_ja.md#動作確認済みの機能と既知の問題)、[テスト契約](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/tests/README.md)を参照してください。次期安定版の認定結果ではありません。

## ビルドとテスト（開発者向け）

ホームページのブランチではなく、[CI739ソースタグ](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/enhanced-ci739-preview)を使用します。macOS、Xcode Command Line Tools、macOSのホスト試験（`tools/test.py`）にはPython 3.13以上、MacKernelSDK、Lilu 1.7.2開発用ヘッダー／ライブラリが必要です。

```sh
python3 tools/build.py --release
python3 tools/test.py
```

[詳細なビルド手順](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README_ja.md#ビルドとテスト) · [テスト契約](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/tests/README.md)

## ライセンスとクレジット

WhateverXeはWhateverGreenの著作権表示とBSD-3-Clauseライセンスを継承しています。[LICENSE.txt](../LICENSE.txt)を参照してください。LiluとMacKernelSDKは別の依存コンポーネントです。

Xeグラフィックスの取り組みを公開している[JulioNectar/XPS13Plus](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe)に感謝します。同リポジトリのcompiler adapterとLLVM bridgeを、WhateverXe GraphicsのOS標準AIR変換の参考にしました。

内蔵パネルの対応では、[WhateverXe-RaptorLakeP](https://github.com/samranahmad09/WhateverXe-RaptorLakeP)、[X1Carbon-G11](https://github.com/dssoftx/Hackintosh-X1Carbon-G11-IrisXe-Tahoe)、XPS13Plus、[Linux i915の表示ソース](https://github.com/torvalds/linux/tree/v6.12/drivers/gpu/drm/i915/display)も、ハードウェアの挙動と実装の比較に参照しています。

eDPの起動引継ぎ・初期化の修正では、[ann0see](https://github.com/ann0see/WhateverXe/tree/522c0a1bd60b9beac66e00dfd7414823680639dd)、[belugaa-01](https://github.com/belugaa-01/WhateverXe-Patched)、[Thatisjigen](https://github.com/Thatisjigen/WhateverXe)、[zsz-of](https://github.com/zsz-of/WhateverXe)の報告とpatchも参照しています。

MiniBook Xの任意設定60 Hzのパネルタイミングには、[minibookx-ctlの表示ガイド](https://github.com/ishad0w/minibookx-ctl/blob/main/docs/guide/display.md)も参照しています。

表示復帰時のIRQ再設定とGGTT復元では[jkbuha/WhateverXe](https://github.com/jkbuha/WhateverXe)を参照しました。AUX輝度制御の調査では[JulioNectar](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe)も参照しています。VESA実装はLinux DRMのプロトコル上の事実に基づき、NootedGreenのコードはコピーしていません。

</details>
