#!/bin/bash
set -euo pipefail
if [[ $# != 1 || -e $1 ]]; then
    echo 'Usage: nga234_capture.sh new-output-dir' >&2
    exit 2
fi
out="$1"
root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir "$out"
cat > "$out/main.c" <<'C'
#include <stddef.h>
#include <stdio.h>

__attribute__((noinline)) void wexCaptureSerializedState(const void *state, size_t length) {
    if (length == 216) {
        puts((const char *)state + 1);
    }
}

int main(void) {
    unsigned char state[216] = { 3, 0, [215] = 1 };
    wexCaptureSerializedState(state, sizeof state);
}
C
xcrun clang -O0 -g -Wall -Wextra -Werror "$out/main.c" -o "$out/capture-host"
cat > "$out/development.entitlements" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict><key>com.apple.security.get-task-allow</key><true/></dict></plist>
EOF
codesign --sign - --entitlements "$out/development.entitlements" "$out/capture-host"
python3 - "$root/tools/physical/nga234_capture.py" "$out" <<'PYTEST'
from pathlib import Path
import subprocess
import sys

module = Path(sys.argv[1])
out = Path(sys.argv[2])
capture = out / "state.bin"
argv = [
    "xcrun", "lldb", "--batch", "--no-lldbinit",
    "-o", "settings set target.disable-aslr false",
    "-o", f'command script import "{module}"',
    "-o", "breakpoint set --name wexCaptureSerializedState --skip-prologue false",
    "-o", "run",
    "-o", f'nga234-capture "{capture}"',
    "-o", "continue", "--", str(out / "capture-host"),
]
with (out / "lldb.txt").open("w") as log:
    subprocess.run(argv, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=60)
assert capture.read_bytes() == b"\x03" + bytes(214) + b"\x01"
PYTEST
