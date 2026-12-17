#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
umask 077
export LC_ALL=C
profile=${1:-QUICK}
case "$profile" in QUICK|STANDARD|EXTENDED|ADVANCED|TRANSPORT|ENERGY|STRESS|METAL|VIDEOTOOLBOX|FULL) ;; *) exit 2;; esac
out=$(mktemp -d "${TMPDIR:-/tmp}/xe.XXXXXXXX")
dest="${HOME}/Desktop/$(basename "$out")-$profile.zip"
echo "Working directory $out"
finish() {
    status=$?
    trap - EXIT
    set +e
    snapshot end
    irq_snapshot end
    if [[ -f $out/status.csv ]]; then
        perl report.pl "$out" || status=1
    fi
    echo "$status" > "$out/exit-code"
    /usr/bin/ditto -c -k --keepParent "$out" "$dest" && echo "$dest"
    exit "$status"
}
snapshot() {
    { echo "$(date -u +%FT%TZ) $1"; pmset -g batt; } >> "$out/power.txt" || :
}
irq_snapshot() {
    ioreg -l -p IOService -d 1 | grep -E '"(XELPVideoIRQ(State|Ready)|WEXE6(RPSResponseEnabled|RPSEfficientEnabled|CSBPostingConfigured|RoundingPlan|ExperimentPlan)|TGLSubmitHistorySparse|TGLH264SurfacePitchReady|TGLSchedulerPushWaitReady)"[[:space:]]*=' > "$out/irq-$1.txt" || :
}
trap finish EXIT
trap 'exit 130' INT TERM
echo "$profile" > "$out/profile"
shasum -a 256 -c SHA256SUMS > "$out/manifest.log"
cp version UUIDs "$out/"
irq_snapshot begin
{ sw_vers; uname -m; sysctl hw.memsize machdep.cpu.brand_string; pmset -g batt; pmset -g therm || :; } > "$out/system.txt"
kmutil showloaded 2>/dev/null | grep -Ei 'WhateverXe|Lilu|Intel.*Graphics|AppleIntelTGLCompat' | sed -E 's/0x[0-9A-Fa-f]+/ADDR/g' > "$out/drivers.txt"  || :
grep -i WhateverXe "$out/drivers.txt" | grep -Eio '[a-f0-9]{8}(-[a-f0-9]{4}){3}-[a-f0-9]{12}' > "$out/uuid.txt" || echo unknown > "$out/uuid.txt"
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
    snapshot "$name"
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
    last=$rc
    if ((rc)) && [[ $name != discovery-* ]]; then fail=1; fi
}
run probe 90 ./metal_probe --registry-id "$gpu" --iterations 300 --suite advanced
if ((fail)); then exit 1; fi
player=./XePlayer.app/Contents/MacOS/XePlayer
has() { [[ $profile == FULL || $profile == "$1" ]]; }
# Keep SHA work out of all timing comparisons.
play() {
    local label=$1 reference=$2 expected=$3 seconds=$4
    shift 4
    local trace=""
    if [[ $reference != - ]]; then trace=--trace; fi
    run "$label" "$((seconds+40))" "$player" --gpu "$gpu" --smoke "$seconds" ${trace:+"$trace"} "$@" "$PWD/$file"
    if ((last)); then return 0; fi
    if ! tail -1 "$out/$label.log" | perl -MJSON::PP -e '
        my $r=decode_json(<STDIN>); my $s=$r->{stream};
        if ($ARGV[0] ne "-") {
           open my $f,"<",$ARGV[0] or die; chomp(my $sha=<$f>);
           if ($ARGV[0] =~ /[.]planar$/) {
               my ($height)=$ARGV[0]=~ /-(720|1080|1440|2160)-/;
               die "GPU codes" unless $height && $r->{firstFrameCodesVerified} == $height*$height*16/9*1.5;
           }
           die "hash" unless $sha =~ /^[a-f0-9]{64}$/ && $s->{planeSHA256} eq $sha;
        }
        exit !($r->{smokePassed} && $s->{cleanEnd} && !$s->{pending} &&
           $s->{framesRead}==$ARGV[1] && $s->{skippedLate}+$r->{freshTicks}==$ARGV[1]);
    ' "$reference" "$expected"; then
        echo "$label-integrity,1" >> "$out/status.csv"
        fail=1
        last=1
    fi
    tail -1 "$out/$label.log" | tee -a "$out/player.jsonl"
}
if has ENERGY; then run energy 1150 bash energy.sh "$out"; fi
if has QUICK || has STANDARD || has EXTENDED; then
    for spec in 720-30 1080-30 1080-60 1440-30 1440-60 2160-24 2160-30 2160-60; do
        if [[ $profile == QUICK && $spec != 720-30 ]]; then continue; fi
        if [[ $profile == STANDARD && $spec != 720-30 && $spec != 1080-60 ]]; then continue; fi
        n=$((3 * ${spec##*-}))
        if [[ $spec == 720-30 ]]; then n=300; fi
        for file in clips/*-"$spec".webm; do
            name=$(basename "$file" .webm)
            play "$name-check" "$file.sha" "$n" 90 --integrated
            if [[ $profile == QUICK ]]; then continue; fi
            play "$name-planar-check" "$file.planar" "$n" 90 --integrated --planar
            depths=3
            if has EXTENDED; then depths="1 2 3 5"; fi
            for depth in $depths; do
                play "$name-q$depth" - "$n" 90 --integrated --depth "$depth"
            done
            play "$name-warm" - "$n" 90 --integrated --depth 3 --warmup
            play "$name-adaptive" - "$n" 90 --integrated --depth 3 --warmup --adaptive
            play "$name-planar" - "$n" 90 --integrated --depth 3 --warmup --adaptive --planar
            if [[ $name == vp9* ]]; then
                play "$name-native-pack-check" "$file.sha" "$n" 90 --integrated --native-vp9
                play "$name-native-pack" - "$n" 90 --integrated --warmup --adaptive --native-vp9
                play "$name-native-check" "$file.planar" "$n" 90 --integrated --planar --native-vp9
                play "$name-native" - "$n" 90 --integrated --depth 3 --warmup --adaptive --planar --native-vp9
                play "$name-borrowed-check" "$file.planar" "$n" 90 --integrated --borrowed
                if ((last == 0)); then
                    play "$name-borrowed" - "$n" 90 --integrated --warmup --adaptive --borrowed
                    play "$name-borrowed-repeat" - "$n" 90 --integrated --warmup --adaptive --borrowed
                fi
                play "$name-native-repeat" - "$n" 90 --integrated --warmup --adaptive --planar --native-vp9
                play "$name-native-pack-repeat" - "$n" 90 --integrated --warmup --adaptive --native-vp9
            else
                play "$name-dav1d-check" "$file.planar" "$n" 90 --integrated --dav1d-planes
                if ((last == 0)); then
                    play "$name-dav1d" - "$n" 90 --integrated --warmup --adaptive --dav1d-planes
                    play "$name-dav1d-repeat" - "$n" 90 --integrated --warmup --adaptive --dav1d-planes
                fi
            fi
            play "$name-planar-repeat" - "$n" 90 --integrated --warmup --adaptive --planar
            play "$name-adaptive-repeat" - "$n" 90 --integrated --warmup --adaptive
            play "$name-q3-repeat" - "$n" 90 --integrated --depth 3
            if [[ $spec == 2160-60 || $spec == 1080-60 ]]; then
                for threads in 2 4 6; do
                    play "$name-t$threads" - "$n" 90 --integrated --depth 3 --warmup --adaptive --threads "$threads"
                done
            fi
        done
    done
fi
if has STANDARD; then
    file=clips/vp9-8-720-30.webm
    play audio - 300 60 --integrated --soundtrack "$PWD/clips/tone.m4a"
fi
if has QUICK || has STANDARD || has EXTENDED || has VIDEOTOOLBOX; then
    for file in clips/{h264,hevc,main10}-*.mp4; do
        name=$(basename "$file" .mp4)
        if [[ $profile == QUICK && $name != *1080* ]]; then continue; fi
        fmt=nv12
        if [[ $name == main10* ]]; then fmt=p010; fi
        n=$((3 * ${name##*-}))
        run "$name" 180 bash vt.sh "$PWD/$file" "$fmt" "$n" "$out"
        if [[ $profile != QUICK ]]; then
            play "$name-required" - "$n" 90 --vt-required --warmup
            play "$name-auto" - "$n" 90 --vt-auto --warmup
        fi
    done
fi
if has VIDEOTOOLBOX; then
    for file in clips/*.ivf clips/*.fixture.mp4; do
        for mode in required auto; do
            for reg in default request; do
                for n in 1 30; do
                    WEX_VT_REGISTRATION=$reg play "discovery-${file##*/}-$mode-$reg-$n" - "$n" 40 "--vt-$mode" --warmup --limit "$n"
                    if ((last)); then break; fi
                done
            done
        done
    done
fi
if has TRANSPORT; then
    for file in clips/*-{720-30,1080-60,2160-60}.webm; do
        name=$(basename "$file" .webm)
        mkdir "$out/$name"
        run "$name-transport" 360 bash transport.sh "$PWD/$file" "$out/$name"
    done
fi
if has STRESS; then
    for spec in 720-30 1080-30 1080-60 1440-60 2160-30 2160-60; do
        span=3
        if [[ $spec == 720-30 ]]; then span=10; fi
        for file in clips/*-"$spec".webm; do
            name=$(basename "$file" .webm)
            durations="$span 60"
            if [[ $spec == 1080-60 || $spec == 2160-60 ]]; then durations="$durations 300 600"; fi
            for duration in $durations; do
                label="$name-stress-$duration"
                play "$label" - "$((duration * ${spec##*-}))" "$((duration + 20))" --integrated --adaptive --warmup --passes "$((duration/span))"
                # Gate longer trials, allowing launch overhead on the short pilot only.
                if ((last)) || ! tail -1 "$out/$label.log" | perl -MJSON::PP -e '
                    my $r=decode_json(<STDIN>); my $n=$r->{stream}{framesRead};
                    exit !($n && $r->{positivePresentationTimes} >= .98*$n &&
                        $r->{elapsedSeconds} <= 1.03*$ARGV[0]+1);
                ' "$duration"; then
                    echo "$label" >> "$out/gates-stopped"
                    break
                fi
            done
        done
    done
fi
if has ADVANCED || has METAL; then
    for file in clips/*-720-30.webm; do
        play "$(basename "$file" .webm)-heap" "$file.planar" 300 90 --integrated --heap
    done
    run features 5400 bash metal.sh "$out"
fi
exit "$fail"
