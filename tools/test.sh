#!/bin/bash
# test.sh [copy of the game folder]: builds the lab twice, one time with AddressSanitizer, and runs all automatic tests with both. The game itself,
# with and without the network, is only built: other parts of the code belong to it. On a Mac also: is every
# variable in docs/VARIABLES.md? With a copy of the game folder also drives in the lab: three races, and a network game of two copies. See docs/TESTING.md.
R=$(cd "$(dirname "$0")/.." && pwd); cd "$R" || exit 1; GAME=${1:+$(cd "$1" && pwd)}; T=$(mktemp -d); bad=0
trap 'rm -rf "$T"' EXIT
C=(-GNinja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DDETHRACE_PLATFORM_LAB=ON -DDETHRACE_PLATFORM_SDL2=OFF -DDETHRACE_SOUND_ENABLED=OFF -DBUILD_TESTS=ON)
L=/Library/Developer/CommandLineTools # on a Mac: AddressSanitizer of Xcode 26 hangs at the start on macOS 27, the one of the command line tools does not
[ -x $L/usr/bin/clang ] && C+=("-DCMAKE_C_COMPILER=$L/usr/bin/clang" "-DCMAKE_OSX_SYSROOT=$L/SDKs/MacOSX.sdk")

all() { # folder, what for, options: build and test. Each with a home folder of its own, or both would make the same video at the same time
    mkdir -p "$T/$1"
    { cmake -B "$1" "${C[@]}" $3 && cmake --build "$1"; } > "$T/$1.log" 2>&1 || { tail -30 "$T/$1.log"; echo "FAIL: $2: does not build"; return 1; }
    HOME="$T/$1" TMPDIR="$T/$1" ASAN_OPTIONS=detect_leaks=0 ctest --test-dir "$1" -j 4 --output-on-failure --no-tests=error > "$T/$1.log" 2>&1 || { cat "$T/$1.log"; echo "FAIL: $2"; return 1; }
    echo "ok: $2: $(grep 'tests passed' "$T/$1.log")"
}
game() { # folder, what for, options: only build
    { cmake -B "$1" "${C[@]}" -DBUILD_TESTS=OFF -DDETHRACE_PLATFORM_LAB=OFF -DDETHRACE_PLATFORM_SDL2=ON -DDETHRACE_SOUND_ENABLED=ON $3 && cmake --build "$1"; } > "$T/$1.log" 2>&1 || { grep -E 'error|Error' "$T/$1.log" | head -20 | cut -c1-200; echo "FAIL: $2: does not build"; return 1; }
    echo "ok: $2 builds"
}
variables() { # is it written down for every variable whether each player has their own (docs/VARIABLES.md)? Needs a build without optimisation
    [ "$(uname)" = Darwin ] || return 0
    { cmake -B build-test-debug "${C[@]}" -DBUILD_TESTS=OFF -DCMAKE_BUILD_TYPE=Debug -DDETHRACE_PLATFORM_LAB=OFF -DDETHRACE_PLATFORM_SDL2=ON -DDETHRACE_SOUND_ENABLED=ON && cmake --build build-test-debug; } > "$T/debug.log" 2>&1 || { grep -E 'error|Error' "$T/debug.log" | head -20; echo "FAIL: debug build"; return 1; }
    python3 tools/globals/check.py build-test-debug > "$T/variables.log" && echo "ok: every variable has its group" || { cat "$T/variables.log"; echo "FAIL: tools/globals/groups.txt"; return 1; }
}
all build-test "normal build" & a=$!
all build-test-asan "AddressSanitizer" -DDETHRACE_ASAN=ON & b=$!
game build-test-game "the game" & c=$!
game build-test-game-alone "the game without the network" -DDETHRACE_NET_ENABLED=OFF & d=$!
variables & e=$!
for k in $a $b $c $d $e; do wait "$k" || bad=1; done

if [ -n "$GAME" ] && [ $bad = 0 ]; then
    export LAB_BIN=$R/build-test-asan/dethrace ASAN_OPTIONS=detect_leaks=0; K=()
    drive() { tools/lab/run.sh "$GAME" "$T/$1.csv" LAB_SECONDS=15 "LAB_RACE=$1" "LAB_CAR=$2" "LAB_DRIVE=$3" && echo "ok: drive in race $1" || { echo "FAIL: drive in race $1"; return 1; }; }
    drive 0 0 "0:0:1,6:0.8:1,12:-1:0.6" & K+=($!)
    drive 5 7 "0:0:0.7,5:0:-1,10:0.5:-0.5" & K+=($!)
    drive 12 19 "0:0.1:1" & K+=($!)
    { SECONDS_OF_RACE=15 TYPE=7 tools/lab/net.sh "$GAME" "$T/net" 2 > "$T/net.log" 2>&1 && echo "ok: network game" || { cat "$T/net.log"; tail -20 "$T"/net/*.log; echo "FAIL: network game"; exit 1; }; } & K+=($!)
    for k in "${K[@]}"; do wait "$k" || bad=1; done
fi
[ $bad = 0 ] && echo "ALL OK" || echo "SOMETHING FAILED"
exit $bad
