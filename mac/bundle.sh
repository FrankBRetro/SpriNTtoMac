#!/bin/sh
# bundle.sh - the Mac half of build.sh: SpriNTtoMac.app from the objects
set -e
B=$1; OBJ=$2
TOP=$(cd "$(dirname "$0")/.." && pwd); cd "$TOP"
APP=$TOP/SpriNTtoMac.app; R=$APP/Contents/Resources
C=${SPRINT_C:-$TOP/../sprint/drives/distro}

echo "== SpriNTtoMac.app"
cc -O2 -Wall -fobjc-arc -mmacosx-version-min=12.0 -I"$TOP/host" -Imac -c mac/main.m -o "$B/obj/main.o"
mkdir -p "$APP/Contents/MacOS" "$R"
c++ -mmacosx-version-min=12.0 -o "$APP/Contents/MacOS/SpriNTtoMac" "$B/obj/main.o" "$B/obj/host.o" "$B/obj/atari.o" "$B/obj/macvdi.o" "$B/obj/smp.o" "$B/obj/guest.o" "$B/obj/net.o" "$B/obj/layer.o" "$B/obj/wall.o" $OBJ \
	-lz -framework Cocoa -framework QuartzCore -framework AudioToolbox 2>"$B/link.log" || { cat "$B/link.log"; exit 1; }
cp mac/Info.plist "$APP/Contents/Info.plist"
cp rom/tos.img machine.cnf COPYING "$R/"
if [ -d "$C" ]
then
	mkdir -p "$R/C"
	rsync -a --delete "$C/" "$R/C/"
	echo "   drive C from $C"
else
	echo "   no drive C: $C is not there (set SPRINT_C to a folder with SpriNT)"
fi
if [ -d WALLPAPER ]
then
	mkdir -p "$R/WALLPAPER"
	rsync -a --delete WALLPAPER/ "$R/WALLPAPER/"
fi
codesign --force --sign - "$APP" 2>/dev/null || true
echo "built $APP - start it with: sh run.sh"
