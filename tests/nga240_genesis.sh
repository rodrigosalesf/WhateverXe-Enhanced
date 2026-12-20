#!/bin/bash
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
scratch="$(mktemp -d)"
xcrun swift test --package-path "$root/tools/physical/nga240-genesis" --scratch-path "$scratch"
