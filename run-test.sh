#!/bin/sh
# run-test.sh - start SpriNTtoMac on the test drive, the folder "drive-test" here.
# Your own drive ("drive", or "SpriNT Drive" in Documents) is not touched, and may run at the same time.
#   sh run-test.sh                     makes the drive the first time, as run.sh does: programs from
#                                      ../sprint/drives/distro, the system from system/. Later: what is newer
#   sh run-test.sh -new                begins again with a new one; the last one becomes drive-test.old
#   sh run-test.sh -copy APPS/DOZE     first copies this file or folder from your own drive, where it is
#                                      newer. As often as you like: -copy APPS/SPIDE -copy THEME.INF
#   sh run-test.sh -prepare            only makes the drive ready and starts nothing
# The log is build/run-test.log. The window says "test drive". What the Mac's menus remember (the screen's size,
# how many processors) is the same for both.
# SpriNTtoMac.  Copyright (C) 2027 Francis C Bullen - GNU GPL v2 or later, see COPYING
set -e
cd "$(dirname "$0")"; TOP=$(pwd)
T=$TOP/drive-test; OWN=${SPRINT_OWN:-$TOP/drive}
only=
SPRINT_DRIVE=$T SPRINT_LOG=run-test.log SPRINT_NAME="test drive"
export SPRINT_DRIVE SPRINT_LOG SPRINT_NAME

usage()
{
	sed -n '2,/^# The log/p' "$0" | sed '$d; s/^# \{0,1\}//'
	exit 1
}

# what was wrong is said before anything is changed
check()
{
	while [ $# -gt 0 ]
	do
		case $1 in
		-new|-prepare) ;;
		-copy)
			shift
			case $1 in
			""|/*|..|../*|*/..|*/../*) echo "run-test.sh: -copy needs a name on your own drive, such as APPS/DOZE"; exit 1;;
			esac
			[ -e "$OWN/$1" ] || { echo "run-test.sh: there is no $OWN/$1"; exit 1; };;
		*) usage;;
		esac
		shift
	done
}
check "$@"

for a
do
	[ "$a" = -new ] && [ -d "$T" ] && { rm -rf "$T.old"; mv "$T" "$T.old"; echo "the last test drive is now drive-test.old"; }
done
mkdir -p "$T"
while [ $# -gt 0 ]
do
	case $1 in
	-prepare) only=1;;
	-copy)
		shift; n=${1%/}
		mkdir -p "$(dirname "$T/$n")"
		if [ -d "$OWN/$n" ]; then mkdir -p "$T/$n"; rsync -au --exclude _to_delete "$OWN/$n/" "$T/$n/"; else rsync -au "$OWN/$n" "$T/$n"; fi
		echo "copied: $n";;
	esac
	shift
done
if [ -n "$only" ]
then
	SPRINT_PREPARE=1 sh "$TOP/run.sh"
	echo "ready: $T"
	exit 0
fi
exec sh "$TOP/run.sh"
