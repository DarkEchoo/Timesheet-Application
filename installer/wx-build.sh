#!/usr/bin/env bash
# Run from the parent of a fresh wxWidgets-3.2.8 source directory.
set -eu
export CXX=x86_64-w64-mingw32-g++-posix
if ! grep -q 'include "wx/scopedptr.h"' wxWidgets-3.2.8/src/msw/dib.cpp; then
  sed -i '/#include "wx\/wxprec.h"/a #include "wx/scopedptr.h"' wxWidgets-3.2.8/src/msw/dib.cpp
fi
mkdir -p wbuild
cd wbuild
export CC=x86_64-w64-mingw32-gcc-posix
export CXXFLAGS="-O1 -g0" CFLAGS="-O1 -g0"
../wxWidgets-3.2.8/configure --host=x86_64-w64-mingw32 --disable-shared --disable-debug --disable-optimise --disable-mediactrl --disable-webview --disable-stc --disable-richtext --disable-xrc --without-expat --disable-ribbon --disable-propgrid --disable-aui --without-opengl --disable-sockets --disable-protocol --disable-url --disable-html --disable-webrequest --without-libtiff --without-libjpeg --without-regex --with-libpng=builtin --with-zlib=builtin --disable-sys-libs --disable-tests --disable-help --disable-mshtmlhelp --disable-htmlhelp --disable-xrc --disable-fs_inet --disable-fs_zip --disable-stc --disable-gif --disable-pcx --disable-tga --disable-iff --disable-pnm --disable-richtooltip --disable-intl --disable-backtrace --disable-debugreport --disable-dialupman --disable-sound --disable-joystick > ../configure.log 2>&1 && make -j6 > ../make.log 2>&1
