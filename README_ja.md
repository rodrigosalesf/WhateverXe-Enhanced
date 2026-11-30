# WhateverXe

[English](README.md)

[![CodSpeed](https://img.shields.io/endpoint?url=https://codspeed.io/badge.json)](https://app.codspeed.io/rodrigosalesf/WhateverXe-Enhanced?utm_source=badge)

WhateverXeは、WhateverGreenを基に開発した、一部のIntel Xe-LP内蔵GPU向けにAppleのグラフィックスドライバーを適応させるLiluプラグインです。
[WhateverXe](https://github.com/b00t0x/WhateverXe/releases)と[WhateverXe Graphics](https://github.com/b00t0x/WhateverXe-Graphics/releases)は両方とも最新版を使用してください。変更点は[CHANGELOG](CHANGELOG.md)を参照してください。

## 対応範囲

| macOS | 必要バージョン |
| --- | --- |
| Big Sur | 11.7.11 |
| Monterey | 12.7.6 |
| Ventura | 13.7.8 |
| Sonoma | 14.8.9 |
| Sequoia | 15.8.x |
| Tahoe | 26.7以上 |

SequoiaとTahoeは同じOS系列内の互換性のある更新に対応します。将来のApple側の変更によりWEXやGraphicsの更新が必要になる場合があります。

### 実機で動作確認済み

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

1. Lilu 1.7.2以降と**RELEASE** ZIPの`WhateverXe.kext`をOpenCoreに追加し、WEXはLiluの後に設定します。[OpenCoreの設定手順](https://github.com/b00t0x/AMFIAnchor/blob/main/README.md#install-with-opencore)に従い、[AMFIAnchor](https://github.com/b00t0x/AMFIAnchor/releases/latest)と[`AMFIAnchorInjector.kext`](https://github.com/b00t0x/AMFIAnchor/tree/main/Injectors)を導入します。
2. `csr-active-config=03080000`（`0x803`）と、[設定](#設定)を適用します。
3. 対象macOSを起動して最新版の[WhateverXe Graphics pkg](https://github.com/b00t0x/WhateverXe-Graphics/releases)を導入し、再起動します。[pkgの導入・削除手順](https://github.com/b00t0x/WhateverXe-Graphics/blob/main/README_ja.md#インストール)。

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

共通の回帰項目はMetal・OpenGL・OpenCL・H.264ハードウェアエンコード／デコード・HEVCデコードです。以下にOS別の範囲と、各構成に固有の表示機能をまとめます。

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

### ロードマップ

- Alder Lake-N / Twin LakeとAlder Lake-H/P/U / Raptor Lake-H/P/UでのDisplayPort・USB-C・内蔵画面対応の拡充。
- 画面再接続の安定性改善とシステム全体のスリープ／復帰の対応範囲拡充。

## Enhanced E5 開発計画（開発中）

[英語版のEnhancedロードマップ](README.md#enhanced-roadmap)を参照してください。HDMI音声の認識・再生を最優先とし、既存のMetalと表示機能の回帰を防ぎます。E5.1〜E5.12の既存タスクと番号を維持し、E5の開発工程を完了してからE6を開始します。CIでの検証と実機での機能確認を区別し、未解決の機能修正や実機試験を明記します。未解決のE5機能修正を残してE6へ移行する場合は、メンテナーの明示的な承認が必要です。

- E5.1〜E5.3：HDMI音声の認識、EDID/ELDとPCMストリーム、再接続・復帰。
- E5.4〜E5.6：GPUクロック、カウンター、メモリー管理、RPS、ForceWake、RC6を低負荷の読み取り専用計測から検証。
- E5.7：ディスプレイ電源、DC5/DC6、フレームバッファー復元。
- E5.8：Metalのバッファー共有テクスチャ、ミップマップ、メモリー整合性、同期および画像処理のテストを拡充。
- E5.9：フレーム間隔とVBlankの計測、CPU/GPU同期の調査。
- E5.10：クライアント別のメモリー・キュー・コンテキストの診断。
- E5.11：容量を制限した任意のGPUイベント履歴。割り込み中のファイルI/Oや継続的なディスク同期は行わない。
- E5.12：導入前の読み取り専用検査、EFIバックアップ・復旧、Mach-OシンボルとOS互換性の確認。

[MeowXE3](https://github.com/cuadra8998/MeowXE3/blob/main/docs/FINDINGS.md)は診断と試験手法の参考資料です。異なるXe3ドライバー構成であり、直接導入するものではありません。既存のXe-LP構成、AMFIAnchor、BSD-3-Clauseライセンスを維持し、コードの取り込み前に個別のライセンスを確認します。固定GPUクロック、Xe3ファームウェア、AMFI無効化設定は移植しません。Vulkan/Metal変換は現時点の対象外です。

## Enhanced E6 — Metal 3 & Advanced Graphics（改訂計画）

対応するIntel Xe-LP GPUの完全で安定したグラフィックス環境を長期目標とします。E6全体は実質的なMetal 3対応の研究に割り当て、既存のMetal 2とAppleドライバー構成を維持します。機能フラグや表示だけを偽装しません。

| モジュール | 計画 |
| --- | --- |
| E6.1 | GPUファミリー、デバイス、OS、ドライバーと機能の基準調査 |
| E6.2 | [AppleのMetal機能表](https://developer.apple.com/metal/Metal-Feature-Set-Tables.pdf)との比較、必須・任意・未検証機能の整理 |
| E6.3 | Graphicsスタック、ABI、バイナリーの由来、署名と再現可能な入力の調査 |
| E6.4 | AIR/GPUCompiler、コンパイラーアダプター、Intelバックエンドの互換性 |
| E6.5 | Argument buffer、リソースバインディング、ヒープ、メモリー整合性と寿命 |
| E6.6 | テクスチャ形式、圧縮、MSAA、描画パイプラインの検証 |
| E6.7 | 間接コマンド、キュー、同期、スケジューリングと復旧 |
| E6.8 | Metal Performance Shaders、MetalFX等の対応範囲とアプリ互換性 |
| E6.9 | 機能別の検証スイート、出力確認、負荷試験、Metal 2回帰テスト |
| E6.10 | 要件を確認した構成に限定した試験的有効化と復旧手段 |

[Graphicsの由来と署名](https://github.com/b00t0x/WhateverXe-Graphics/blob/v0.4.5/docs/SOURCES.md)を調査します。既存のパッケージ作成工程は、事前に改変・署名されたバイナリーを使用します。Graphics Enhancedの研究では、適法な入力、個別ライセンス、再現可能なパッチと信頼チェーンを先に確認します。AMFIAnchorを維持し、MeowXE3は比較研究に限定します。必須機能を確認できない場合は既存のMetalレベルを維持します。

### 今後のマイルストーン

| 世代 | 主な対象 |
| --- | --- |
| E7 — Multimedia & Hardware Video Acceleration | Quick Sync、VideoToolbox、H.264、HEVC、VP9/AV1デコードの可能性、VA/AppleGVA、色変換、動画アプリ。Xe-LPでのAV1ハードウェアエンコードは約束しない。 |
| E8 — Advanced macOS Graphics Integration | OpenGL/OpenCL、WindowServer、フレーム間隔、eDP/HDMI/DP/USB-C、複数画面、HiDPI、色管理、対応可能なHDR、OS別ABI。 |
| E9 — Hardware Optimization & Reliability | GGTT/PPGTT、URB、キャッシュ、キュー、プリエンプション、RPS/RC6/ForceWake、リセット・復帰、機種別最適化。 |
| E10 — Full Xe-LP Graphics Qualification | 構成別機能表、長時間の混合負荷、映像・音声・復帰、同条件での比較、再現可能な成果物、導入とロールバック、コミュニティ検証。 |

詳細なモジュールと終了条件は[英語版ロードマップ](README.md#enhanced-roadmap)を参照してください。各PRではGitHub ActionsのCPU・回帰テストとDEBUG/RELEASEビルドを必須とし、実機検証は別に記録します。CI成功だけではMetal 3、HDMI音声、電力改善や完全な実機対応を証明できません。対応外の物理機能を約束せず、E4の復旧手段を維持します。

## ビルドとテスト

macOS、Xcode Command Line Tools、Python 3.9以上、MacKernelSDK、Lilu 1.7.2の開発用ヘッダー／ライブラリが必要です。`MacKernelSDK/`と`Lilu.kext/`をリポジトリ直下に置くか、`--sdk`・`--lilu`で指定します。

```sh
python3 tools/build.py --release
python3 tools/test.py
```

出力先は`build/`です。AppleIntelTGLCompatもここでビルドし、Graphicsで配布します。任意の実ドライバー再生試験には`--donor`・`--accelerator`で対応する原本を指定します。

`benches/`のCPUベンチマークは、CSB処理、ディスプレイ割り込み収集、ウォーターマーク計算、VBT解析、送信履歴などのドライバーロジックを[CodSpeed](https://codspeed.io)で計測します。LinuxまたはmacOSでCMakeとC++17コンパイラーを使ってビルドします。

```sh
python3 tools/bench.py
codspeed run -m simulation -- build/bench/wex_bench
```

## ライセンスとクレジット

WhateverXeはWhateverGreenの著作権表示とBSD-3-Clauseライセンスを継承しています。[LICENSE.txt](LICENSE.txt)を参照してください。LiluとMacKernelSDKは別の依存コンポーネントです。

Xeグラフィックスの取り組みを公開している[JulioNectar/XPS13Plus](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe)に感謝します。同リポジトリのcompiler adapterとLLVM bridgeを、WhateverXe GraphicsのOS標準AIR変換の参考にしました。

内蔵パネルの対応では、[WhateverXe-RaptorLakeP](https://github.com/samranahmad09/WhateverXe-RaptorLakeP)、[X1Carbon-G11](https://github.com/dssoftx/Hackintosh-X1Carbon-G11-IrisXe-Tahoe)、XPS13Plus、[Linux i915の表示ソース](https://github.com/torvalds/linux/tree/v6.12/drivers/gpu/drm/i915/display)も、ハードウェアの挙動と実装の比較に参照しています。

eDPの起動引継ぎ・初期化の修正では、[ann0see](https://github.com/ann0see/WhateverXe/tree/522c0a1bd60b9beac66e00dfd7414823680639dd)、[belugaa-01](https://github.com/belugaa-01/WhateverXe-Patched)、[Thatisjigen](https://github.com/Thatisjigen/WhateverXe)、[zsz-of](https://github.com/zsz-of/WhateverXe)の報告とpatchも参照しています。

MiniBook Xの任意設定60 Hzのパネルタイミングには、[minibookx-ctlの表示ガイド](https://github.com/ishad0w/minibookx-ctl/blob/main/docs/guide/display.md)も参照しています。

表示復帰時のIRQ再設定とGGTT復元では[jkbuha/WhateverXe](https://github.com/jkbuha/WhateverXe)を参照しました。AUX輝度制御の調査では[JulioNectar](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe)も参照しています。VESA実装はLinux DRMのプロトコル上の事実に基づき、NootedGreenのコードはコピーしていません。
