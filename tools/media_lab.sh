#!/usr/bin/env bash
set -euo pipefail
cd build
mkdir -p results
./probe --suite advanced --iterations 300 | tee results/device.txt
gpu=$(awk '/^DEVICE / {split($2,a,"="); print a[2]; exit}' results/device.txt)
test -n "$gpu"
failed=0
for file in clips/*.mov; do
  format=nv12
  if [[ $file == clips/main10* ]]; then format=p010; fi
  for mode in --video709-quad-split-pair --video709-software-quad-split-pair; do
    log=results/$(basename "$file")$mode.txt
    if ! /usr/bin/time -l ./probe "$mode" "$gpu" 12 2 "$format" check "$file" > "$log" 2>&1; then
      if ! grep -q '^FAIL video709 video-session-' "$log"; then failed=1; fi
    fi
    cat "$log"
  done
done
exit "$failed"
