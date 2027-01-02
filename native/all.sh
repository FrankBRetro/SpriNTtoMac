#!/bin/sh
# all.sh - the apps as native programs, all of them: makes each one in this computer's own code and puts it
# behind the one for the 68030 that is on drive C already
#   sh native/all.sh [name...]      only these; otherwise all in the list below
# DRIVE: the drive C, otherwise the folder "drive" here.  SOURCES: where the sources go, otherwise build/native-src;
# they come from GitHub, so your own folders are not touched.  What was there before is kept in build/native-before.
D=$(cd "$(dirname "$0")" && pwd); TOP=$(dirname "$D"); cd "$TOP" || exit 1
DRIVE=${DRIVE:-$TOP/drive}; SOURCES=${SOURCES:-$TOP/build/native-src}; FROM=${FROM:-https://github.com/FrankBRetro}
LOGS=$TOP/build/native-logs; BEFORE=$TOP/build/native-before
[ -d "$DRIVE/APPS" ] || { echo "there is no $DRIVE/APPS"; exit 1; }
mkdir -p "$SOURCES" "$LOGS" "$BEFORE"

# repository, project, and where the program is on drive C (the second one has the same program for a 68030)
LIST='
taskman spide/TASKMAN.PRJ TASKMAN/SPIDE/TASKMAN.PRG TASKMAN/SPIDE/TASKM030.PRG
mshell spide/MSHELL.PRJ MSHELL/SPIDE/MSHELL.PRG MSHELL/SPIDE/MSH030.PRG
fbench spide/FBENCH.PRJ FBENCH/SPIDE/FBENCH.PRG FBENCH/SPIDE/FBNCH030.PRG
edword spide/EDWORD.PRJ EDWORD/SPIDE/EDWORD.PRG EDWORD/SPIDE/EDWRD030.PRG
fpaint spide/FPAINT.PRJ FPAINT/SPIDE/FPAINT.PRG FPAINT/SPIDE/FPNT030.PRG
fmuse FMUSE.PRJ FMUSE/FMUSE.PRG FMUSE/FMUS030.PRG
ffract FFRACT.PRJ FFRACT/FFRACT.PRG FFRACT/FFRAC030.PRG
fcal FCAL.PRJ FCAL/FCAL.PRG FCAL/FCAL030.PRG
fcontact FCONTACT.PRJ FCONTACT/FCONTACT.PRG FCONTACT/FCON030.PRG
fdiff FDIFF.PRJ FDIFF/FDIFF.PRG FDIFF/FDIFF030.PRG
fdraw FDRAW.PRJ FDRAW/FDRAW.PRG FDRAW/FDRAW030.PRG
fsheet FSHEET.PRJ FSHEET/FSHEET.PRG FSHEET/FSHT030.PRG
fsound FSOUND.PRJ FSOUND/FSOUND.PRG FSOUND/FSND030.PRG
debase DEBASE.PRJ DEBASE/DEBASE.PRG DEBASE/DEBAS030.PRG
backer BACKER.PRJ BACKER/BACKER.PRG BACKER/BACKR030.PRG
text TEXT.PRJ TEXT/TEXT.PRG TEXT/TXT030.PRG
edcounts EDCOUNTS.PRJ EDCOUNTS/EDCOUNTS.PRG EDCOUNTS/EDCNT030.PRG
a-uae launcher/AMIGA.PRJ A-UAE/AMIGA.PRG -
fview spide/FVIEW.PRJ FVIEW/SPIDE/FVIEW.PRG FVIEW/SPIDE/FVIEW030.PRG
farchive spide/FARCHIVE.PRJ FARCHIVE/SPIDE/FARCHIVE.PRG FARCHIVE/SPIDE/FAR030.PRG
fdesk FDESK.PRJ FDESK/FDESK.PRG FDESK/FDESK030.PRG
fmidi FMIDI.PRJ FMIDI/FMIDI.PRG FMIDI/FMID030.PRG
quickrt QUICKRT.PRJ QUICKRT/QUICKRT.PRG -
marshal apps/marshal/MARSHAL.PRJ MARSHAL/MARSHAL.PRG -
atari apps/atari/ATARI.PRJ ATARI/ATARI.PRG -
'

fetch()         # repository: its newest state
{
	if [ -d "$SOURCES/$1/.git" ]; then git -C "$SOURCES/$1" pull -q --ff-only
	else git clone -q --depth 1 "$FROM/$1.git" "$SOURCES/$1"; fi
}

put()           # new program, name on drive C
{
	to=$DRIVE/APPS/$2
	[ -f "$BEFORE/$2" ] || { mkdir -p "$(dirname "$BEFORE/$2")"; cp -p "$to" "$BEFORE/$2"; }
	cat "$1" >"$to"
}

one()           # repository project program twin: 0 if it is on the drive
{
	case $1 in
	marshal|atari) prj=$TOP/$2 ;;
	*) fetch "$1" || return 1; prj=$SOURCES/$1/$2 ;;
	esac
	new=$LOGS/$(basename "$3")
	rm -f "$new"
	if [ "$1" = atari ]; then sh "$TOP/apps/atari/native/build.sh" "$new" || return 1
	else sh "$D/spide/build.sh" -6 "$DRIVE/APPS/$3" "$new" "$prj" || return 1; fi
	[ -s "$new" ] || return 1
	put "$new" "$3" || return 1
	[ "$4" != - ] && [ -f "$DRIVE/APPS/$4" ] && { put "$new" "$4" || return 1; }
	[ "$1" = atari ] && [ ! -f "$DRIVE/APPS/ATARI/TOS.IMG" ] && cp "$TOP/rom/tos.img" "$DRIVE/APPS/ATARI/TOS.IMG"
	rm -f "$new"
	if [ "$1" = quickrt ]; then            # what it calculates with is a program of its own
		cd "$SOURCES/quickrt" && sh "$D/spide/tool.sh" "$DRIVE/APPS/QUICKRT/QRTFPU.TTP" "$new" WORKER.C SCENE.C TRACE.C FILM.C || return 1
		cd "$TOP" && put "$new" QUICKRT/QRTFPU.TTP && rm -f "$new" || return 1
	fi
	return 0
}

export SPASM="$SOURCES/spasm" GIT_TERMINAL_PROMPT=0      # a repository that is not public: git has to know the password already
echo "== SpIDE's library"
{ fetch spasm && make -C "$SPASM" tools; } >"$LOGS/spasm.log" 2>&1 || { tail -5 "$LOGS/spasm.log"; exit 1; }
good=0 bad=
while read -r name prj prg twin; do
	[ -n "$name" ] || continue
	if [ $# -gt 0 ]; then case " $* " in *" $name "*) ;; *) continue ;; esac; fi
	[ -f "$DRIVE/APPS/$prg" ] || { echo "   $name: not on drive C"; continue; }
	if one "$name" "$prj" "$prg" "$twin" >"$LOGS/$name.log" 2>&1 </dev/null; then echo "   $name"; good=$((good + 1))
	else echo "** $name: see build/native-logs/$name.log"; grep -m3 'error\|ndefined' "$LOGS/$name.log"; bad="$bad $name"; fi
done <<EOF
$LIST
EOF
echo "$good native programs on $DRIVE${bad:+; not made:$bad}"
[ -z "$bad" ]
