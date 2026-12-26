#!/bin/bash
# same.sh <copy of the game folder> <lab program before> <lab program after>
# Drives six races with both programs and says whether every frame is the same, for changes that must not change the game.
# Both programs: same build options, sound off. About one run in ten differs a little from itself, always in the same few ways (docs/LAB.md), so a
# race that differs is driven again, up to 6 times: it is the same if one drive of each program gives the same result.
GAME=$1; A=$2; B=$3; T=$(mktemp -d); bad=0; n=0
while read -r settings; do
    n=$((n + 1)); r=DIFFERENT; : > "$T/A.sums"; : > "$T/B.sums"
    for try in 1 2 3 4 5 6; do
    for p in A B; do
        rm -f "$T/$p.csv" "$T/$p.d.csv"
        env HOME="$T" LAB_OUT="$T/$p.csv" LAB_SAVE="$T/$p.d.csv" LAB_SECONDS=20 $settings "${!p}" --platform lab --quickstart --dir "$GAME" -hires --width=640 --height=480 > "$T/$p.log" 2>&1
        # without the head and the real time
        awk -F, '/^#/{next} !k{for(i=1;i<=NF;i++)if($i=="real_ms")k=i} {$k="";print}' "$T/$p.d.csv" > "$T/$p.x"
        [ -s "$T/$p.x" ] && [ -s "$T/$p.csv" ] || { tail -5 "$T/$p.log"; echo "$n: no drive from program $p"; exit 2; }
        cat "$T/$p.csv" "$T/$p.x" | cksum >> "$T/$p.sums"
    done
    if grep -qxFf "$T/A.sums" "$T/B.sums"; then r=same; break; fi
    done
    [ $r = same ] || bad=1
    echo "$n $r (tries: $try), $(wc -l < "$T/A.x") frames: $settings"
done <<'R'
LAB_CAR=19 LAB_RACE=1 LAB_DRIVE=0:0.3:0.3
LAB_CAR=0 LAB_RACE=0 LAB_DRIVE=0:0:1,6:0.8:1,12:-1:0.6
LAB_CAR=7 LAB_RACE=5 LAB_FPS=60 LAB_DRIVE=0:0:0.7,5:0:-1,10:0.5:-0.5
LAB_CAR=19 LAB_RACE=12 LAB_FPS=240 LAB_DRIVE=0:0.1:1
LAB_CAR=3 LAB_RACE=20 LAB_FPS=30 LAB_DRIVE=0:-0.2:1,9:1:1
LAB_CAR=1 LAB_RACE=9 LAB_JITTER=3 LAB_DRIVE=0:0:1,8:0.3:0.5,15:0:-0.4
R
rm -r "$T"
exit $bad
