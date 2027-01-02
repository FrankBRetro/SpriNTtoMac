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
# cmake also links the engine by itself, which we do not use; the JIT is only
# added at the end, so macOS must not ask for it there
[ -n "$MAC" ] && MAC="$MAC -DCMAKE_MODULE_LINKER_FLAGS=-Wl,-undefined,dynamic_lookup"
[ -n "$MAC" ] && export MACOSX_DEPLOYMENT_TARGET=12.0
CC=${CC:-cc}; N=$(getconf _NPROCESSORS_ONLN)
mkdir -p "$B/engine" "$B/obj"
READY=
[ -f "$B/engine/Makefile" ] && READY=1
[ -n "$MAC" ] && { grep -q "undefined,dynamic_lookup" "$B/engine/CMakeCache.txt" 2>/dev/null || READY=; }

echo "== engine (the first time takes a few minutes)"
[ -n "$READY" ] || (cd "$B/engine" && cmake "$E" $MAC -DCMAKE_BUILD_TYPE=Release \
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
$CC $F -c host/clip.c -o "$B/obj/clip.o"
$CC -O2 -Wall -DSPRINT_HOST=1 -I"$B/engine" -I"$E/src/includes" -I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu" -Ihost \
	-c host/files.c -o "$B/obj/files.o"
$CC $F -c host/crew.c -o "$B/obj/crew.o"
$CC $F -c host/midi.c -o "$B/obj/hostmidi.o"
$CC -O2 -Wall -DSPRINT_HOST=1 -I"$B/engine" -I"$E/src/includes" -I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu" -Ihost \
	-c host/robot.c -o "$B/obj/robot.o"
$CC -O2 -Wall -DSPRINT_HOST=1 -I"$B/engine" -I"$E/src/includes" -I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu" -Ihost \
	-c host/atari.c -o "$B/obj/atari.o"
$CC -O3 -Wall -DSPRINT_HOST=1 -I"$B/engine" -I"$E/src/includes" -I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu" -Ihost \
	-c host/macvdi.c -o "$B/obj/macvdi.o"
$CC -O2 -Wall -DSPRINT_HOST=1 -I"$B/engine" -I"$E/src/includes" -I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu" -Ihost \
	-c host/smp.c -o "$B/obj/smp.o"
$CC -O3 -Wall -DSPRINT_HOST=1 -I"$B/engine" -I"$E/src/includes" -I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu" -Ihost \
	-c host/guest.c -o "$B/obj/guest.o"
$CC -O2 -Wall -DSPRINT_HOST=1 -I"$B/engine" -I"$E/src/includes" -I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu" -Ihost \
	-c host/net.c -o "$B/obj/net.o"
$CC -O3 -Wall -DSPRINT_HOST=1 -I"$B/engine" -I"$E/src/includes" -I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu" -Ihost \
	-c host/audio.c -o "$B/obj/audio.o"
$CC -O3 -Wall -DSPRINT_HOST=1 -I"$B/engine" -I"$E/src/includes" -I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu" -Ihost \
	-c host/layer.c -o "$B/obj/layer.o"
$CC -O3 -Wall -DSPRINT_HOST=1 -I"$B/engine" -I"$E/src/includes" -I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu" -Ihost \
	-c host/shape.c -o "$B/obj/shape.o"
$CC $F -O3 -c host/sysfont.c -o "$B/obj/sysfont.o"
${CXX:-c++} -std=gnu++17 -O3 -ffast-math -Wall -Wno-unused-function -Ihost -c host/live.cpp -o "$B/obj/live.o"
$CC -O3 -Wall -DSPRINT_HOST=1 -I"$B/engine" -I"$E/src/includes" -I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu" -Ihost \
	-c host/theme.c -o "$B/obj/theme.o"
$CC -O3 -Wall -DSPRINT_HOST=1 -I"$B/engine" -I"$E/src/includes" -I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu" -Ihost \
	-c host/wall.c -o "$B/obj/wall.o"
$CC -O3 -Wall -DSPRINT_HOST=1 -I"$B/engine" -I"$E/src/includes" -I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu" -Ihost \
	-c host/small.c -o "$B/obj/small.o"
$CC -O3 -Wall -DSPRINT_HOST=1 -I"$B/engine" -I"$E/src/includes" -I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu" -Ihost \
	-c host/spread.c -o "$B/obj/spread.o"
$CC -O3 -Wall -DSPRINT_HOST=1 -I"$B/engine" -I"$E/src/includes" -I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu" -Ihost \
	-c host/slide.c -o "$B/obj/slide.o"
$CC -O2 -Wall -DSPRINT_HOST=1 -I"$B/engine" -I"$E/src/includes" -I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu" -Ihost \
	-c host/usage.c -o "$B/obj/usage.o"
$CC -O2 -Wall -DSPRINT_HOST=1 -I"$B/engine" -I"$E/src/includes" -I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu" -Ihost \
	-c host/native.c -o "$B/obj/native.o"
$CC $F -O3 -c host/gpu.c -o "$B/obj/gpu.o"
$CC $F -O3 -c host/glsoft.c -o "$B/obj/glsoft.o"
$CC -O2 -Wall -DSPRINT_HOST=1 -I"$B/engine" -I"$E/src/includes" -I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu" -Ihost \
	-c host/gl.c -o "$B/obj/gl.o"
$CC $F -c test/headless.c -o "$B/obj/headless.o"
# the JIT, on a 64-bit ARM (every new Mac)
JIT=
if [ "$(uname -m)" = arm64 ] || [ "$(uname -m)" = aarch64 ]; then
	J=$E/src/cpu/jit; CXX=${CXX:-c++}
	for f in jit_host compstbl_arm compemu_arm; do
		O=$B/obj/$f.o; JIT="$JIT $O"
		[ -n "$(find "$J" "$E/src/cpu" -maxdepth 1 -newer "$O" -name '*.[ch]*' 2>/dev/null)" ] || [ ! -f "$O" ] || continue
		$CXX -std=gnu++17 -O2 -w -DSPRINT_HOST=1 -I"$J" -I"$E/src/cpu" -I"$E/src" -I"$E/src/includes" \
			-I"$E/src/debug" -I"$E/src/falcon" -I"$E/src/cpu/softfloat" -I"$B/engine" -I"$E" -c "$J/$f.cpp" -o "$O"
	done
	OBJ="$OBJ $JIT"; CC_LINK=$CXX
fi
CC_LINK=${CXX:-c++}
LIBS="-lz -lm -lpthread"
[ "$(uname)" = Darwin ] && LIBS="$LIBS -framework Cocoa"
$CC_LINK -o "$B/headless" "$B/obj/headless.o" "$B/obj/host.o" "$B/obj/atari.o" "$B/obj/macvdi.o" "$B/obj/smp.o" "$B/obj/guest.o" "$B/obj/net.o" "$B/obj/native.o" "$B/obj/audio.o" "$B/obj/hostmidi.o" "$B/obj/layer.o" "$B/obj/theme.o" "$B/obj/sysfont.o" "$B/obj/live.o" "$B/obj/shape.o" "$B/obj/wall.o" "$B/obj/small.o" "$B/obj/spread.o" "$B/obj/slide.o" "$B/obj/usage.o" "$B/obj/clip.o" "$B/obj/files.o" "$B/obj/robot.o" "$B/obj/gpu.o" "$B/obj/gl.o" "$B/obj/glsoft.o" "$B/obj/crew.o" $OBJ $LIBS

[ "$(uname)" = Darwin ] || { echo "built $B/headless"; exit 0; }
sh mac/bundle.sh "$B" "$OBJ"
