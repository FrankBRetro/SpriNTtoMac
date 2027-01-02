#!/bin/sh
# build.sh: ATARI.PRG with Hatari's engine in it, in this computer's own code, behind the one for the 68030
#   sh apps/atari/native/build.sh [OUT.PRG]        after "sh build.sh", which makes the engine
# SPASM: the spasm project, if it is not beside SpriNTtoMac
set -e
D=$(cd "$(dirname "$0")" && pwd); TOP=$(cd "$D/../../.." && pwd); cd "$TOP"
B=$TOP/build; E=$TOP/engine/hatari; O=$B/atari; OUT=${1:-$O/ATARI.PRG}; CC=${CC:-cc}
[ -d "$B/engine/src" ] || { echo "the engine is not there yet: sh build.sh"; exit 1; }
mkdir -p "$O"
F="-DSPRINT_HOST=1 -I$B/engine -I$E/src/includes -I$E/src/debug -I$E/src/falcon -I$E/src/cpu"
[ "$(uname)" = Darwin ] && F="$F -mmacosx-version-min=12.0" && export MACOSX_DEPLOYMENT_TARGET=12.0
$CC -O2 -Wall $F -c "$D/alone.c" -o "$O/alone.o"
$CC -O2 -Wall $F -Ihost -c host/atari.c -o "$O/atari.o"
$CC -O3 -Wall -Wextra -Iengine/libretro -Ihost -Inative/include -c "$D/machine.c" -o "$O/machine.o"
rm -f "$O/engine.a"
find "$B/engine/src" -name '*.o' ! -path '*/gencpu.dir/*' ! -path '*/build68k.dir/*' | sort | tr '\n' '\0' | xargs -0 ar rc "$O/engine.a"
MAC=; [ "$(uname)" = Darwin ] && MAC="-framework Foundation -framework CoreFoundation -lobjc"   # the engine's paths.m
JIT=
if [ -f "$B/obj/jit_host.o" ]; then LINKXX=1; export LINKXX; JIT="$B/obj/jit_host.o $B/obj/compstbl_arm.o $B/obj/compemu_arm.o"; fi
WITHOUT=MACHINE WITH="$O/machine.o $O/atari.o $O/alone.o $JIT $O/engine.a -lz $MAC" BUILD="$O/window" \
	sh native/spide/build.sh -6 apps/atari/ATARI.PRG "$OUT" apps/atari/ATARI.PRJ
T=$(dirname "$OUT")/TOS.IMG
[ -f "$T" ] || cp rom/tos.img "$T"         # our EmuTOS, for an Atari without another TOS
ls -l "$OUT"
