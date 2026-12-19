# WhateverXe

[Acer 1 試験版](docs/ACER1.md) · Tahoe 26.7.3 の Acer A515-57 向け HDMI 音声、VP9 の要件と復元手順。

[English](README.md)

**Enhanced統合候補：0.9.0-RC1。** このブランチはCI829
（`964ef8aa7017d3be99557d0f02ef5356c80413d6`）を基点とし、upstream 0.9.0
（`6a928354b034fa6f43eafba795d0293a6d8ea37c`）を機能単位で統合しています。
CI829のE6色精度処理、CMN15F5/N156HGA-EA3専用のパネル判定、およびEnhancedの
メディア・電源保護を維持します。実機検証の範囲は Acer 1 の資料をご覧ください。
upstreamの[動作確認範囲](#動作確認済みの機能と既知の問題)は、この候補の実機検証結果ではありません。

[候補の検証とロールバック手順](docs/integration-0.9.0/INSTALL-ROLLBACK.md)を参照してください。
Metal 3/4、MPS、Vulkan、MoltenVKおよび高度なメディア処理の研究は、候補の修正とは
分離して継続できます。この候補は実験的な機能のサポートを保証しません。
過去の証拠は[STATUS](STATUS.md)、[E6開発記録](docs/E6-DEVELOPMENT.md)、
既存の調査ディレクトリに保持しています。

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
- Alder Lake-P：96 EU構成。
- Alder Lake-S：UHD Graphics 770。
- Raptor Lake-U：48 EU構成。

OS別の範囲と表示構成は[動作確認済みの機能と既知の問題](#動作確認済みの機能と既知の問題)、PCI IDは[デバイス選択](docs/device-selection.md)を参照してください。

### 動作を期待できるが実機未検証

- 96 EUを含む対応IDの他のTiger Lake-U/H35構成と、Tiger Lake-H45。
- 対応IDの他のAlder Lake-N / Twin Lake構成。
- 対応IDの他のAlder Lake-H/P/U・Raptor Lake-H/P/U構成。
- 対応IDの他のAlder Lake-S/HX・Raptor Lake-S/HX構成。
- Alder Lake-N / Twin LakeとAlder Lake-H/P/U / Raptor Lake-H/P/Uの内蔵eDPのうち、検証したThinkPad X13 Gen 3以外の構成。輝度制御はPCH PWMと標準VESA AUXに対応し、OLED固有・Intel HDR方式の輝度制御は未検証です。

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

実験的なSurfacePitch修正とその対象については、[TahoeのH.264ハードウェアエンコード](docs/H264-SURFACE-PITCH.md)を参照してください。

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

- 内蔵eDPパネルが接続されていないTiger Lake機では、`-wex-no-edp` を追加すると起動時の不在パネルへの応答待ちを省略できます。内蔵パネルが物理的にない、または切断されている場合だけ使います。外部DP/HDMI出力は引き続き利用できます。
- Tiger LakeのノートPCで、起動画面からmacOSに切り替わるときに内蔵eDP画面が消える場合は、`-wex-tgl-edp-keep` を試せます。起動時にファームウェアの表示モードを引き継ぐため、色深度が低いままになることがあります。引数を外すと通常どおりmacOSが色深度を選びます。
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
| Alder Lake-Pラップトップ | Sequoia・Tahoe：ThinkPad X13 Gen 3の内蔵eDP（1920×1200）・輝度調整・消灯復帰・HDMI/USB-C併用で最大3画面。TahoeではHDMIまたはUSB-Cでの閉蓋起動と開蓋時の内蔵画面の点灯も確認 |
| Alder Lake-S | Big Sur〜Tahoe：UHD 770、HDMI/DP/USB-C、最大3画面、Safari動画。WidevineはBig Sur/Tahoeで確認 |

MIPI DSI対応は**試験的**で、検証したGPD MicroPC 2・CHUWI MiniBook X N100/U300の内蔵パネルに限ります。他の機器での動作を期待しないでください。

システム全体のスリープ／復帰対応は**試験的**です。実機確認済みの構成は、機種別ACPI設定を使用したMiniBook X N100/U300（MIPI DSI）のBig Sur・Tahoeで、内蔵単独と外部2画面までです。他機種・他OSと長時間のDarkWake反復は未検証です。

### 既知の問題と制限

- USB-C接続のディスプレイは、ケーブルを抜き差しすると映らなくなることがあります。
- DisplayPortの再接続で黒画面・停止が起きる場合があります。Alder Lake-SではDisplayPortの表示開始・スリープからの復帰に時間がかかる場合があります。
- 一部の画像変換でアプリがクラッシュすることがあります。
- 一部のCompute負荷や動画の並列処理でGPUが停止する問題が残っています。
- Big Surの低遅延ハードウェアH.264エンコードでは、フレームが欠落する場合があります。
- 検証したAlder Lake-H機では、Big Sur〜Tahoeで低遅延ハードウェアH.264のセッション作成が失敗します。
- Safari動画で時折コマ落ちします。FairPlay保護コンテンツは未対応です。
- 同時表示は最大3画面です。検証構成を超える解像度は未検証です。
- 一部の端子配線・輝度制御方式、MST、Thunderbolt管理の出力は未対応です。

### ロードマップ

- Alder Lake-N / Twin LakeとAlder Lake-H/P/U / Raptor Lake-H/P/UでのDisplayPort・USB-C・内蔵画面対応の拡充。
- 画面再接続の安定性改善とシステム全体のスリープ／復帰の対応範囲拡充。

## ビルドとテスト

macOS、Xcode Command Line Tools、Python 3.9以上（macOSでの検証済み診断起動およびホストテストには Python 3.13以上）、MacKernelSDK、Lilu 1.7.2の開発用ヘッダー／ライブラリが必要です。`MacKernelSDK/`と`Lilu.kext/`をリポジトリ直下に置くか、`--sdk`・`--lilu`で指定します。

```sh
python3 tools/build.py --release
python3 tools/test.py
```

出力先は`build/`です。AppleIntelTGLCompatもここでビルドし、Graphicsで配布します。任意の実ドライバー再生試験には`--donor`・`--accelerator`で対応する原本を指定します。

### XePlayer（実験版）

Intel Mac の macOS 13 以降と新しい Xcode SDK で、任意の SDR プレーヤーを個別にビルドできます。AVPlayer がデコーダーを選択し、音声と同期します。Metal による表示はこのアプリ内に限られ、kext のインストールは不要です。保護されていないローカル動画を使用してください。複数の GPU がある場合は現在の Metal レジストリ ID を `--gpu 0xID` で指定し、P010 を要求するには `--ten` を追加します。スペースで一時停止と再開、左右キーで 5 秒移動、F で全画面、L でループ、Q で終了します。

```sh
xcrun swiftc -O -swift-version 5 -target x86_64-apple-macos13.0 tools/player/main.swift -o XePlayer
./XePlayer
```

VP9/AV1 SDR 4:2:0 を CPU でオフライン非可逆変換するには `python3 tools/codecs/prepare.py input.webm new.mp4` を実行します。FFmpeg 6 以降、ffprobe、libx264 または libx265 とハードリンク対応ファイルシステムが必要です。最初の映像と、音声がある場合は最初の音声のみを保持します。

### 元の AV1 / VP8 / VP9 ファイルを再生（実験版、Intel）

最大 3840×2160 のリミテッドレンジ SDR 4:2:0 のローカル MP4/WebM に対応。AV1 と VP9 は 8 または 10 ビット、VP8 は 8 ビットの WebM に対応します。PyAV が CPU でデコードと再配置を行い、XePlayer がプール内の IOSurface にコピーして Metal で描画します。映像のみ。スペースで一時停止、F で全画面切替、Q で終了。このモードではシークとループは使えません。kext の導入は不要です。

```sh
python3.12 -m venv .venv
.venv/bin/python -m pip install --require-hashes -r tools/codecs/requirements-stream.txt
mkdir -p build
xcrun swiftc -O -swift-version 5 -target x86_64-apple-macos13.0 tools/player/main.swift -o build/XePlayer
PYTHON=.venv/bin/python bash tools/player/direct.sh original.webm --trace
```

### Enhanced v1.0.11: 繰り返しプレゼンテーション解析（未リリース）

事前に取得した同一条件のウィンドウ表示 JSON キャプチャを3～10個指定します（位置引数1個と `--repeat` 2～9個）。

```sh
python3 tools/e6_ui_probe.py capture1.json --repeat capture2.json --repeat capture3.json
```

このオフライン解析は GPU に処理を送信しません。ハードウェア、OS、kext UUID、表示モード、ICC、電源、温度、負荷の条件は別途そろえてください。結果は各測定の統計分布であり、統合パーセンタイル、デスクトップ FPS、性能向上の認証ではありません。`--repeat` と `--reference` は同時に使用できません。

A/B 比較では候補側の3～10個のキャプチャと、同数の基準側キャプチャを順番に指定します。

```sh
python3 tools/e6_ui_probe.py candidate1.json --repeat candidate2.json --repeat candidate3.json --reference-repeat baseline1.json --reference-repeat baseline2.json --reference-repeat baseline3.json
```

引数の順番で対応付けます。キュー上限、GPU/ディスプレイ識別情報、リフレッシュレートを一致させてください。候補値から基準値を引いた差の範囲を報告し、不明なタイミングは不明のままとします。開始時刻の重複や不完全な記録を拒否します。外部条件と送信数・受付スキップの差も確認してください。GPU 処理や性能向上の認証は行いません。

新しいキャプチャでは drawable 取得（クリア設定を含む）、コマンドバッファ／エンコーダ生成、コミット前の残りのホスト処理、Metal が報告する CPU ドライバのスケジューリング時間、完了記録のロック待ちを別々に測定します。旧形式や部分的な記録の欠落値は不明のままです。スケジューリング時間は GPU キュー滞留時間ではなく、各区間は重なる場合があります。比較には同じプローブビルドを使用してください。測定自体にも負荷があり、ドライバ最適化や性能向上は証明されません。

## ライセンスとクレジット

WhateverXeはWhateverGreenの著作権表示とBSD-3-Clauseライセンスを継承しています。[LICENSE.txt](LICENSE.txt)を参照してください。LiluとMacKernelSDKは別の依存コンポーネントです。

Xeグラフィックスの取り組みを公開している[JulioNectar/XPS13Plus](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe)に感謝します。同リポジトリのcompiler adapterとLLVM bridgeを、WhateverXe GraphicsのOS標準AIR変換の参考にしました。

内蔵パネルの対応では、[WhateverXe-RaptorLakeP](https://github.com/samranahmad09/WhateverXe-RaptorLakeP)、[X1Carbon-G11](https://github.com/dssoftx/Hackintosh-X1Carbon-G11-IrisXe-Tahoe)、XPS13Plus、[Linux i915の表示ソース](https://github.com/torvalds/linux/tree/v6.12/drivers/gpu/drm/i915/display)も、ハードウェアの挙動と実装の比較に参照しています。

eDPの起動引継ぎ・初期化の修正では、[ann0see](https://github.com/ann0see/WhateverXe/tree/522c0a1bd60b9beac66e00dfd7414823680639dd)、[belugaa-01](https://github.com/belugaa-01/WhateverXe-Patched)、[Thatisjigen](https://github.com/Thatisjigen/WhateverXe)、[zsz-of](https://github.com/zsz-of/WhateverXe)の報告とpatchも参照しています。

MiniBook Xの任意設定60 Hzのパネルタイミングには、[minibookx-ctlの表示ガイド](https://github.com/ishad0w/minibookx-ctl/blob/main/docs/guide/display.md)も参照しています。

表示復帰時のIRQ再設定とGGTT復元では[jkbuha/WhateverXe](https://github.com/jkbuha/WhateverXe)を参照しました。AUX輝度制御の調査では[JulioNectar](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe)も参照しています。VESA実装はLinux DRMのプロトコル上の事実に基づき、NootedGreenのコードはコピーしていません。
