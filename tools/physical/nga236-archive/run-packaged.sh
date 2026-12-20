#!/bin/bash
set -euo pipefail
if [[ $# != 3 || ! $1 =~ ^0x[[:xdigit:]]+$ || ( $2 != positive && $2 != blocked-create ) || -e $3 ]]; then
    echo 'Usage: run-packaged.sh 0xregistryID positive|blocked-create new-output-dir' >&2
    exit 2
fi
here="$(cd "$(dirname "$0")" && pwd)"
umask 077
mkdir -- "$3"
out="$(cd "$3" && pwd)"
cp "$here/../bin/wex_archive_qualify" "$here/../shaders/Archive.metallib" "$out/"
python3 "$here/campaign.py" "$1" "$2" "$out"
