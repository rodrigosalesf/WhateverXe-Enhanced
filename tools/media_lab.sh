#!/usr/bin/env bash
set -euo pipefail
cd build
mkdir -p results
./probe --suite advanced --iterations 300 | tee results/device.txt
gpu=$(awk '/^DEVICE / {split($2,a,"="); print a[2]; exit}' results/device.txt)
test -n "$gpu"
failed=0
for feature in argument simd threadgroup heap array fence event archive indirect; do
  log="results/$feature.txt"
  if ! ./features "$feature" 300 > "$log" 2>&1; then
    echo "Feature did not complete: $feature"
    if ! grep -q '^FAIL ' "$log" || grep -Eq 'pixel-|timeout|execution' "$log"; then failed=1; fi
  fi
  cat "$log"
done
for file in clips/*.mov clips/*.mp4; do
  format=nv12
  if [[ $file == clips/main10* ]]; then format=p010; fi
  for mode in --video709-quad-split-pair --video709-software-quad-split-pair; do
    log=results/$(basename "$file")$mode.txt
    echo "$log"
    if ! /usr/bin/time -l ./probe "$mode" "$gpu" 12 2 "$format" check "$file" > "$log" 2>&1; then
      if [[ $file == clips/vp9* ]] && grep -Eq '^FAIL video709 video-(track|start|incomplete|session-)' "$log"; then
        echo 'VP9 input or session unavailable'
      elif [[ $mode != --video709-quad-split-pair ]] || ! grep -Eq '^FAIL video709 video-session--(12906|12913)$' "$log"; then
        failed=1
      fi
    fi
    cat "$log"
  done
done
python3 ../tools/media_compare.py "$gpu" | tee results/comparison.txt
exit "$failed"
