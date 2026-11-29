#!/usr/bin/env bash
# Builds the prototype twice: for Windows (MinGW-w64, the real thing: sound through libmpv-2.dll,
# run on a PC or under Wine) and for Linux (the same arithmetic, fed saved samples, to run the
# corpus quickly).  bash tools/subsync_proto/build.sh [out-dir]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out=${1:-$here/../../build/subsync_proto}
mkdir -p "$out"
fvad=$(ls "$here"/../../third_party/libfvad/src/*.c "$here"/../../third_party/libfvad/src/*/*.c)
F="-O2 -std=c++20 -Wall -Wextra -Wno-missing-field-initializers"
C="-O2 -I$here/../../third_party/libfvad/include -I$here/../../third_party/libfvad/src"
# Linux
cc $C -c $fvad && mv ./*.o "$out"/ 2>/dev/null || true
mkdir -p "$out/lin" && mv "$out"/*.o "$out/lin"/
g++ $F -I"$here" "$here"/proto_main.cpp "$here"/subsync.cpp "$here"/subref.cpp "$out"/lin/*.o -o "$out/subsync_proto"
# Windows
if command -v x86_64-w64-mingw32-g++ >/dev/null; then
  mkdir -p "$out/win" && (cd "$out/win" && x86_64-w64-mingw32-gcc $C -c $fvad)
  x86_64-w64-mingw32-g++ $F -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -DNOMINMAX -I"$here" \
    "$here"/proto_main.cpp "$here"/subsync.cpp "$here"/subref.cpp "$out"/win/*.o -static -s -lpsapi -lshell32 -o "$out/subsync_proto.exe"
fi
echo "built: $(ls "$out"/subsync_proto*)"
