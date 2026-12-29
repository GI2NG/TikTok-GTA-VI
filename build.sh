#!/bin/sh
# Compile TikTok.asi avec MinGW-w64 (Debian/Ubuntu : apt install g++-mingw-w64-x86-64-posix).
set -e
cd "$(dirname "$0")"
CXX=${CXX:-x86_64-w64-mingw32-g++-posix}
mkdir -p build
x86_64-w64-mingw32-windres -I src src/resources.rc -O coff -o build/resources.o
$CXX -std=c++20 -O2 -Wall -Wextra -Wno-cast-function-type -Wno-non-virtual-dtor -fno-exceptions -fno-rtti -fno-threadsafe-statics -ffunction-sections -fdata-sections \
  -DPSAPI_VERSION=2 -DVERSION_TEXT='"2.1.1"' -shared -static -s -Wl,--gc-sections,--no-insert-timestamp,--subsystem,windows,--dynamicbase,--high-entropy-va,--nxcompat \
  -o build/TikTok.asi src/*.cpp build/resources.o -lole32 -lgdi32 -luser32 -ladvapi32 -luuid
ls -la build/TikTok.asi
