#!/bin/bash
set -euo pipefail
if [[ $# != 3 || ! $1 =~ ^0x[[:xdigit:]]+$ || -e $3 ]]; then
    echo 'usage: nga240_metal.sh 0xregistryID release-dir new-output-dir' >&2
    exit 2
fi
mkdir -p "$3"
for process in 1 2; do
    "$2/bin/wex_ascension" "$1" "$2/shaders/Ascension.metallib" render > "$3/render-$process.txt"
    for palette in 0 1; do
        for indirect in false true; do
            grep -Fxq "PASS render-rgba palette=$palette indirect=$indirect pixels=256" "$3/render-$process.txt"
        done
    done
    grep -Fxq 'PASS render-depth samples=256' "$3/render-$process.txt"
    grep -Fxq 'PASS rejected incorrect reflected fragment binding and attachment' "$3/render-$process.txt"
    "$2/bin/wex_ascension" "$1" "$2/shaders/Ascension.metallib" heap > "$3/heap-$process.txt"
    grep -Fxq 'PASS private-untracked-heap fences=2 verified_words=256' "$3/heap-$process.txt"
    "$2/bin/wex_ascension" "$1" "$2/shaders/Ascension.metallib" pyramid > "$3/pyramid-$process.txt"
    grep -Fxq 'PASS mipmap-levels=4 readback_pixels=85 view_alias_pixels=16' "$3/pyramid-$process.txt"
done
