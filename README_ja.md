# WhateverXe Enhanced

[English](README.md)

[![Published E5](https://img.shields.io/badge/Published-E5%20%7C%200.8.6-blue)](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5)

WhateverXe Enhancedは[b00t0x/WhateverXe](https://github.com/b00t0x/WhateverXe)を基にした独立の試験的なフォークです。Intel Xe-LP内蔵GPUの安定性、表示品質、診断、実際のグラフィックス機能の検証を目指します。

**2026年12月1日現在：** 最新公開版は[E5 0.8.6（試験版）](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5)です。[Graphics 0.4.5](https://github.com/b00t0x/WhateverXe-Graphics/releases/tag/v0.4.5)と組み合わせてください。E6は表示品質の改善を実機で観察しましたが安定性の検証は未完了です。E7.1は実質的なMetal 3対応の研究中です。0.8.7の一部修正は開発ブランチに統合され、CIを通過しましたが公開版ではありません。[全リリース](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases) · [E6 PR #32](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/32) · [E7.1 PR #35](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/35)。

## 開発の歩み

| 世代 | 主な成果 | 状況 |
|---|---|---|
| E1 | 待機時間とパネル電源の安全性 | [公開済み](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.5-enhanced-e1) |
| E2 | MMIO、メモリー予約、GPU識別と診断 | [公開済み](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.5-enhanced-e2) |
| E3 | DVMT、DDI、AUX、輝度診断、Metal compute検査 | [公開済み](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.5-enhanced-e3) |
| E4 | GGTT、リセット、compute/render出力検証 | [公開済み](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.5-enhanced-e4) |
| E5 | テレメトリー、RC6、フレーム間隔、メモリー診断、flight recorder | [試験版公開済み](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5) |
| E5.1 | CSB安全性、拒否イベント再現、NoCCS実験 | [開発記録](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/31)、独立の公開タグなし |
| E6 | 色深度、ディザリング、階調、透明効果 | 実機で良好な観察結果、安定性検証中 |
| E7.1 | MSL 3、ABI、AIR→SPIR-V、0.8.7の選択的統合 | 開発中、Metal 3未認定 |

Acer Aspire A515-57（i5-12450H、8086:46A3）、Sequoia 15.8.3およびTahoe 26.7.3（25G342）を参照環境とします。内蔵1920×1080の6-bitパネルでE6の階調・透明効果の改善を観察しました。SequoiaでE4のcompute 20,000回、render 20,000回の出力検証に成功しました。FPS向上や光学測定を示すものではありません。E6のCSB12拒否による停止は未解決です。Metal 2は動作、MSL 3のパイプライン作成は確認済みですが、新機能の実行は未認定です。動的ライブラリー、compute ICB、binary archiveは未解決です。AIRの制御シェーダー変換は成功し、リンク済みライブラリーは拒否されました。GPU上の実行結果ではありません。VideoToolboxのH.264/HEVCデコード対応は報告され、VP9/AV1は利用不可でした。

[統合CI #364](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/46723813926)はホスト試験とDEBUG/RELEASEビルドに成功しました。実機の互換性を保証するものではありません。詳細は[英語版の検証結果](README.md#real-hardware-validation)を参照してください。

## 対応範囲

以下のOS要件とGPUの検証範囲はE5の基となったupstreamの情報です。Enhanced独自の全構成での認定ではありません。

| macOS | 必要バージョン |
| --- | --- |
| Big Sur | 11.7.11 |
| Monterey | 12.7.6 |
| Ventura | 13.7.8 |
| Sonoma | 14.8.9 |
| Sequoia | 15.8.x |
| Tahoe | 26.7以上 |

SequoiaとTahoeは同じOS系列内の互換性のある更新に対応します。将来のApple側の変更によりWEXやGraphicsの更新が必要になる場合があります。

### 実機で動作確認済み（upstream）

- Tiger Lake-U：48 EU・80 EU構成。
- Alder Lake-N：16 EU・24 EU構成。
- Twin Lake：32 EU構成。
- Alder Lake-H：シングルチャネルを含む96 EU構成。
- Alder Lake-S：UHD Graphics 770。
- Raptor Lake-U：48 EU構成。

OS別の範囲と表示構成は[動作確認済みの機能と既知の問題](#動作確認済みの機能と既知の問題)、PCI IDは[デバイス選択](docs/device-selection.md)を参照してください。

### 動作を期待できるが実機未検証

- 96 EUを含む対応IDの他のTiger Lake-U/H35構成と、Tiger Lake-H45。
- 対応IDの他のAlder Lake-N / Twin Lake構成。
- 対応IDの他のAlder Lake-H/P/U・Raptor Lake-H/P/U構成。
- 対応IDの他のAlder Lake-S/HX・Raptor Lake-S/HX構成。
- Alder Lake-N / Twin LakeとAlder Lake-H/P/U / Raptor Lake-H/P/Uの内蔵eDPは実装済み・実機未検証です。輝度制御はPCH PWMと標準VESA AUXに対応し、OLED固有・Intel HDR方式の輝度制御は未認定です。

### 対応に追加改修が必要

- Rocket Lake-S：表示制御に追加対応が必要です。

### 対応予定なし

- Meteor Lakeの内蔵GPUなど、Xe-LPG。
- Xe2以降のグラフィックス世代。

## インストール

起動可能なバックアップEFIと対応するGraphicsパッケージを保存してください。[E4 0.8.5](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.5-enhanced-e4)は以前の試験版です。E6/E7の開発版と異なるGraphicsバージョンを混在させないでください。

1. Lilu 1.7.2以降と[Enhanced E5 **RELEASE** ZIP](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5)の`WhateverXe.kext`をOpenCoreに追加し、WEXはLiluの後に設定します。[OpenCoreの設定手順](https://github.com/b00t0x/AMFIAnchor/blob/main/README.md#install-with-opencore)に従い、[AMFIAnchor](https://github.com/b00t0x/AMFIAnchor/releases/latest)と[`AMFIAnchorInjector.kext`](https://github.com/b00t0x/AMFIAnchor/tree/main/Injectors)を導入します。
2. `csr-active-config=03080000`（`0x803`）と、[設定](#設定)を適用します。
3. 対象macOSを起動して対応する[WhateverXe Graphics 0.4.5 pkg](https://github.com/b00t0x/WhateverXe-Graphics/releases/tag/v0.4.5)（0.4.6ではありません）を導入し、再起動します。[pkgの導入・削除手順](https://github.com/b00t0x/WhateverXe-Graphics/blob/main/README_ja.md#インストール)。

AMFIPass 1.4.1 Modから移行する場合は、OpenCoreから旧Mod版の項目を削除してください。AMFIは有効にします。WhateverGreenとWhateverXeは併用できません。`amfi=0x80`と`ipc_control_port_options=0`は不要です。

Graphicsは`/Library`への配置とAuxKC生成を行い、Systemファイルやsnapshotにはパッチしません。旧Xe System patchは先に復元してください。他のroot patchに[OCLP](https://github.com/dortania/OpenCore-Legacy-Patcher)を使う場合は、AMFIAnchorとInjectorの後にOCLPのAMFIPassを読み込んでください。

## 設定

### 必須ブート引数

OpenCoreの`boot-args`に追加します。

```text
-allow3d -disablegfxfirmware
```

### DVMT

BIOS/UEFIで設定できる場合は、**DVMT Pre-Allocatedを96MB**にします。
**60MB固定**の場合は、`-igfxdvmt`を追加し、`DeviceProperties > Add`のiGPU（通常は`PciRoot(0x0)/Pci(0x2,0x0)`）に以下を設定します。

| Property | 型 | 値（hex） |
| --- | --- | --- |
| `framebuffer-patch-enable` | Data | `01000000` |
| `framebuffer-stolenmem` | Data | `0000C003` |

96MBの場合はこれらの設定は不要です。firmwareが確保するメモリを増やす設定ではありません。

### その他の設定

- 内蔵画面の輝度調整には`SSDT-PNLF`を追加します。
- GPUは自動選択するため、通常は`device-id`上書きは不要です。
- Alder Lake-N / Twin LakeとAlder Lake-H/P/U / Raptor Lake-H/P/Uではタイル形式を自動選択します。`-yTileDisable`は使わないでください。`AAPL,GfxYTile`は不要です。

## 動作確認済みの機能と既知の問題

upstreamの共通の回帰項目はMetal・OpenGL・OpenCL・H.264ハードウェアエンコード／デコード・HEVCデコードです。以下にOS別の範囲と、各構成に固有の表示機能をまとめます。

| 構成 | 確認した範囲 |
| --- | --- |
| Tiger LakeミニPC | Big Sur〜Tahoe：80 EU、1080p60の2画面、消灯復帰、Safari動画・Widevine |
| Tiger Lakeラップトップ | Big Sur〜Tahoe：48 EU、内蔵eDPと輝度調整、HDMI/USB-C、最大3画面・消灯復帰 |
| Alder Lake-NミニPC | Big Sur〜Tahoe：16/24 EU、1080p60のHDMI 2画面・消灯復帰 |
| Alder Lake-N / Twin Lakeラップトップ | Big Sur・Tahoe：MicroPC 2・MiniBook X N100のMIPI DSI・輝度・回転・消灯復帰・HDMI/USB-C共存。MicroPC 2はHiDPI・最大3画面、MiniBook X N100は任意設定の60 Hzも確認 |
| Raptor Lake-Uラップトップ | Big Sur・Tahoe：MiniBook X U300の内蔵MIPI DSI・輝度・回転・HiDPI・USB-C外部2画面。内蔵は50 Hz、Big Surでは任意設定の60 Hzも確認 |
| Alder Lake-H | Big Sur〜Tahoe：96 EU、HDMIとDP→HDMI変換器による3画面。シングルチャネル構成の`4626`でもBig Surの加速を確認 |
| Alder Lake-S | Big Sur〜Tahoe：UHD 770、HDMI/DP/USB-C、最大3画面、Safari動画。WidevineはBig Sur/Tahoeで確認 |

MIPI DSI対応は**試験的**で、検証したGPD MicroPC 2・CHUWI MiniBook X N100/U300の内蔵パネルに限ります。他の機器での動作を期待しないでください。

システム全体のスリープ／復帰対応は**試験的**です。実機確認済みの構成は、機種別ACPI設定を使用したMiniBook X N100/U300（MIPI DSI）のBig Sur・Tahoeで、内蔵単独と外部2画面までです。他機種・他OSと長時間のDarkWake反復は未検証です。

### 既知の問題と制限

- DisplayPortの再接続で黒画面・停止が起きる場合があります。Tiger LakeのUSB-C再接続にも未解決の問題があり、Alder Lake-SのDP表示開始・再接続は時間がかかる場合があります。
- 一部の画像変換でアプリがクラッシュすることがあります。
- Safari動画で時折コマ落ちします。FairPlay保護コンテンツは未対応です。
- 同時表示は最大3画面です。検証構成を超える解像度は未検証です。
- 一部の端子配線・輝度制御方式、MST、Thunderbolt管理の出力は未対応です。

## Enhanced ロードマップ

| 世代 | 対象 | 状況 |
|---|---|---|
| E1–E4 | 安定性、ハードウェア、表示、Metal基準 | 公開済み |
| E5 | 安定性と診断 | 試験版公開済み |
| E5.1 | scheduler / CSB | 試験的開発 |
| E6 | Advanced Display Quality | 表示改善を観察、安定性検証中 |
| E7.1 | Metal 3 / Advanced Graphics | 開発中（既存batch 10） |
| E7.2–E7.9 | VP9、AV1、H.264/HEVCエンコード、VideoToolbox、WebGPU、4K60、省電力、統合試験 | 計画 |

[最新ロードマップ](README.md#enhanced-roadmap)。HDMI音声、外部画面復帰、スリープは未解決で現在の開発対象外です。既存のHDMI映像を回帰試験の対象とします。Metal 2を維持し、未対応の機能を偽装せず、実機の出力・安定性・復旧を確認します。FPS、電池持ち、Metal 3対応を保証しません。

## ビルドとテスト

macOS、Xcode Command Line Tools、Python 3.9以上、MacKernelSDK、Lilu 1.7.2の開発用ヘッダー／ライブラリが必要です。`MacKernelSDK/`と`Lilu.kext/`をリポジトリ直下に置くか、`--sdk`・`--lilu`で指定します。

```sh
git checkout v0.8.6-enhanced-e5
python3 tools/build.py --release
python3 tools/test.py
```

出力先は`build/`です。AppleIntelTGLCompatもここでビルドし、Graphicsで配布します。任意の実ドライバー再生試験には`--donor`・`--accelerator`で対応する原本を指定します。

## ライセンスとクレジット

WhateverXeはWhateverGreenの著作権表示とBSD-3-Clauseライセンスを継承しています。[LICENSE.txt](LICENSE.txt)を参照してください。LiluとMacKernelSDKは別の依存コンポーネントです。

Xeグラフィックスの取り組みを公開している[JulioNectar/XPS13Plus](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe)に感謝します。同リポジトリのcompiler adapterとLLVM bridgeを、WhateverXe GraphicsのOS標準AIR変換の参考にしました。

内蔵パネルの対応では、[WhateverXe-RaptorLakeP](https://github.com/samranahmad09/WhateverXe-RaptorLakeP)、[X1Carbon-G11](https://github.com/dssoftx/Hackintosh-X1Carbon-G11-IrisXe-Tahoe)、XPS13Plus、[Linux i915の表示ソース](https://github.com/torvalds/linux/tree/v6.12/drivers/gpu/drm/i915/display)も、ハードウェアの挙動と実装の比較に参照しています。

eDPの起動引継ぎ・初期化の修正では、[ann0see](https://github.com/ann0see/WhateverXe/tree/522c0a1bd60b9beac66e00dfd7414823680639dd)、[belugaa-01](https://github.com/belugaa-01/WhateverXe-Patched)、[Thatisjigen](https://github.com/Thatisjigen/WhateverXe)、[zsz-of](https://github.com/zsz-of/WhateverXe)の報告とpatchも参照しています。

MiniBook Xの任意設定60 Hzのパネルタイミングには、[minibookx-ctlの表示ガイド](https://github.com/ishad0w/minibookx-ctl/blob/main/docs/guide/display.md)も参照しています。

表示復帰時のIRQ再設定とGGTT復元では[jkbuha/WhateverXe](https://github.com/jkbuha/WhateverXe)を参照しました。AUX輝度制御の調査では[JulioNectar](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe)も参照しています。VESA実装はLinux DRMのプロトコル上の事実に基づき、NootedGreenのコードはコピーしていません。
