#!/bin/bash
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
out=${1:?diretório de saída}
config=${2:?DEBUG ou RELEASE}
case $config in
    DEBUG) flags=(-Onone -g) ;;
    RELEASE) flags=(-O -g) ;;
    *) exit 2 ;;
esac
mkdir -p "$out"/{bin,metadata}
out=$(cd "$out" && pwd)
cp "$root/tools/video_decode_probe.swift" "$out/metadata/main.swift"
xcrun swiftc "${flags[@]}" -swift-version 5 -target x86_64-apple-macos13.0 -D XE_MEDIA_LAB \
    "$out/metadata/main.swift" "$root/tools/physical/hardware.swift" \
    "$root/tools/xe-media-lab/ProbeSupport.swift" -o "$out/bin/xe-vt"
rm "$out/metadata/main.swift"
cp "$root/tools/xe-media-lab/"{run.command,report.pl,README.md} "$out/"
lipo "$out/bin/xe-vt" -verify_arch x86_64
codesign -s - "$out/bin/xe-vt"
codesign --verify --strict "$out/bin/xe-vt"
xcrun dwarfdump --uuid "$out/bin/xe-vt" > "$out/metadata/UUIDs.txt"
otool -L "$out/bin/xe-vt" > "$out/metadata/dependencies.txt"
{
    git -C "$root" rev-parse HEAD
    echo "$config"
    xcodebuild -version
    xcrun --show-sdk-version
} > "$out/metadata/build.txt"
sdk=$(xcrun --show-sdk-path)
{
    for name in VTIsHardwareDecodeSupported VTRegisterSupplementalVideoDecoderIfAvailable \
        VTDecompressionSessionCreate VTDecompressionSessionDecodeFrame VTDecompressionSessionCanAcceptFormatDescription \
        VTDecompressionSessionFinishDelayedFrames VTDecompressionSessionWaitForAsynchronousFrames \
        VTSessionCopyProperty VTSessionCopySupportedPropertyDictionary \
        kVTVideoDecoderSpecification_EnableHardwareAcceleratedVideoDecoder \
        kVTVideoDecoderSpecification_RequireHardwareAcceleratedVideoDecoder \
        kVTDecompressionPropertyKey_UsingHardwareAcceleratedVideoDecoder; do
        grep -m1 -h -w "$name" "$sdk"/System/Library/Frameworks/VideoToolbox.framework/Headers/*.h
    done
} > "$out/metadata/sdk-apis.txt"
"$out/bin/xe-vt" --self-test
