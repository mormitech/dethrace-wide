#!/bin/bash
# same.sh <copy of the game folder> <lab program before> <lab program after>
# Drives twelve races with both programs, side by side, and says whether every frame is the same, for changes that must not change the game.
# Both programs: same build options, sound off. About one run in ten differs a little from itself, always in the same few ways (docs/LAB.md), so a
# race that differs is driven again, up to 6 times: it is the same if one drive of each program gives the same result.
GAME=$1; A=$2; B=$3; T=$(mktemp -d); bad=0; n=0
race() { # number, settings
    local D=$T/$1 settings=$2 r=DIFFERENT try p
    mkdir "$D"; : > "$D/A.sums"; : > "$D/B.sums"
    for try in 1 2 3 4 5 6; do
        for p in A B; do
            rm -f "$D/$p.csv" "$D/$p.d.csv"
            env HOME="$D" LAB_OUT="$D/$p.csv" LAB_SAVE="$D/$p.d.csv" LAB_SECONDS=20 $settings "${!p}" --platform lab --quickstart --dir "$GAME" -hires --width=640 --height=480 > "$D/$p.log" 2>&1
            # without the head, the real time, and the columns about the network, which older programs do not have
            awk -F, '/^#/{next} !h{h=1;for(i=1;i<=NF;i++)if($i=="real_ms"||$i~/^net/)k[i]=1} {for(i in k)$i="";sub(/ +$/,"");print}' "$D/$p.d.csv" > "$D/$p.x"
            [ -s "$D/$p.x" ] && [ -s "$D/$p.csv" ] || { tail -5 "$D/$p.log"; echo "$1: no drive from program $p"; return 2; }
            cat "$D/$p.csv" "$D/$p.x" | cksum >> "$D/$p.sums"
        done
        if grep -qxFf "$D/A.sums" "$D/B.sums"; then r=same; break; fi
    done
    echo "$1 $r (tries: $try), $(wc -l < "$D/A.x") frames: $settings"
    [ $r = same ]
}
K=()
# the last six are for the camera: reversing, crashes, slides, the right stick, the keyboard
while read -r settings; do
    n=$((n + 1)); race $n "$settings" & K+=($!)
done <<'R'
LAB_CAR=19 LAB_RACE=1 LAB_DRIVE=0:0.3:0.3
LAB_CAR=0 LAB_RACE=0 LAB_DRIVE=0:0:1,6:0.8:1,12:-1:0.6
LAB_CAR=7 LAB_RACE=5 LAB_FPS=60 LAB_DRIVE=0:0:0.7,5:0:-1,10:0.5:-0.5
LAB_CAR=19 LAB_RACE=12 LAB_FPS=240 LAB_DRIVE=0:0.1:1
LAB_CAR=3 LAB_RACE=20 LAB_FPS=30 LAB_DRIVE=0:-0.2:1,9:1:1
LAB_CAR=1 LAB_RACE=9 LAB_JITTER=3 LAB_DRIVE=0:0:1,8:0.3:0.5,15:0:-0.4
LAB_CAR=0 LAB_RACE=0 LAB_DRIVE=0:0:1,4:0:-1,11:0:1,14:0:-1
LAB_CAR=0 LAB_RACE=0 LAB_DRIVE=0:0:1,3:1:1,5:-1:1,7:1:-1,12:0.4:-1,16:0:1 LAB_FPS=60
LAB_CAR=7 LAB_RACE=5 LAB_DRIVE=0:0:-1,8:0:1,12:0:-1 LAB_LOOK=2:1:0,3:0:0,6.5:-0.6:0.4,7:0:0,13.8:1:0,14.2:0:0
LAB_CAR=19 LAB_RACE=12 LAB_DRIVE=0:0:1,9:0:-1 LAB_LOOK=1:0.5:0,2:0:0,5:0:1,6:0:0,10.5:0.7:0,10.8:0:0 LAB_FPS=30
LAB_PADS=0 LAB_CAR=0 LAB_RACE=0 LAB_MENU_RACE=0:key_200+5,6:key_208+6,13:key_200+3
LAB_CAR=3 LAB_RACE=20 LAB_DRIVE=0:1:1,6:0:-1,9:0:0,10:0:-1,13:0:0,14:0:1 LAB_FPS=240 LAB_LOOK=12:1:0,12.4:0:0
R
for k in "${K[@]}"; do wait "$k" || bad=1; done
rm -r "$T"
exit $bad
