#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# docker/build.sh SDL_SOURCE: builds dist/linux-x86_64 and dist/windows-x86_64 in a container.
set -e; here=$(cd "$(dirname "$0")/.." && pwd); sdl=$(cd "$1" && pwd); docker=${DOCKER:-docker}
for os in linux windows; do $docker build -q -t oniro-emulator-ui-$os -f "$here/docker/$os.Dockerfile" "$here/docker" >/dev/null & done; wait
mkdir -p "$here"/build "$here"/dist
one() { # name, cmake options...
  local n=$1; shift
  $docker run --rm -u "$(id -u):$(id -g)" -v "$here:/src" -v "$sdl:/sdl:ro" "oniro-emulator-ui-${n%%-*}" bash -c '
    set -e; n=$1; shift; cmake -S /src -B /src/build/$n -G Ninja -DCMAKE_BUILD_TYPE=Release -DSDL_SOURCE=/sdl "$@" >/src/build/$n.log
    ninja -C /src/build/$n oniro-emulator-ui >>/src/build/$n.log || { grep -E "error|warning|FAILED" -A5 /src/build/$n.log | head -60; exit 1; }
    grep -E "/src/src/.*warning" -A4 /src/build/$n.log || true' _ "$n" "$@"
}
one linux-x86_64 & a=$!
one windows-x86_64 -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc-posix \
  -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++-posix -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres & b=$!
wait $a; wait $b
for t in linux-x86_64: windows-x86_64:.exe; do
  d=$here/dist/${t%%:*}; mkdir -p "$d"; rm -rf "${d:?}/skins"; mkdir "$d/skins"; cp "$here/build/${t%%:*}/oniro-emulator-ui${t##*:}" "$d/"; cp -r "$here"/skins/. "$d/skins/"
  cp "$sdl/LICENSE.txt" "$d/LICENSE-SDL.txt"
done
ls -l "$here"/dist/*/oniro-emulator-ui*
