#!/bin/sh
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 WhateverXe-Enhanced contributors
#
# Builds the host-only WhateverXeBridge tools into a chosen directory (default build/tools).
# Nothing here builds or loads a kext. Output is three host binaries for the build machine:
#   wexbridge            selftest / simulate / capabilities / e2e / version
#   wexbridge-probe      read-only IOKit discovery (links IOKit + CoreFoundation)
#   wexbridge-firstlight owner-contract operation executed on the GPU through Metal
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
# Objective-C++ because the Metal API is Objective-C; the bridge contract it drives is the
# same C++ header the kernel transport and the host tests use.
xcrun clang++ -std=c++17 -O2 -Wall -Wextra -Wno-missing-field-initializers -fobjc-arc \
    -I"$ROOT/WhateverXe" WhateverXeBridge/Tools/wexbridge_firstlight.mm \
    -framework Metal -framework Foundation -framework IOKit -framework IOSurface \
    -o "$OUT/wexbridge-firstlight"

# Match the project's established host-tool packaging flow: ad-hoc sign the
# user-space executables (as CI does for XePlayer) and verify both signatures.
for tool in wexbridge wexbridge-probe wexbridge-firstlight; do
    codesign --force --sign - "$OUT/$tool"
    codesign --verify --strict "$OUT/$tool"
done
echo "built and ad-hoc signed $OUT/wexbridge, $OUT/wexbridge-probe and $OUT/wexbridge-firstlight"
