#!/usr/bin/env bash
# Original compressed file -> CPU decoder -> bounded YUV pipe -> Metal.
set -uo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd) || exit 1
source_file=${1:?usage: direct.sh VIDEO [XePlayer options]}
shift
"${PYTHON:-python3}" "$root/tools/codecs/stream.py" "$source_file" |
  "${XEPLAYER:-$root/build/XePlayer}" --stream "$@"
status=("${PIPESTATUS[@]}")
# SIGPIPE is expected only when an otherwise successful player closes early.
if (( status[1] != 0 )); then exit "${status[1]}"; fi
if (( status[0] == 141 )); then exit 0; fi
exit "${status[0]}"
