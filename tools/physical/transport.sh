#!/bin/bash
# One local, video-only SDR clip. Alternate identical CPU decoders and inputs.
set -euo pipefail
cd "$(dirname "$0")"
input=${1:?absolute input path}
[[ $input == /* && -f $input ]] || exit 2
gpu=$(./metal_probe --select-device)
out=$(mktemp -d "${2:-.}/transport.XXXXXXXX")
echo "$out"
player=./XePlayer.app/Contents/MacOS/XePlayer
shasum -a 256 < "$input" > "$out/input.sha256"
for trial in 1 2 3 4; do
    paths="pipe integrated"
    if ((trial % 2 == 0)); then paths="integrated pipe"; fi
    for mode in $paths; do
        key="$out/$trial-$mode"
        args=(--gpu "$gpu" --smoke 120)
        if [[ $mode == pipe ]]; then
            /usr/bin/time -l ./wxf "$input" 2>"$key.decoder" |
                /usr/bin/time -l "$player" --stream "${args[@]}" > "$key.log" 2>"$key.player"
        else
            /usr/bin/time -l "$player" --integrated "${args[@]}" "$input" > "$key.log" 2>"$key.player"
        fi
        ./compare "$out"/*.log > "$out/summary.csv"
    done
done
