#!/bin/bash
# net.sh <game folder> <folder for the results> <copies> [VAR=value ...] [-- options for every copy]: several copies of the lab play one race with
# each other over the network, in real time. The first one is the host. See docs/LAB.md, "Network".
# LAG, JITTER (ms), LOSS (percent): what the way between the host and each other copy has, there and back. PLAYERS: how many at each copy, "2 1 1". TYPE: the game type. SECONDS_OF_RACE; SECONDS_OF_1=9: for copy 1 only; the same with LAB_DRIVE_OF_1, LAB_DO_OF_1.
R=$(cd "$(dirname "$0")/../.." && pwd); G=$(cd "$1" && pwd); mkdir -p "$2"; O=$(cd "$2" && pwd); N=$3; shift 3
V=(); while [ $# -gt 0 ] && [ "$1" != "--" ]; do V+=("$1"); export "${1?}"; shift; done; [ "$1" = "--" ] && shift
B=${LAB_BIN:-$R/build-lab/dethrace}; PORT=${PORT:-$((20000 + RANDOM % 20000))}; read -r -a P <<< "${PLAYERS:-1 1 1 1 1 1}"
W=0; for ((i = 0; i < N; i++)); do W=$((W + ${P[i]:-1})); done
T=$(mktemp -d); K=(); trap 'kill "${K[@]}" 2>/dev/null; rm -rf "$T"' EXIT
for ((i = 0; i < N; i++)); do
    for D in "$T/$i/Library/Application Support/dethrace" "$T/$i/.config/dethrace" "$T/$i/.local/share/dethrace"; do
        mkdir -p "$D"; printf '[General]\nHires = 1\nWindowed = 1\nCdCheck = 0\nGoreCheck = 0\nCutscenes = 0\n' > "$D/dethrace.ini"
    done
    if [ $i = 0 ]; then A=(--host "--port=$PORT" "--wait-for=${WAIT:-$W}" "--game-type=${TYPE:-0}"); W3=(--net-lag=0)
    else A=("--connect=127.0.0.1:$PORT"); W3=("--net-lag=${LAG:-0}" "--net-jitter=${JITTER:-0}" "--net-loss=${LOSS:-0}"); fi
    D=LAB_DRIVE_OF_$i; DO=LAB_DO_OF_$i; S=SECONDS_OF_$i; CH=LAB_CHASE_OF_$i
    env HOME="$T/$i" LAB_OUT="$O/$i.csv" LAB_REALTIME=1 LAB_FPS="${LAB_FPS:-60}" LAB_SECONDS="${!S:-${SECONDS_OF_RACE:-20}}" LAB_DRIVE="${!D:-${LAB_DRIVE:-0:0:0.4}}" LAB_DO="${!DO:-$LAB_DO}" LAB_CHASE="${!CH:--1}" ${LAB_SAVE:+"LAB_SAVE=$O/$i.drive.csv"} \
        "$B" --platform lab --dir "$G" -hires --width=640 --height=480 "${A[@]}" "--name=COPY$i" "--local-players=${P[i]:-1}" \
        "${W3[@]}" "$@" > "$O/$i.log" 2>&1 &
    K+=($!)
done
E=0; for ((i = 0; i < N; i++)); do wait "${K[i]}"; C=$?; echo "copy $i: ended with $C"; [ $C = 0 ] || E=1; done
exit $E
