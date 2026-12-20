#!/bin/bash
set -eu
: "${B:?Set B to the cross-build toolchain directory}"
export PATH="$B/cross/bin:$PATH"
mkdir -p build/app/data
opts=(-std=c++17 -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A00000C -DUNICODE -D_UNICODE -Os -static -municode -mwindows -Wl,-s -Wl,--nxcompat -Wl,--dynamicbase)
x86_64-w64-mingw32-windres -i native/icon.rc -o build/icon.o
x86_64-w64-mingw32-clang++ "${opts[@]}" native/guard.cpp build/icon.o -o build/app/Guard.exe -lwlanapi -lshell32 -lcomdlg32 -ladvapi32 -lole32 -loleaut32 -ltaskschd -luuid
x86_64-w64-mingw32-clang++ "${opts[@]}" native/recovery.cpp build/icon.o -o build/app/Recovery.exe
x86_64-w64-mingw32-clang++ "${opts[@]}" native/ui.cpp build/icon.o -o build/app/StayOn.exe -I"$B/win" "$B/win/flutter_windows.dll.lib" -lole32
cp "$B/win/flutter_windows.dll" "$B/win/LICENSE.windows_flutter.md" build/app/
cp "$B/art/icudtl.dat" build/app/data/
cp ../LICENSE build/app/LICENSE.StayOn.txt
