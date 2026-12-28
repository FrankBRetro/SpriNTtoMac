#!/bin/sh
# bundle.sh - the Mac half of build.sh: SpriNTtoMac.app from the objects
set -e
B=$1; OBJ=$2
TOP=$(cd "$(dirname "$0")/.." && pwd); cd "$TOP"
APP=$TOP/SpriNTtoMac.app; R=$APP/Contents/Resources
C=${SPRINT_C:-$TOP/../sprint/drives/distro}

echo "== SpriNTtoMac.app"
cc -O2 -Wall -fobjc-arc -mmacosx-version-min=12.0 -I"$TOP/host" -Imac -c mac/main.m -o "$B/obj/main.o"
cc -O2 -Wall -fobjc-arc -mmacosx-version-min=12.0 -I"$TOP/host" -Imac -c mac/gpu.m -o "$B/obj/metal.o"
cc -O2 -Wall -fobjc-arc -mmacosx-version-min=12.0 -I"$TOP/host" -Imac -c mac/metalgl.m -o "$B/obj/metalgl.o"
cc -O2 -Wall -fobjc-arc -mmacosx-version-min=12.0 -I"$TOP/host" -Imac -c mac/midi.m -o "$B/obj/macmidi.o"
cc -O2 -Wall -fobjc-arc -mmacosx-version-min=12.0 -I"$TOP/host" -Imac -c mac/sound.m -o "$B/obj/macsound.o"
mkdir -p "$APP/Contents/MacOS" "$R"
c++ -mmacosx-version-min=12.0 -o "$APP/Contents/MacOS/SpriNTtoMac" "$B/obj/main.o" "$B/obj/metal.o" "$B/obj/metalgl.o" "$B/obj/macmidi.o" "$B/obj/macsound.o" "$B/obj/host.o" "$B/obj/atari.o" "$B/obj/macvdi.o" "$B/obj/smp.o" "$B/obj/guest.o" "$B/obj/net.o" "$B/obj/audio.o" "$B/obj/hostmidi.o" "$B/obj/layer.o" "$B/obj/theme.o" "$B/obj/sysfont.o" "$B/obj/live.o" "$B/obj/shape.o" "$B/obj/wall.o" "$B/obj/small.o" "$B/obj/spread.o" "$B/obj/usage.o" "$B/obj/clip.o" "$B/obj/robot.o" "$B/obj/gpu.o" "$B/obj/gl.o" "$B/obj/glsoft.o" "$B/obj/crew.o" $OBJ \
	-lz -framework Cocoa -framework QuartzCore -framework Metal -framework AudioToolbox -framework CoreAudio -framework AVFoundation -framework CoreMIDI -framework IOKit 2>"$B/link.log" || { cat "$B/link.log"; exit 1; }
cp mac/Info.plist "$APP/Contents/Info.plist"
cp rom/tos.img machine.cnf COPYING COPYING.DejaVu mac/Credits.html host/pixel.h mac/gpu.metal host/shade.h mac/gl.metal "$R/"
mkdir -p "$R/scenes"; cp host/scenes/*.h "$R/scenes/"
if [ -d "$C" ]
then
	mkdir -p "$R/C"
	rsync -a --delete --exclude '/AUTO/XGDOS*' "$C/" "$R/C/"
	rsync -a system/ "$R/C/"	# our own kernel, AES and desktop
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
