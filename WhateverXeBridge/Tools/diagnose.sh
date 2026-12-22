#!/bin/sh
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 WhateverXe-Enhanced contributors
#
# Read-only diagnostics for a running system. It writes nothing, loads/unloads nothing,
# changes nvram nothing and does not reboot. Use it only on the operator's own machine
# to collect evidence for docs/bridge/TEST_RESULTS.md.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
PROBE=${WEXBRIDGE_PROBE:-"$ROOT/build/tools/wexbridge-probe"}

echo "== platform =="
uname -a 2>/dev/null || true
sw_vers 2>/dev/null || true

echo "== boot-arg flags (values omitted) =="
if [ -x "$PROBE" ]; then
    "$PROBE"
else
    echo "probe binary not built: run WhateverXeBridge/Tools/build_tools.sh"
fi

echo "== loaded kexts (filtered, read-only) =="
if command -v kmutil >/dev/null 2>&1; then
    kmutil showloaded --list-only 2>/dev/null | grep -E 'org\.b00t0x\.WhateverXe|org\.b00t0x\.AppleIntelTGLCompat|org\.watchthelight\.XeGfx|as\.vit9696\.Lilu' || true
else
    echo "kmutil not available"
fi

echo "== host bridge tool selftest =="
if [ -x "$ROOT/build/tools/wexbridge" ]; then
    "$ROOT/build/tools/wexbridge" selftest
else
    echo "host tool not built: run WhateverXeBridge/Tools/build_tools.sh"
fi
