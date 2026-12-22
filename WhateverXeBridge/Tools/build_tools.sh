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
echo "built $OUT/wexbridge and $OUT/wexbridge-probe"
