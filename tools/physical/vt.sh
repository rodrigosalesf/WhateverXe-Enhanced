#!/bin/bash
# Compare sampled Y/Cb/Cr values by presentation timestamp across separate sessions.
set -eu
cd_here=$(cd "$(dirname "$0")" && pwd)
if [[ $# != 4 || ( $2 != nv12 && $2 != p010 ) || ! $3 =~ ^[1-9][0-9]{0,2}$ || $3 -gt 600 ]]; then
    echo 'Usage: vt.sh FILE nv12|p010 FRAMES LOGDIR' >&2
    exit 2
fi
mkdir -p "$4"
dir=$(mktemp -d "$4/vt.XXXXXXXX")
echo "VT evidence $dir"
for trial in software automatic required builtin; do
    mode=$trial
    selector=default
    if [[ $trial == builtin ]]; then mode=required; selector=builtin; fi
    rc=0
    WEX_VT_PIXELS=1 WEX_VT_SELECTOR="$selector" "$cd_here/vt" --file "$1" --mode "$mode" \
        --frames "$3" --output-format "$2" > "$dir/$trial.log" 2>&1 || rc=$?
    echo "$rc" > "$dir/$trial.status"
    echo "VT trial=$trial exit=$rc"
    grep -v '^PIX ' "$dir/$trial.log" || :
    if (( rc >= 124 )); then exit "$rc"; fi
done
# A mismatch is diagnostic. Separate bit-exactness from observed HW selection.
pixel_format=$2
frame_count=$3
# rc=1 can indicate unknown hardware identity after a complete successful
# drain. Compare only against FFmpeg in this case. Never promote the session
# or label an unknown decoder as a software reference.
complete_pixels() {
    local trial=$1
    case $(cat "$dir/$trial.status") in
        0) return 0 ;;
        1) grep -Eq "^DECODE first=(hardware|software|unknown) last=(hardware|software|unknown) submitted=$frame_count decoded=$frame_count errors=0$" "$dir/$trial.log" &&
           grep -qx 'FAIL incomplete-or-ambiguous-evidence' "$dir/$trial.log" ;;
        *) return 1 ;;
    esac
}
compare() {
    local reference=$1 trial=$2 tag=$3
    if ! complete_pixels "$trial" || [[ $tag == software && $(cat "$dir/software.status") != 0 ]]; then
        echo "COMPARE reference=$tag trial=$trial result=inconclusive reason=session" | tee "$dir/$trial.$tag.compare"
        return
    fi
    LC_ALL=C awk -v fmt="$pixel_format" -v n="$frame_count" -v trial="$trial" -v tag="$tag" '
        function normalize(stamp, fields,a,b,r) {
            if (stamp !~ /^[0-9]+:-?[0-9]+\/[1-9][0-9]*$/) { bad=1; return stamp }
            split(stamp,fields,/[:\/]/)
            a=fields[2]+0
            if (a<0) a=-a
            b=fields[3]+0
            while (b) { r=a%b; a=b; b=r }
            return fields[1] ":" (fields[2]/a) "/" (fields[3]/a)
        }
        /^PIX / {
            $2=normalize($2)
            if (NF != 194) bad=1
            for (i=3;i<=NF;i++) if ($i !~ /^[0-9]+$/ || $i > (fmt=="p010"?1023:255)) bad=1
            if (NR == FNR) {
                if (++ref[$2] != 1) bad=1
                for (i=3;i<=NF;i++) sample[$2,i]=$i
                refs++
            } else {
                if (!($2 in ref) || ++seen[$2] != 1) bad=1
                for (i=3;i<=NF;i++) {
                    d=$i-sample[$2,i]
                    if (d<0) d=-d
                    if (d>peak) peak=d
                    total+=d
                    count++
                }
                frames++
            }
        }
        END {
            if (bad || frames!=n || refs!=n || !count)
                print "COMPARE reference=" tag " trial=" trial " result=inconclusive reason=pts-or-count"
            else
                printf "COMPARE reference=%s trial=%s result=%s samples=%d mae=%.6f max=%d\n",tag,trial,(peak?"different":"exact"),count,total/count,peak
        }' "$reference" "$dir/$trial.log" > "$dir/$trial.$tag.compare"
    cat "$dir/$trial.$tag.compare"
}
for trial in automatic required builtin; do
    compare "$dir/software.log" "$trial" software
done
if [[ -f $1.pix ]]; then
    actual=$(shasum -a 256 < "$1" | awk '{print $1}')
    if [[ -z $actual || $(head -1 "$1.pix") != "SHA256 $actual" ]]; then
        echo "COMPARE reference=ffmpeg result=inconclusive reason=clip-hash"
        exit 1
    fi
    awk -v n="$3" '/^PIX / && ++seen<=n' "$1.pix" > "$dir/reference.log"
    for trial in software automatic required builtin; do
        compare "$dir/reference.log" "$trial" ffmpeg
    done
fi
