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
    if ! grep -q '^FAIL ' "$log" || grep -Eq '^submitted|pixel-|timeout|execution' "$log"; then failed=1; fi
  fi
  cat "$log"
done
for file in clips/*.mov clips/*.mp4; do
  format=nv12
  if [[ $file == clips/main10* ]]; then format=p010; fi
  prefix=--video709
  if [[ $file == clips/main10-bt2020* ]]; then prefix=--video2020; fi
  for mode in "$prefix-quad-split-pair" "$prefix-software-quad-split-pair"; do
    log=results/$(basename "$file")$mode.txt
    echo "$log"
    if ! /usr/bin/time -l ./probe "$mode" "$gpu" 12 2 "$format" check "$file" > "$log" 2>&1; then
      if [[ $file == clips/vp9* || $file == clips/av1* ]] && grep -Eq '^FAIL video709 video-(track|start|incomplete|session-)' "$log"; then
        echo 'Optional codec input or session unavailable'
      elif [[ $mode != "$prefix-quad-split-pair" ]] || ! grep -Eq '^FAIL video709 video-session--(12906|12913)$' "$log"; then
        failed=1
      fi
    fi
    cat "$log"
  done
done
# Separate processes exercise shared device contention. The order of work
# within each queue remains unchanged. Check the exit status of every child.
./probe --suite advanced --iterations 1000 > results/graphics.txt 2>&1 &
graphics=$!
./probe --video709-software-quad-split-pair "$gpu" 300 2 nv12 check clips/h264-1920x1080-60.mov > results/first.txt 2>&1 &
first=$!
./probe --video709-software-quad-split-pair "$gpu" 300 3 nv12 check clips/h264-1920x1080-60.mov > results/second.txt 2>&1 &
second=$!
for pid in "$graphics" "$first" "$second"; do
  wait "$pid" || failed=1
done
cat results/{graphics,first,second}.txt
# Deliberately end input with work outstanding, then reopen in the comparison.
rc=0
./probe --video709-software-quad-split-pair "$gpu" 13 2 nv12 check clips/h264-1920x1080-30.mov > results/short.txt 2>&1 || rc=$?
test "$rc" -eq 1
grep -q '^FAIL video709 video-incomplete' results/short.txt
rc=0
./probe --video709-software-quad-split-pair "$gpu" 1 2 p010 check clips/main10-bt2020-1920x1080-30.mp4 > results/matrix-rejection.txt 2>&1 || rc=$?
test "$rc" -eq 1
grep -q '^FAIL video709 video-color-tags-wide-false' results/matrix-rejection.txt
python3 ../tools/media_compare.py "$gpu" | tee results/comparison.txt
exit "$failed"
