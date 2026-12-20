#!/bin/bash
# Optional only. Run as the desktop user with an existing sudo authorization
# for powermetrics. Never run player or user-provided programs as root.
set -euo pipefail
cd "$(dirname "$0")"
[[ $EUID != 0 && $# == 1 ]] || exit 2
case $1 in idle|av1|vp9|h264|hevc) ;; *) exit 2;; esac
out=$(mktemp -d "${TMPDIR:-/tmp}/xe-power.XXXXXXXX")
echo "$out"
gpu=$(./metal_probe --select-device)
args=(--gpu "$gpu" --smoke 90)
case $1 in
    av1|vp9) args+=(--integrated --depth "${DEPTH:-3}" "$PWD/clips/$1-8-720-30.webm") ;;
    h264|hevc) args+=("$PWD/clips/$1-1080-60.mp4") ;;
esac
# Fixed 60-second sampler window includes process startups and drain.
sudo -n /usr/bin/powermetrics -i 1000 -n 60 --samplers cpu_power > "$out/power.txt" &
meter=$!
sleep 1
kill -0 "$meter" || exit 1
start=$SECONDS
n=0
while ((SECONDS-start < 45)); do
    if [[ $1 == idle ]]; then sleep 1; continue; fi
    n=$((n+1))
    /usr/bin/time -l ./XePlayer.app/Contents/MacOS/XePlayer "${args[@]}" > "$out/$n.log" 2> "$out/$n.err"
done
elapsed=$((SECONDS-start))
wait "$meter"
echo "workload=$1 elapsed=$elapsed launches=$n" > "$out/region"
if ((n)); then ./compare "$out"/*.log > "$out/summary.csv"; fi
if ((elapsed >= 59)); then echo "Window exceeded, energy per frame unavailable"; exit 1; fi
