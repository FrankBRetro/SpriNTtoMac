#!/bin/sh
# tool.sh - a program of a few C files without forms, made with SpIDE's library, in this computer's own code behind the one for the 68030
#   sh tool.sh 68K.TTP OUT.TTP source.C ...        after build.sh, which makes the library
set -e
D=$(cd "$(dirname "$0")" && pwd); M=$(uname -s)-$(uname -m); T=${TMPDIR:-/tmp}/sprint-spide-$(id -u)-$M; CC=${CC:-cc}
[ $# -ge 3 ] || { sed -n 2,3p "$0"; exit 1; }
[ -f "$T/spide.a" ] || { echo "the library is not there yet: sh build.sh, with any project"; exit 1; }
OLD=$1; OUT=$2; shift 2
B=$(mktemp -d "${TMPDIR:-/tmp}/sprint-tool.XXXXXX"); trap 'rm -rf "${B:?}"' EXIT
F="-std=gnu99 -O3 -fsigned-char -fno-strict-aliasing -fwrapv -ffunction-sections -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -D__SPRINT64__ -include $D/prelude.h -I$D/include -I$T/include -Wall -Wno-unused -Wno-parentheses -Wno-misleading-indentation"
DEAD=-Wl,--gc-sections
[ "$(uname -s)" = Darwin ] && DEAD=-Wl,-dead_strip && F="$F -mmacosx-version-min=12.0"
n=0; O=
for f in "$@"; do n=$((n + 1)); $CC $F -x c -c "$f" -o "$B/$n.o"; O="$O $B/$n.o"; done
OWNGEM=1 sh "$D/../ncc.sh" -6 "$OLD" "$OUT" $O "$T/rxs.a" "$T/spide.a" $DEAD
