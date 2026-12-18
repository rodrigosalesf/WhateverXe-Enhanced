# WhateverXe-Enhanced

[English](README.md) · [Português (Brasil)](README.pt-BR.md)

## HDMI 音声と VP9 ハードウェア再生

**[ダウンロード 0.9.0 · Acer 1](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.9.0-enhanced-acer.1)** · [SimpleHDA 66](https://github.com/rodrigosalesf/SimpleHDA-Enhanced/releases/tag/v1.0.3-acer66.1) · [ソース](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/v0.9.0-enhanced-acer.1)

Acer Aspire 5 A515-57 で Safari と Chrome の 4K60 再生とテレビの HDMI 音声を確認しました。内蔵スピーカーとヘッドホンには別配布の SimpleHDA レイアウト 66 を使用しました。

**Intel 8086:46A3 · 1025:1616 · macOS Tahoe 26.7.3 · Graphics 0.4.6**

この構成向けの試験版です。VP9 には XeVP9 と信頼されたローカル署名が必要です。kext 単独では動作しません。AV1・VP8 の新規対応はありません。

**[開発者・愛好家向けガイド](docs/TECHNICAL-GUIDE.ja.md)**

![WhateverXe-Enhanced](docs/images/WhateverXe-pagina-inicial.png)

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

[Compatibility / MIPI DSI](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.9.0-enhanced-acer.1/README.md#compatibility)

## ダウンロードと導入

**[ダウンロード 0.9.0 · Acer 1](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.9.0-enhanced-acer.1)** · [SimpleHDA 66](https://github.com/rodrigosalesf/SimpleHDA-Enhanced/releases/tag/v1.0.3-acer66.1) · [ソース](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/v0.9.0-enhanced-acer.1)

起動可能な復旧用 USB EFI を用意し、AMFI を有効に維持してください。OpenCore、Lilu 1.7.2 以降、Graphics 0.4.6 と AMFIAnchor が必要です。WhateverGreen との併用は禁止です。SHA256SUMS を確認してください。

## 愛好家向け

HDMI を先にテストし、署名済みドライバの準備後に VP9 を有効にしてください。TGLDmic は独立して維持し、外部 AppleALC は併用しません。復元時は EFI に加えて VA バンドルと設定も元に戻してください。

[開発者・愛好家向けガイド](docs/TECHNICAL-GUIDE.ja.md)

## 開発者向け

**[技術ガイドと開発計画 →](docs/TECHNICAL-GUIDE.ja.md)**

詳細な検証、ロードマップ、セキュリティと安定版の条件を確認できます。

<details>
<summary>ビルドとテスト（開発者向け）</summary>

ホームページのブランチではなく、[Acer 1ソースタグ](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/v0.9.0-enhanced-acer.1)を使用します。macOS、Xcode Command Line Tools、macOSのホスト試験（`tools/test.py`）にはPython 3.13以上、MacKernelSDK、Lilu 1.7.2開発用ヘッダー／ライブラリが必要です。

```sh
python3 tools/build.py --release
python3 tools/test.py
```

[詳細なビルド手順](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.9.0-enhanced-acer.1/README_ja.md#ビルドとテスト) · [テスト契約](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.9.0-enhanced-acer.1/tests/README.md)

</details>

## SAST Tools

[PVS-Studio](https://pvs-studio.com/en/pvs-studio/?utm_source=website&utm_medium=github&utm_campaign=open_source) - static code analyzer for Enterprise (C, C++, C#, Go, and Java) and Web (JS and TS) development.

[上流プロジェクト](https://github.com/b00t0x/WhateverXe) · [BSD-3-Clauseライセンス](LICENSE.txt) · [クレジット](docs/TECHNICAL-GUIDE.ja.md#ライセンスとクレジット)

[b00t0x · WhateverXe](https://github.com/b00t0x/WhateverXe) · [Acidanthera · WhateverGreen, Lilu, AppleALC](https://github.com/acidanthera) · Kohaku & [jkbuha · HDMI](https://github.com/jkbuha/WhateverXe-contrib/commit/94b8fb60da84079d33e33ace2134d4a9d28cc88a) · [rodgod-rr · XeVP9](https://github.com/rodgod-rr/XeVP9/tree/717b5d1e182443258da5bebe6b57624fe834cb74) · [#295](https://github.com/b00t0x/WhateverXe/issues/295) · laobamac (SimpleHDA) · lgs3137 (ALC256) · TGLDmic & Enhanced contributors
