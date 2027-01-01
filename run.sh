#!/bin/sh
# run.sh - start SpriNTtoMac on a drive C of its own, and keep a log
#   sh run.sh            drive C is the folder "drive" here; newer files from
#                        ../sprint/drives/distro are copied into it first
#                        (settings, *.INF, only if there are none yet),
#                        and the kernel, AES and desktop from system/
#   sh run.sh <folder>   use that folder as it is
# For tests there is a drive of its own: run-test.sh
cd "$(dirname "$0")"; TOP=$(pwd)
D=$1
if [ -z "$D" ]
then
	D=${SPRINT_DRIVE:-$TOP/drive}; mkdir -p "$D"
	S=${SPRINT_C:-$TOP/../sprint/drives/distro}
	[ -d "$S" ] && rsync -au --exclude /AUTO/SPRINT.PRG --exclude '/AUTO/XGDOS*' --exclude /GEM/GEMAES.SYS --exclude /EMUDESK.PRG --exclude /SPRPANEL.ACC --exclude /LAUNCH.ACC --exclude '*.INF' "$S/" "$D/"
	# settings: only those that are missing. What was changed on the ST's drive never replaces what was chosen here
	[ -d "$S" ] && rsync -am --ignore-existing --include '*/' --include '*.INF' --exclude '*' "$S/" "$D/"
	rsync -a "$TOP/system/" "$D/"	# this machine's own kernel, AES, desktop and XGDOS
fi
[ -n "$SPRINT_PREPARE" ] && exit 0
mkdir -p "$TOP/build"; L=$TOP/build/${SPRINT_LOG:-run.log}
{ date; sw_vers; echo "drive: $D"; } >"$L" 2>&1
echo "log: $L"
"$TOP/SpriNTtoMac.app/Contents/MacOS/SpriNTtoMac" -drive "$D" ${SPRINT_NAME:+-drivename "$SPRINT_NAME"} >>"$L" 2>&1
echo "ended with $?" | tee -a "$L"
