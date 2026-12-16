#!/usr/bin/env bash
# Original compressed file -> CPU decoder -> bounded YUV pipe -> Metal.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
source_file=${1:?usage: direct.sh VIDEO [XePlayer options]}
shift
"${PYTHON:-python3}" "$root/tools/codecs/stream.py" "$source_file" |
  "${XEPLAYER:-$root/build/XePlayer}" --stream "$@"
