#!/bin/sh
# drivetest.sh - an update of drive C: what is the user's stays, what is ours is replaced
set -e
cd "$(dirname "$0")/.."; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
cc -Wall -Wextra -D_GNU_SOURCE -o "$T/t" test/drivetest.c mac/drive.c
bad() { echo "WRONG: $1"; exit 1; }
is() { [ "$(cat "$T/C/$1" 2>/dev/null)" = "$2" ] || bad "$1 is '$(cat "$T/C/$1" 2>/dev/null)' and not '$2'"; }
L='#G 04 06 C:\APPS'
mkdir -p "$T/1/SPRINT" "$T/1/AUTO" "$T/1/APPS/OLD" "$T/1/APPS/SAME"; cp -R "$T/1" "$T/2"; mkdir -p "$T/2/APPS/NEW"
for i in 1 2; do echo "kernel $i" >"$T/$i/AUTO/SPRINT.PRG"; echo "app $i" >"$T/$i/APPS/SAME/APP.PRG"; echo "set $i" >"$T/$i/APPS/SAME/SET.INF"; echo "gone $i" >"$T/$i/APPS/SAME/GONE.TXT"; echo same >"$T/$i/APPS/SAME/SAME.TXT"; done
echo old >"$T/1/APPS/OLD/OLD.PRG"; echo mine >"$T/1/APPS/OLD.TXT"; echo new >"$T/2/APPS/NEW/NEW.PRG"
printf '%s\\SAME\\APP.PRG@ x\r\n#W 1\r\n' "$L" >"$T/1/EMUDESK.INF"; printf '%s\\SAME\\APP.PRG@ x\r\n%s\\NEW\\NEW.PRG@ x\r\n#W 1\r\n' "$L" "$L" >"$T/2/EMUDESK.INF"
for i in 1 2; do python3 mac/files.py "$T/$i" $i.0 >/dev/null; done
mkdir "$T/C"; "$T/t" "$T/1" "$T/C"; is APPS/SAME/APP.PRG "app 1"
echo user >"$T/C/APPS/SAME/SET.INF"; echo user2 >"$T/C/APPS/SAME/SAME.TXT"; rm "$T/C/APPS/SAME/GONE.TXT"; echo letter >"$T/C/LETTER.TXT"; echo user >"$T/C/APPS/OLD.TXT"; echo broken >"$T/C/AUTO/SPRINT.PRG"
printf '%s\\SAME\\APP.PRG@ x\r\n#W 2\r\n' "$L" >"$T/C/EMUDESK.INF"
"$T/t" "$T/2" "$T/C"
is AUTO/SPRINT.PRG "kernel 2"; is APPS/SAME/APP.PRG "app 2"; is APPS/SAME/SET.INF user; is SPRINT/NEW/APPS/SAME/SET.INF "set 2"; is APPS/SAME/SAME.TXT user2; is LETTER.TXT letter; is APPS/OLD.TXT user; is APPS/NEW/NEW.PRG new
[ ! -e "$T/C/APPS/SAME/GONE.TXT" ] || bad "a deleted file came back"
[ ! -e "$T/C/APPS/OLD" ] || bad "what we do not have any more is still there"
[ ! -e "$T/C/SPRINT/NEW/APPS/SAME/SAME.TXT" ] || bad "a copy of something that is not new"
grep -q 'NEW.PRG@ x' "$T/C/EMUDESK.INF" && grep -q '#W 2' "$T/C/EMUDESK.INF" || bad EMUDESK.INF
"$T/t" "$T/2" "$T/C" | grep -q "added 0 replaced 0 removed 0" || bad "a second time does something"
if "$T/t" "$T" "$T/C" >/dev/null; then bad "a folder that is none was taken"; fi
echo "drivetest: OK"
