#!/bin/sh
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 WhateverXe-Enhanced contributors
#
# Builds the host-only WhateverXeBridge tools into a chosen directory (default build/tools).
# Nothing here builds or loads a kext. Output is two host binaries for the build machine:
#   wexbridge         selftest / simulate / capabilities / version
#   wexbridge-probe   read-only IOKit discovery (links IOKit + CoreFoundation)
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-"$ROOT/build/tools"}
mkdir -p "$OUT"

cd "$ROOT"
# Compile with repo-relative source paths so no build-machine path is embedded.
xcrun clang++ -std=c++17 -O2 -Wall -Wextra -Wno-missing-field-initializers \
    -I"$ROOT/WhateverXe" WhateverXeBridge/Tools/wexbridge.cpp -o "$OUT/wexbridge"
xcrun clang++ -std=c++17 -O2 -Wall -Wextra -Wno-missing-field-initializers \
    -I"$ROOT/WhateverXe" WhateverXeBridge/Tools/wexbridge-probe.cpp \
    -framework IOKit -framework CoreFoundation -o "$OUT/wexbridge-probe"

# Match the project's established host-tool packaging flow: ad-hoc sign the
# user-space executables (as CI does for XePlayer) and verify both signatures.
for tool in wexbridge wexbridge-probe; do
    codesign --force --sign - "$OUT/$tool"
    codesign --verify --strict "$OUT/$tool"
done
echo "built and ad-hoc signed $OUT/wexbridge and $OUT/wexbridge-probe"
