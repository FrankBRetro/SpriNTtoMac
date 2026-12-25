#!/bin/sh
# run.sh - start SpriNTtoMac on a drive C of its own, and keep a log
#   sh run.sh            drive C is the folder "drive" here; newer files from
#                        ../sprint/drives/distro are copied into it first
#   sh run.sh <folder>   use that folder as it is
cd "$(dirname "$0")"; TOP=$(pwd)
D=$1
if [ -z "$D" ]
then
	D=$TOP/drive; mkdir -p "$D"
	S=${SPRINT_C:-$TOP/../sprint/drives/distro}
	[ -d "$S" ] && rsync -au "$S/" "$D/"
fi
L=$TOP/build/run.log
{ date; sw_vers; echo "drive: $D"; } >"$L" 2>&1
echo "log: $L"
"$TOP/SpriNTtoMac.app/Contents/MacOS/SpriNTtoMac" -drive "$D" >>"$L" 2>&1
echo "ended with $?" | tee -a "$L"
