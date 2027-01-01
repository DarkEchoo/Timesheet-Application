#!/usr/bin/env bash
# Run at the project root with a prebuilt static wxWidgets tree.
set -eu
: "${WX_CONFIG:?Set WX_CONFIG to the wx-config of a static MinGW-w64 wxWidgets build}"
: "${UCRT64:?Set UCRT64 to the unpacked MSYS2 ucrt64 directory}"
CXX=${CXX:-x86_64-w64-mingw32-g++-posix}
CC=${CC:-x86_64-w64-mingw32-gcc-posix}
mkdir -p dist build
(cd installer && x86_64-w64-mingw32-windres --preprocessor="$CC" --preprocessor-arg=-E --preprocessor-arg=-xc --preprocessor-arg=-DRC_INVOKED desktop.rc -O coff -o ../build/clock.o)
"$CXX" -std=c++17 -O2 -s -static -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00 \
 $("$WX_CONFIG" --cxxflags) -I"$UCRT64/include" WXTest/TimeSheetApp.cpp build/clock.o \
 -o dist/TimesheetGenerator.exe $("$WX_CONFIG" --libs core,base) \
 "$UCRT64/lib/libsqlite3.dll.a" "$UCRT64/lib/libxlsxwriter.dll.a" -lbcrypt -lshcore -ldwmapi
cp "$UCRT64"/bin/{libsqlite3-0.dll,libxlsxwriter.dll,libz-1.dll} dist/
cp installer/{Notices.txt,QuickStart.txt} dist/
makensis "-DPAYLOAD=$PWD/dist" installer/Setup.nsi
