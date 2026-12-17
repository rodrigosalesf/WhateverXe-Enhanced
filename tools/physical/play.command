#!/bin/bash
# Local file and optional calibration directory produced on this boot.
set -euo pipefail
kit=$(cd "$(dirname "$0")" && pwd)
player=$kit/XePlayer.app/Contents/MacOS/XePlayer
gpu=$("$kit/metal_probe" --select-device)
if (($#==0)); then exec "$player" --gpu "$gpu"; fi
file=$1
if [[ $file != /* ]]; then file="$PWD/$file"; fi
[[ -f $file ]] || exit 2
if ! key=$("$kit/wxf" --profile "$file"); then
    echo "AVPlayer"
    exec "$player" --gpu "$gpu" "$file"
fi
args=(--integrated)
choice=default
if [[ -n ${2:-} && -f $2/report.json ]] && cmp -s "$kit/version" "$2/version" &&
    [[ $(cat "$2/device") == "$gpu" ]]; then
    choice=$(perl "$kit/select.pl" "$2/report.json" "$key")
fi
case "$choice" in
    adaptive) args+=(--adaptive --warmup);;
    native-pack) args+=(--adaptive --warmup --native-vp9);;
    planar) args+=(--adaptive --warmup --planar);;
    native) args+=(--adaptive --warmup --planar --native-vp9);;
    borrowed) args+=(--adaptive --warmup --borrowed);;
    default) ;;
    *) exit 2;;
esac
echo "XePlayer software $key $choice"
exec "$player" --gpu "$gpu" "${args[@]}" "$file"
