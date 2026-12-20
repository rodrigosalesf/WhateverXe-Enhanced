#!/bin/bash
# Build against the public IGA ABI contemporary with the installed pinned provider.
set -euo pipefail
if [[ $# != 1 || -e $1 ]]; then
    echo "Usage: $0 new-output-dir" >&2
    exit 2
fi
out=$1
source=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$out"
base=https://raw.githubusercontent.com/intel/intel-graphics-compiler/574378f2ba14ae4f872c78b7e104228d904a337d/visa/iga/IGALibrary/api
for item in iga.h iga_types_swsb.hpp; do
    curl -fLsS --max-time 30 "$base/$item" -o "$out/$item"
done
(cd "$out" && shasum -a 256 -c <<'HASH'
9c648e53c76b6dcd52b8bce5135d368406fc06b6f095f50415873730070d38bf  iga.h
6ec0f026e2ffd4db775ec6df5bfe5d4a83883b320c04e2767e67bfdd66a52424  iga_types_swsb.hpp
HASH
)
xcrun clang++ -std=c++17 -O2 -Wall -Wextra -Werror -I"$out" \
    "$source/disassemble.cpp" "$source/../nga233-backend/Archive.cpp" -o "$out/wex_iga"
