#!/bin/bash
# Run from a writable location as the current user.
set -euo pipefail
cd "$(dirname "$0")"
kit=$PWD
profile=${1:-FULL}
case $profile in
    DISCOVERY|APPLEGVA|IOGVA|VPX|VIDEOTOOLBOX|FORMATS|H264|HEVC|VP9|AV1|VP8|HARDWARE|CONFORMANCE|FULL) ;;
    *) echo "Perfil desconhecido: $profile" >&2; exit 2 ;;
esac
[[ $(uname -s) == Darwin && $(uname -m) == x86_64 ]] || {
    echo "XeMediaLab requer macOS Intel." >&2
    exit 2
}
[[ -x bin/xe-vt && -f fixtures/manifest.json ]] || {
    echo "Pacote incompleto: são necessários bin/xe-vt e fixtures/manifest.json." >&2
    exit 2
}
export LC_ALL=C
dest=${XE_MEDIA_OUTPUT:-"$HOME/Desktop"}
mkdir -p "$dest"
out=$(mktemp -d "$dest/XeMediaLab.XXXXXXXX")
mkdir "$out/logs"
cp -R metadata "$out/"
mkdir "$out/reference"
cp fixtures/manifest.json fixtures/*.planes "$out/reference/"
printf '%s\n' "$profile" > "$out/profile.txt"
echo "Resultados: $out"
cap() {
    local label=$1 seconds=$2 rc=0
    shift 2
    /usr/bin/perl -e 'alarm shift; exec @ARGV or die "exec: $!";' "$seconds" "$@" \
        > "$out/logs/$label.log" 2>&1 || rc=$?
    printf '%s\n' "$rc" > "$out/logs/$label.status"
}
cap system 10 sw_vers
cap cpu 10 sysctl -n machdep.cpu.brand_string
cap sip 10 csrutil status
cap root-seal 10 csrutil authenticated-root status
cap boot-media 10 /bin/bash -c '
    set -o pipefail
    sysctl -n kern.bootargs | tr " " "\n" |
        awk "/^-disablegfxfirmware$|^(igfx|shikigva|shiki-id|agdpmod)[^ ]*$/"
'
cap kexts 15 /bin/bash -c '
    set -o pipefail
    kmutil showloaded | awk "/WhateverXe|AppleIntel.*Graphics|Lilu|AppleGVA|Framebuffer/"
'
cap inventory 15 "$kit/bin/xe-vt" --inventory

printf 'case\tinput\tregistration\tpolicy\tselector\tasync\tframes\texit\n' > "$out/runs.tsv"
trial() {
    local case_id=$1 input=$2 registration=$3 policy=$4 selector=$5 async=$6 frames=$7 rc=0
    local name="$case_id.$input.$registration.$policy.$selector.$async.$frames"
    local output=nv12 submissions=$frames
    if [[ -f $kit/fixtures/$input.shown ]]; then
        submissions=$(wc -c < "$kit/fixtures/$input.shown" | tr -d " ")
    fi
    case $case_id in vp9-p2|av1-10|hevc-10) output=p010 ;; esac
    cap "$name.irq-before" 5 "$kit/bin/xe-vt" --engine-receipt
    /usr/bin/time -p env WEX_VT_CODEC="${case_id%%-*}" WEX_VT_SELECTOR="$selector" \
        WEX_VT_REGISTRATION="$registration" WEX_VT_PIXELS=0 WEX_VT_ASYNC="$async" \
        /usr/bin/perl -e 'alarm 25; exec @ARGV or die "exec: $!";' "$kit/bin/xe-vt" \
        --file "$kit/fixtures/$input" --mode "$policy" --frames "$submissions" --output-format "$output" \
        > "$out/logs/$name.log" 2>&1 || rc=$?
    printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
        "$case_id" "$input" "$registration" "$policy" "$selector" "$async" "$frames" "$rc" >> "$out/runs.tsv"
    cap "$name.irq-after" 5 "$kit/bin/xe-vt" --engine-receipt
    echo "$name exit=$rc"
}

control() {
    trial "$1" "$1.mp4" off software default 0 10
    trial "$1" "$1.mp4" off required default 0 10
    trial "$1" "$1.mp4" off required builtin 0 10
}

codec_trials() {
    local name=$1 input="$1-config.ivf"
    if [[ $name == vp8 ]]; then input=vp8.ivf; fi
    trial "$name" "$input" off required default 0 1
    trial "$name" "$input" off required builtin 0 1
    trial "$name" "$input" request required builtin 0 1
    trial "$name" "$input" request required default 0 1
    trial "$name" "$input" request automatic default 0 1
    trial "$name" "$input" request required builtin 0 10
    trial "$name" "$input" request required builtin 1 10
}

superframes() {
    trial vp9-p0-alt vp9-p0-alt-config.ivf request required builtin 0 10
    trial vp9-p0-alt vp9-p0-alt-config.ivf request required builtin 1 10
    trial vp9-p0-alt vp9-p0-alt-split-config.ivf request required builtin 0 10
    trial vp9-p0-alt vp9-p0-alt-split-config.ivf request required builtin 1 10
}

formats() {
    local name suffix
    for name in "$@"; do
        for suffix in mp4 webm mkv ivf; do
            [[ -f $kit/fixtures/$name.$suffix ]] || continue
            trial "$name" "$name.$suffix" request required builtin 0 1
        done
    done
}

case $profile in
    DISCOVERY|IOGVA) ;;
    APPLEGVA|VPX) codec_trials vp9-p0; superframes ;;
    H264) control h264 ;;
    HEVC) control hevc; control hevc-10 ;;
    VP9) codec_trials vp9-p0; codec_trials vp9-p2; superframes ;;
    AV1) codec_trials av1-8; codec_trials av1-10 ;;
    VP8) codec_trials vp8 ;;
    FORMATS) formats vp9-p0 vp9-p2 av1-8 av1-10 vp8 ;;
    VIDEOTOOLBOX|HARDWARE|CONFORMANCE|FULL)
        control h264
        control hevc
        control hevc-10
        for codec in vp9-p0 vp9-p2 av1-8 av1-10 vp8; do codec_trials "$codec"; done
        superframes
        if [[ $profile == FULL || $profile == CONFORMANCE ]]; then
            formats vp9-p0 vp9-p2 av1-8 av1-10 vp8
        fi
        ;;
esac
case $profile in
    DISCOVERY|IOGVA) ;;
    *)
        cap media-log 20 /usr/bin/log show --last 30m --style compact --info \
            --predicate 'process == "VTDecoderXPCService" AND (senderImagePath CONTAINS "AppleGVA" OR eventMessage CONTAINS "IOGVAXDecode" OR eventMessage CONTAINS "AppleGVAVPXDecoder")'
        ;;
esac
/usr/bin/perl "$kit/report.pl" "$out" "$kit/fixtures"
(
    cd "$out"
    find . -type f ! -name SHA256SUMS -exec shasum -a 256 {} + | sort -k2 > SHA256SUMS
)
ditto -c -k --keepParent "$out" "$out.zip"
shasum -a 256 "$out.zip" > "$out.zip.sha256"
echo "Pacote: $out.zip"
