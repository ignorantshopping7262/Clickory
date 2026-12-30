#!/usr/bin/env bash
# Cross-compile using the official Debian MinGW-w64 Win32 toolchain.
set -euo pipefail
cd "$(dirname "$0")/.."
CXX=${CXX:-x86_64-w64-mingw32-g++-win32}
WINDRES=${WINDRES:-x86_64-w64-mingw32-windres}
mkdir -p build
(cd src && "$WINDRES" -O coff resources.rc ../build/resources.o)
"$CXX" -std=c++17 -D_WIN32_WINNT=0x0A00 -O2 -Wall -Wextra -Wpedantic -Werror \
  -fstack-protector-strong -ffunction-sections -fdata-sections -static -municode -mwindows -s \
  -ffile-prefix-map="$PWD"=. src/main.cpp build/resources.o -o build/Clickory.exe \
  -Wl,--gc-sections,--no-insert-timestamp,--dynamicbase,--nxcompat,--high-entropy-va \
  -lcomctl32 -luxtheme -ldwmapi -lshell32 -lwinhttp -lbcrypt -lgdi32 -luser32
(cd build && sha256sum Clickory.exe > SHA256SUMS.txt)
