#!/bin/sh
# build.sh - build SpriNTtoMac
#   sh build.sh          the engine, and on a Mac SpriNTtoMac.app
#   sh build.sh clean    forget what was built
# Needs the Xcode command line tools and cmake (brew install cmake).
set -e
cd "$(dirname "$0")"
TOP=$(pwd); B=$TOP/build; E=$TOP/engine/hatari
[ "$1" = clean ] && { rm -rf "$B"; exit 0; }
command -v cmake >/dev/null || { echo "cmake is missing: brew install cmake"; exit 1; }
MAC=
[ "$(uname)" = Darwin ] && MAC="-DCMAKE_OSX_ARCHITECTURES=$(uname -m) -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0"
[ -n "$MAC" ] && export MACOSX_DEPLOYMENT_TARGET=12.0
CC=${CC:-cc}; N=$(getconf _NPROCESSORS_ONLN)
mkdir -p "$B/engine" "$B/obj"

echo "== engine (the first time takes a few minutes)"
(cd "$B/engine" && [ -f Makefile ] || cmake "$E" $MAC -DCMAKE_BUILD_TYPE=Release \
	-DCMAKE_C_FLAGS="-DSPRINT_HOST=1" -DLIBRETRO_INCLUDE_DIR="$TOP/engine/libretro" \
	-DENABLE_LIBRETRO=ON -DENABLE_HATARI=OFF -DENABLE_TOOLS=OFF -DENABLE_DSP_EMU=OFF \
	-DENABLE_OSX_BUNDLE=OFF -DENABLE_TRACING=OFF \
	-DCMAKE_DISABLE_FIND_PACKAGE_PNG=ON -DCMAKE_DISABLE_FIND_PACKAGE_Readline=ON \
	-DCMAKE_DISABLE_FIND_PACKAGE_PortMidi=ON -DCMAKE_DISABLE_FIND_PACKAGE_CapsImage=ON \
	-DCMAKE_DISABLE_FIND_PACKAGE_LibArchive=ON -DCMAKE_DISABLE_FIND_PACKAGE_Capstone=ON \
	-DCMAKE_DISABLE_FIND_PACKAGE_X11=ON -DCMAKE_DISABLE_FIND_PACKAGE_Udev=ON \
	>"$B/cmake.log" 2>&1) || { tail -20 "$B/cmake.log"; exit 1; }
make -C "$B/engine" -j"$N" retro-hatari >"$B/engine.log" 2>&1 || { grep -i -B2 -A6 "error" "$B/engine.log" | head -60; exit 1; }
OBJ=$(find "$B/engine/src" -name '*.o' ! -path '*/gencpu.dir/*' ! -path '*/build68k.dir/*' | sort)

echo "== our part"
F="-O2 -Wall -Wextra -I$TOP/engine/libretro -I$TOP/host"
$CC $F -c host/host.c -o "$B/obj/host.o"
$CC -O2 -Wall -DSPRINT_HOST=1 -I"$B/engine" -I"$E/src/includes" -I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu" -Ihost \
	-c host/atari.c -o "$B/obj/atari.o"
$CC -O3 -Wall -DSPRINT_HOST=1 -I"$B/engine" -I"$E/src/includes" -I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu" -Ihost \
	-c host/macvdi.c -o "$B/obj/macvdi.o"
$CC $F -c test/headless.c -o "$B/obj/headless.o"
LIBS="-lz -lm -lpthread"
[ "$(uname)" = Darwin ] && LIBS="$LIBS -framework Cocoa"
$CC -o "$B/headless" "$B/obj/headless.o" "$B/obj/host.o" "$B/obj/atari.o" "$B/obj/macvdi.o" $OBJ $LIBS

[ "$(uname)" = Darwin ] || { echo "built $B/headless"; exit 0; }
sh mac/bundle.sh "$B" "$OBJ"
