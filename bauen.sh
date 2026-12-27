#!/usr/bin/env bash
# Baut lupenmaschine.dll und lupenprobe.exe für Windows x64 nach probe/build/
set -euo pipefail
HIER="$(cd "$(dirname "$0")" && pwd)"
TC="${TC:-$HIER/werkzeug/toolchain/llvm-mingw-20261020-ucrt-macos-universal/bin}"
CXX="$TC/x86_64-w64-mingw32-clang++"
B="$HIER/build"
mkdir -p "$B"

"$CXX" -std=c++20 -O2 -Wall -Wno-missing-field-initializers -shared -static \
  "$HIER/engine/lupenmaschine.cpp" -o "$B/lupenmaschine.dll" \
  -ld3d11 -ldxgi -ld3dcompiler -luser32 -lgdi32 -ld2d1 -ldwrite \
  -Wl,--out-implib,"$B/liblupenmaschine.dll.a"

"$CXX" -std=c++20 -O2 -Wall -static -municode \
  "$HIER/engine/lupenprobe.cpp" -o "$B/lupenprobe.exe" \
  "$B/liblupenmaschine.dll.a" -luser32 -lgdi32

"$CXX" -std=c++20 -O2 -Wall -Wno-missing-field-initializers -static -municode -mwindows \
  "$HIER/engine/kamera.cpp" -o "$B/nvzoom-kamera.exe" \
  -ld3d11 -ldxgi -ld3dcompiler -lmfplat -lmf -lmfreadwrite -lmfuuid -lole32 -loleaut32 -luser32 -lgdi32 -lshell32 -lwindowscodecs -luuid

echo "--- Dateien"
ls -l "$B/lupenmaschine.dll" "$B/lupenprobe.exe"
for f in lupenmaschine.dll lupenprobe.exe; do
  echo "--- importierte DLLs von $f"
  "$TC/llvm-objdump" -p "$B/$f" | grep "DLL Name"
done
