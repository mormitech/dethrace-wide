#!/bin/bash
# mac-release.sh <version> [--publish | commit]: the Mac file of a release, which is only made on a Mac, never on GitHub.
#   tools/mac-release.sh v1.2.4            builds and checks the file from the tag v1.2.4
#   tools/mac-release.sh v1.2.4 --publish  the same, then pushes the tag, waits for GitHub's Windows and Linux files, and adds the Mac file to the release
#   tools/mac-release.sh v0.0.0 HEAD       a try, from any commit; nothing is published
# Before: notes in docs/RELEASE_NOTES.md, main is pushed and green on GitHub, and "git tag v1.2.4". Needs Xcode, cmake, ninja; for --publish also gh.
# Everything is made in /private/tmp/dethrace-mac-release, so the program does not contain the name of anybody's home folder. SDL is kept there for the next time.
set -euo pipefail
REPO=mormitech/dethrace-wide
R=$(cd "$(dirname "$0")/.." && pwd); V=${1:?which version?}; PUBLISH=0; FROM="refs/tags/$V"
case "${2:-}" in --publish) PUBLISH=1 ;; "") ;; *) FROM=$2 ;; esac
W=${DETHRACE_RELEASE_FOLDER:-/private/tmp/dethrace-mac-release}; mkdir -p "$W"; W=$(cd "$W" && pwd -P)
fail() { echo "FAIL: $*"; exit 1; }
[[ "$V" =~ ^v[0-9]+\.[0-9]+\.[0-9]+(-beta\.[0-9]+)?$ ]] || fail "not a version: $V"
COMMIT=$(git -C "$R" rev-parse --verify -q "$FROM^{commit}") || fail "there is no $FROM"
if [ $PUBLISH = 1 ]; then
    gh auth status > /dev/null 2>&1 || fail "gh is not signed in"
    git -C "$R" fetch -q origin main && [ "$COMMIT" = "$(git -C "$R" rev-parse origin/main)" ] || fail "$V is not what is in main on GitHub"
fi

export DEVELOPER_DIR=${DEVELOPER_DIR:-/Applications/Xcode.app/Contents/Developer} MACOSX_DEPLOYMENT_TARGET=26.0
SDKROOT=$(xcrun --sdk macosx --show-sdk-path); export SDKROOT
BOTH=(-GNinja "-DCMAKE_OSX_SYSROOT=$SDKROOT" "-DCMAKE_OSX_ARCHITECTURES=x86_64;arm64")

# SDL, in the versions that GitHub uses for the other systems
wanted() { git -C "$R" show "$COMMIT:.github/workflows/workflow.yaml" | sed -n "s/^ *$1: *\([0-9.]*\) *$/\1/p"; }
sdl() { # folder, repository, name of its version in the workflow, options
    local v p; v=$(wanted "$3"); [ -n "$v" ] || fail "no $3 in workflow.yaml"; p=$W/sdl/$1-$v
    export "$4=$p" "CMAKE_PREFIX_PATH=$p${CMAKE_PREFIX_PATH:+:$CMAKE_PREFIX_PATH}"
    if [ ! -f "$p/done" ]; then
        rm -rf "$W/$1" "$p"
        { git -c advice.detachedHead=false clone -q --depth 1 -b "release-$v" "https://github.com/libsdl-org/$2.git" "$W/$1" \
            && cmake -S "$W/$1" -B "$W/$1/b" "${BOTH[@]}" -DCMAKE_BUILD_TYPE=Release "-DCMAKE_INSTALL_PREFIX=$p" -DCMAKE_INSTALL_LIBDIR=lib "${@:5}" \
            && cmake --build "$W/$1/b" && cmake --install "$W/$1/b"; } > "$W/$1.log" 2>&1 || { tail -20 "$W/$1.log"; fail "$2 $v does not build"; }
        touch "$p/done"
    fi
    echo "ok: $2 $v"
}
unset CMAKE_PREFIX_PATH
sdl sdl3 SDL version SDL3_ROOT -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF
sdl sdl2 sdl2-compat version-sdl2-compat SDL2_ROOT -DSDL2COMPAT_TESTS=OFF
sdl sdl1 sdl12-compat version-sdl12-compat SDL_ROOT -DSDL12TESTS=OFF

# The game, from a clean copy of that commit
rm -rf "$W/src"; git -c advice.detachedHead=false clone -q --no-checkout "$R" "$W/src"; cd "$W/src"
git fetch -q "$R" "$COMMIT"; git checkout -q "$COMMIT"
git config submodule.lib/BRender-v1.3.2.url "$R/lib/BRender-v1.3.2" # what is there need not be loaded again; the commit is the one of the release
git -c protocol.file.allow=always submodule update -q --init --recursive
echo "$V" > VERSION
{ cmake -B build "${BOTH[@]}" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DBUILD_TESTS=ON -DDETHRACE_WERROR=ON -DCMAKE_POLICY_DEFAULT_CMP0074=NEW -DDETHRACE_INSTALL=ON \
    -DDETHRACE_PACKAGE_PLATFORM=MacOS -DDETHRACE_PACKAGE_ARCH=arm64-x64 -DDETHRACE_PLATFORM_SDL1=ON -DDETHRACE_PLATFORM_SDL2=ON -DDETHRACE_PLATFORM_SDL3=ON \
    -DDETHRACE_PLATFORM_SDL_DYNAMIC=ON && cmake --build build; } > "$W/game.log" 2>&1 || { grep -E "error|FAILED" "$W/game.log" | head -20; fail "the game does not build: $W/game.log"; }
echo "ok: built $V from $COMMIT"
mkdir -p "$W/home"
HOME="$W/home" ctest --test-dir build -j 4 --output-on-failure --no-tests=error > "$W/test.log" 2>&1 || { tail -40 "$W/test.log"; fail "tests"; }
echo "ok: $(grep 'tests passed' "$W/test.log")"
for i in 1 2 3 4 5; do (cd build && cpack .) >> "$W/game.log" 2>&1 && break; [ "$i" != 5 ] || fail "cpack: $W/game.log"; sleep 1; done # the disk image sometimes fails
DMG=$W/src/build/dist/dethrace-$V-macos-arm64-x64.dmg; [ -f "$DMG" ] || fail "no $DMG"

# What is in it
M=$W/image; mkdir -p "$M"; hdiutil attach -nobrowse -readonly -mountpoint "$M" "$DMG" > /dev/null 2>&1 || fail "the image does not open"
trap 'for i in 1 2 3 4 5; do hdiutil detach "$M" > /dev/null 2>&1 && break; sleep 2; done' EXIT
has() { strings -a "$1" > "$W/strings"; grep -q "${@:2}" "$W/strings"; } # not with a pipe: grep -q ends early, and pipefail calls that a failure
programs=0
while IFS= read -r -d '' f; do
    case "$(file -b "$f")" in *Mach-O*) ;; *) continue ;; esac
    programs=$((programs + 1)); n=${f#"$M"/}
    [ "$(lipo -archs "$f" | tr ' ' '\n' | sort | tr '\n' ' ')" = "arm64 x86_64 " ] || fail "$n: not for both processor types"
    [ "$(otool -l "$f" | awk '/minos/{print $2}' | sort -u)" = "$MACOSX_DEPLOYMENT_TARGET" ] || fail "$n: not for macOS $MACOSX_DEPLOYMENT_TARGET"
    codesign -v "$f" 2> /dev/null || fail "$n: signature"
    if has "$f" -F "/Users/$(id -un)"; then fail "$n: contains the path of a home folder"; fi
done < <(find "$M" -type f -print0)
[ "$programs" = 3 ] || fail "$programs programs and libraries in the image, not 3"
G=$(find "$M" -type f -path "*/Contents/MacOS/Deth Race"); [ -f "$G" ] || fail "no program in the image"
has "$G" -xF "$V" || fail "the program does not say $V"
has "$(dirname "$G")/libSDL3.0.dylib" -F "SDL-$(wanted version)-" || fail "another version of SDL in the image"
echo "ok: contents of the image"
shasum -a 256 "$DMG"
[ $PUBLISH = 1 ] || exit 0

git -C "$R" push -q origin "refs/tags/$V"
echo "the tag is pushed, GitHub builds the other files (6 to 12 minutes)"
for ((i = 0; i < 90; i++)); do
    [ "$(gh release view "$V" --repo $REPO --json assets -q '.assets | length' 2> /dev/null || echo 0)" -ge 4 ] && break
    sleep 20
done
[ $i -lt 90 ] || fail "GitHub's files did not come in 30 minutes. When they are there: gh release upload $V $DMG --repo $REPO"
gh release upload "$V" "$DMG" --repo $REPO --clobber
[ "$(gh release view "$V" --repo $REPO --json assets -q ".assets[] | select(.name == \"$(basename "$DMG")\") | .digest")" = "sha256:$(shasum -a 256 "$DMG" | cut -d' ' -f1)" ] || fail "the file on GitHub is not the one from here"
echo "ok: published: https://github.com/$REPO/releases/tag/$V"
