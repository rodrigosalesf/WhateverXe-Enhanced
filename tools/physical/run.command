#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
profile=${1:-QUICK}
case "$profile" in QUICK|STANDARD|EXTENDED|ADVANCED) ;; *) exit 2;; esac
out=$(mktemp -d "${TMPDIR:-/tmp}/xe.XXXXXXXX")
dest="${HOME}/Desktop/$(basename "$out")-$profile.zip"
echo "Working directory $out"
finish() {
    status=$?
    trap - EXIT
    echo "$status" > "$out/exit-code"
    /usr/bin/ditto -c -k --keepParent "$out" "$dest" && echo "$dest"
    exit "$status"
}
trap finish EXIT
shasum -a 256 -c SHA256SUMS > "$out/manifest.log"
cp version "$out/"
{ sw_vers; uname -m; sysctl hw.memsize machdep.cpu.brand_string; pmset -g batt; pmset -g therm || :; } > "$out/system.txt"
kmutil showloaded 2>/dev/null | grep -Ei 'WhateverXe|Lilu|Intel.*Graphics|AppleIntelTGLCompat' > "$out/drivers.txt" || :
sysctl -n kern.bootargs | tr ' ' '\n' | grep '^-wex-' > "$out/flags.txt" || :
gpu=$(./metal_probe --select-device)
echo "$gpu" > "$out/device"
# Avoid collecting serial numbers, display EDIDs or unrelated boot arguments.
system_profiler SPDisplaysDataType | grep -Ei 'Chipset Model|Vendor:|Device ID|Metal Support' > "$out/display.txt" || :
ioreg -r -c IOPCIDevice -l -w0 -d1 | grep -Ei '^[ |]*"((vendor|device|class)-id|class-code|model)" =' | grep -Ei '86800000|a3460000|00000300|Intel.*(TGL|Graphics)' > "$out/pci-hints.txt" || :
echo 'case,exit' > "$out/status.csv"
fail=0
run() {
    local name=$1 limit=$2 rc=0
    shift 2
    echo "$name" | tee -a "$out/stages"
    /usr/bin/perl -MPOSIX -e '
      my $seconds=shift;
      my $pid=fork; die unless defined $pid;
      if (!$pid) { POSIX::setpgid(0,0); exec @ARGV; exit 127 }
      sub abort_job { kill 9,-$pid; kill 9,$pid; waitpid $pid,0; exit 124 }
      $SIG{ALRM}=$SIG{INT}=$SIG{TERM}=\&abort_job;
      alarm $seconds; waitpid $pid,0; my $s=$?; alarm 0;
      exit(($s & 127) ? 128+($s & 127) : $s>>8);
    ' "$limit" /usr/bin/time -l "$@" > "$out/$name.log" 2> "$out/$name.err" || rc=$?
    echo "$name,$rc" >> "$out/status.csv"
    if ((rc >= 124)); then exit "$rc"; fi
    if ((rc)); then fail=1; fi
}
run probe 90 ./metal_probe --registry-id "$gpu" --iterations 300 --suite advanced
if ((fail)); then exit 1; fi
if [[ $profile == ADVANCED ]]; then
    run features 3600 bash metal.sh "$out"
else
    for file in clips/*.webm; do
        name=$(basename "$file" .webm)
        case "$profile:$name" in QUICK:*-720-30|STANDARD:*-720-30|STANDARD:*-1080-60|EXTENDED:*) ;; *) continue;; esac
        depths=3
        if [[ $profile == EXTENDED ]]; then depths="1 2 3 5"; fi
        for depth in $depths; do
            key="$name-q$depth"
            run "$key" 90 ./XePlayer.app/Contents/MacOS/XePlayer --integrated --gpu "$gpu" --trace --depth "$depth" --smoke 60 "$PWD/$file"
            count=$((3 * ${name##*-}))
            if [[ $name == *-720-30 ]]; then count=300; fi
            if ! tail -1 "$out/$key.log" | /usr/bin/perl -MJSON::PP -e '
              my $r=decode_json(<STDIN>); my $s=$r->{stream};
              exit !($r->{smokePassed} && $s->{cleanEnd} && !$s->{pending} &&
                 $s->{framesRead}==$ARGV[1] && $s->{planeSHA256} eq $ARGV[0] &&
                 $s->{skippedLate}+$r->{freshTicks}==$ARGV[1]);
            ' "$(cat "$file.sha")" "$count"; then
                echo "$key-integrity,1" >> "$out/status.csv"
                fail=1
            fi
            tail -1 "$out/$key.log" | tee -a "$out/player.jsonl"
        done
    done
    for file in clips/*.mp4; do
        name=$(basename "$file" .mp4)
        if [[ $profile == QUICK && $name != *1080* ]]; then continue; fi
        fmt=nv12
        if [[ $name == main10* ]]; then fmt=p010; fi
        run "$name" 120 bash vt.sh "$PWD/$file" "$fmt" "$((3 * ${name##*-}))" "$out"
    done
fi
if [[ -f $out/player.jsonl ]]; then (cd "$out" && "$OLDPWD/compare" *-q*.log > player.csv); fi
pmset -g batt >> "$out/system.txt"
exit "$fail"
