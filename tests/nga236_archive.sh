#!/bin/bash
# Expected positive routes must complete every phase. The known-TGL control
# requires Metal's domain/code at the creation boundary, never a generic failure.
set -euo pipefail
if [[ $# != 3 || ! $1 =~ ^0x[[:xdigit:]]+$ || ( $2 != positive && $2 != blocked-create ) || -e $3 ]]; then
    echo 'Usage: nga236_archive.sh 0xregistryID positive|blocked-create new-output-dir' >&2
    exit 2
fi
gpu=$1 expectation=$2
root="$(cd "$(dirname "$0")/.." && pwd)"
source="$root/tools/physical/nga236-archive"
umask 077
mkdir -- "$3"
out="$(cd "$3" && pwd)"
xcrun swiftc -swift-version 5 -O -warnings-as-errors "$source/main.swift" -o "$out/wex_archive_qualify"
xcrun metal -c -std=macos-metal2.3 "$source/Archive.metal" -o "$out/Archive.air"
xcrun metallib "$out/Archive.air" -o "$out/Archive.metallib"
python3 "$source/campaign.py" "$gpu" "$expectation" "$out"
