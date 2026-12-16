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
for trial in automatic required builtin; do
    if [[ $(cat "$dir/software.status") != 0 || $(cat "$dir/$trial.status") != 0 ]]; then
        echo "COMPARE trial=$trial result=inconclusive reason=session" | tee "$dir/$trial.compare"
        continue
    fi
    LC_ALL=C awk -v fmt="$2" -v n="$3" -v trial="$trial" '
        /^PIX / {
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
                print "COMPARE trial=" trial " result=inconclusive reason=pts-or-count"
            else
                printf "COMPARE trial=%s result=%s samples=%d mae=%.6f max=%d\n",trial,(peak?"different":"exact"),count,total/count,peak
        }' "$dir/software.log" "$dir/$trial.log" > "$dir/$trial.compare"
    cat "$dir/$trial.compare"
done
