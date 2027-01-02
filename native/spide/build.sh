#!/bin/sh
# build.sh - makes a SpIDE project a program in this computer's own code, behind the one for the 68030
#   sh build.sh [-6 68K.PRG] [-k] OUT.PRG PROJECT.PRJ [options for the compiler]
# SPASM: the spasm project (bin/spform and lib).  The project's folder is not changed: all is made in BUILD,
# or in a temporary folder.  WITHOUT: a source that is not for here; WITH: more for the linker
set -e
D=$(cd "$(dirname "$0")" && pwd); N=$(dirname "$D"); SPASM=${SPASM:-$N/../../spasm}; SPASM=$(cd "$SPASM" && pwd)
OLD=; KEEP=
while :; do
	case $1 in
	-6) OLD="-6 $2"; shift 2 ;;
	-k) KEEP=-k; shift ;;
	*) break ;;
	esac
done
[ $# -ge 2 ] || { sed -n 2,6p "$0"; exit 1; }
OUT=$1; PRJ=$2; shift 2
P=$(cd "$(dirname "$PRJ")" && pwd); NAME=$(basename "$PRJ")
CC=${CC:-cc}; M=$(uname -s)-$(uname -m)
T=${TMPDIR:-/tmp}/sprint-spide-$(id -u)-$M; B=${BUILD:-$T/$(echo "$P/$NAME" | cksum | cut -d' ' -f1)}
L=$T/lib; mkdir -p "$L" "$T/include" "$B"
F="-std=gnu99 -O2 -fsigned-char -fno-strict-aliasing -fwrapv -ffunction-sections -fdata-sections -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -D__SPRINT64__ -include $D/prelude.h -I$D/include -I$T/include"
W="-Wall -Wno-unused -Wno-parentheses -Wno-misleading-indentation -Wno-missing-braces -Wno-char-subscripts -Wno-pointer-sign -Wno-comment -Wno-sequence-point -Wno-format-truncation -Wno-format-overflow -Wno-stringop-truncation -Wno-stringop-overflow -Wno-maybe-uninitialized"
DEAD=-Wl,--gc-sections          # functions that nobody calls go, and what only they want is not missed
[ "$(uname -s)" = Darwin ] && DEAD=-Wl,-dead_strip && F="$F -mmacosx-version-min=12.0"
# what GCC only warns of (int and long for an address have one size here, both 64 bits)
$CC --version 2>/dev/null | grep -qi clang && W="$W -Wno-unknown-warning-option -Wno-error=implicit-function-declaration -Wno-error=int-conversion -Wno-error=incompatible-function-pointer-types -Wno-error=return-type"
# the library: what an Atari has in assembler, or the C library here has anyway, is not in it
SUM=$(cat "$SPASM"/lib/*.[ch] "$D"/*.[ch] "$D"/include/* "$D/build.sh" | cksum; $CC --version | head -1)
if [ "$SUM" != "$(cat "$T/sum" 2>/dev/null)" ]; then
	rm -f "$T"/include/*.h "$L"/*.o
	for h in "$SPASM"/lib/*.h; do
		case $(basename "$h") in
		assert.h|ctype.h|errno.h|fcntl.h|float.h|limits.h|math.h|setjmp.h|signal.h|stat.h|stdarg.h|stdbool.h|stddef.h|stdint.h|stdio.h|stdlib.h|string.h|strings.h|time.h|types.h|unistd.h|utime.h|wait.h|dirent.h) ;;
		tos.h) ;;
		*) cp "$h" "$T/include/" ;;
		esac
	done
	mkdir -p "$T/include/mint"; for h in basepage cookie falcon mintbind osbind; do [ -f "$T/include/$h.h" ] && echo "#include <$h.h>" >"$T/include/mint/$h.h"; done
	for f in "$SPASM"/lib/*.c; do
		b=$(basename "$f" .c)
		case $b in
		fp|fpconv|math|stdio|stdlib|string|ctype|dbg|full|blit|basfp|basic|basform|basstart|baseasy|portlib) continue ;;
		esac
		$CC $F $W -Dgetenv=_task_getenv -c "$f" -o "$L/$b.o"
	done
	for b in gem64 tos64 more; do $CC $F -Wall -Wextra -c "$D/$b.c" -o "$L/$b.o"; done
	$CC -O2 -Wall -o "$T/forms" "$D/forms.c"
	mv "$L/rxsport.o" "$T/rxsport.o"; rm -f "$T/spide.a" "$T/rxs.a"; ar rc "$T/spide.a" "$L"/*.o; ar rc "$T/rxs.a" "$T/rxsport.o"
	echo "$SUM" >"$T/sum"
fi
# the project, in a folder of its own: forms, then each file
for f in "$P"/*; do [ -f "$f" ] && case $f in *.PRG|*.prg|*.TTP|*.APP) ;; *) cmp -s "$f" "$B/$(basename "$f")" || cp "$f" "$B/" ;; esac; done
cd "$B"
# an older port for STREX that came with the program, for 32 bits: the library's does the same
[ -z "$WITHOUT" ] && grep -qs 'rxsdk\.c"' STREX.C && WITHOUT=STREX
"$SPASM/bin/spform" "-L$SPASM/lib" "$NAME"
# these two are called without a form, and sources say so
for r in $(sed -n -e 's/^init *\([A-Za-z_0-9]*\).*/\1/p' -e 's/^early *\([A-Za-z_0-9]*\).*/\1/p' "$NAME"); do sed "s/\(void $r(\)FORM \*f, CONTROL \*c)/\1)/" FORMS.H >FORMS.new && mv FORMS.new FORMS.H; done
"$T/forms" FORMS.S forms64.s main64.c
echo "const char _prog_name[] = \"$(sed -n 's/^-name \([^.]*\).*/\1/p' BUILD.RSP | cut -c1-8 | tr a-z A-Z)\";" >>main64.c
$CC -c forms64.s -o forms64.o
$CC -O2 -w -c main64.c -o main64.o
O=; J=
for f in $(sed -n 's/^"\(.*\.[Cc]\)"$/\1/p' BUILD.RSP); do
	[ -n "$WITHOUT" ] && [ "$(basename "$f" .C)" = "$WITHOUT" ] && continue
	o=$(echo "$f" | tr '/\\' '__').o; O="$O $o"
	$CC $F $W -I. -I"$P" "$@" -x c -c "$f" -o "$o" &
	J="$J $!"
done
# what is in assembler for an Atari may have a twin in C, as for a PC
for f in $(sed -n 's/^"\(.*\)\.[Ss]"$/\1/p' BUILD.RSP | grep -v '^FORMS$'); do
	for x in C64 c64 C86 c86; do
		[ -f "$f.$x" ] && { $CC $F $W -I. -I"$P" "$@" -x c -c "$f.$x" -o "$f.asm.o"; O="$O $f.asm.o"; break; }
	done
done
for j in $J; do wait "$j"; done
cd - >/dev/null
set --; for o in $O; do set -- "$@" "$B/$o"; done
# some programs have a port for STREX of their own
RXS=$T/rxs.a; nm "$@" 2>/dev/null | grep -q " T _*rxs_open$" && RXS=
OWNGEM=1 sh "$N/ncc.sh" $KEEP $OLD "$OUT" "$@" "$B/forms64.o" "$B/main64.o" $RXS "$T/spide.a" $WITH $DEAD 2>&1
