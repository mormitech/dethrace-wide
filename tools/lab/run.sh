#!/bin/bash
# run.sh <game folder> <out.csv> [VAR=value ...]: one drive in the lab, see docs/LAB.md. Uses its own settings, not the player's.
set -e
R=$(cd "$(dirname "$0")/../.." && pwd); G=$(cd "$1" && pwd); O=$2; shift 2
H=$(mktemp -d); trap 'rm -rf "$H"' EXIT
for D in "$H/Library/Application Support/dethrace" "$H/.config/dethrace" "$H/.local/share/dethrace"; do
    mkdir -p "$D"; printf '[General]\nHires = 1\nWindowed = 1\nCdCheck = 0\nGoreCheck = 0\nCutscenes = 0\n' > "$D/dethrace.ini"
done
case $O in /*) ;; *) O=$PWD/$O ;; esac
rm -f "$O"
env HOME="$H" LAB_OUT="$O" "$@" "${LAB_BIN:-$R/build-lab/dethrace}" --platform lab --quickstart --dir "$G" -hires --width=640 --height=480 > "$O.log" 2>&1 || { tail -5 "$O.log"; exit 1; }
