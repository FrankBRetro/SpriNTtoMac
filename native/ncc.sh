#!/bin/sh
# ncc.sh - makes a native program for SpriNT with this computer's own compiler
#   sh ncc.sh [-k] [-6 68K.PRG] OUT.PRG source.c ... [options for the compiler]
# -6: OUT.PRG is that program for the 68030, with this one behind it; SpriNTtoMac takes the right one.
# OUT.PRG or .APP: a GEM program; .TOS or .TTP: one for a terminal.  -k keeps OUT.PRG.bin, the
# image for this computer, and images from others can be given beside the sources: then the
# program runs on all of them.  CC, CXX: another compiler; LINKXX=1: for objects made with CXX.
# OWNGEM=1: the program has its own way to the AES and the VDI (spide/gem64.c)
set -e
D=$(cd "$(dirname "$0")" && pwd); KEEP=
OLD=
[ "$1" = -k ] && { KEEP=1; shift; }
[ "$1" = -6 ] && { OLD=$2; shift 2; }
[ $# -ge 2 ] || { sed -n 2,7p "$0"; exit 1; }
OUT=$1; shift
M=$(uname -s)-$(uname -m); B=${TMPDIR:-/tmp}/sprint-native-$(id -u)-$M; mkdir -p "$B"
CC=${CC:-cc}
F="-O3 -Wall -I$D/include"
[ "$(uname -s)" = Darwin ] && F="$F -mmacosx-version-min=12.0"
# the library: again if anything of it has changed (by what is in it: an unpacked file may have an old date)
SUM=$(cat "$D"/lib/* "$D"/include/*.h "$D"/include/mint/* "$D/mail.h" "$D"/tools/* | cksum; $CC --version | head -1)
if [ "$SUM" != "$(cat "$B/sum" 2>/dev/null)" ]; then
	for f in nv dos aes vdi falcon paths; do $CC $F -Wextra -c "$D/lib/$f.c" -o "$B/$f.o"; done
	$CC -O2 -Wall -o "$B/pack" "$D/tools/pack.c"
	echo "$SUM" >"$B/sum"
fi
OTHERS=; LINK=$CC; [ -n "$LINKXX" ] && LINK=${CXX:-c++}
for a in "$@"; do
	shift
	case $a in
	*.bin) OTHERS="$OTHERS $a" ;;
	*.cc|*.cpp) LINK=${CXX:-c++}; set -- "$@" "$a" ;;
	*) set -- "$@" "$a" ;;
	esac
done
LIB="$B/nv.o $B/dos.o $B/paths.o"; [ -n "$OWNGEM" ] || LIB="$LIB $B/aes.o $B/vdi.o $B/falcon.o"
$LINK $F -o "$OUT.bin" "$@" $LIB -lm -lpthread
if [ -n "$OLD" ]; then "$B/pack" -f "$OLD" "$D/stub.prg" "$OUT" "$OUT.bin" $OTHERS
else "$B/pack" "$D/stub.prg" "$OUT" "$OUT.bin" $OTHERS; fi
[ -n "$KEEP" ] || rm -f "$OUT.bin"
