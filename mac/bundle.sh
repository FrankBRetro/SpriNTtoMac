#!/bin/sh
# bundle.sh - the Mac half of build.sh: SpriNTtoMac.app from the objects
set -e
B=$1; OBJ=$2
TOP=$(cd "$(dirname "$0")/.." && pwd); cd "$TOP"
APP=$TOP/SpriNTtoMac.app; R=$APP/Contents/Resources
VERSION=$(sed -n 's/.*CFBundleShortVersionString<\/key><string>\([^<]*\).*/\1/p' mac/Info.plist)
# drive C: only what is meant for others (mkdist.py), never a test drive with music or games of somebody's own.
# It is a thing of its own: the user's is outside the program, and drive.c brings it up to date
C=$B/driveC; rm -rf "$C"
if [ -n "$SPRINT_C" ]
then
	mkdir -p "$C"; rsync -a "$SPRINT_C/" "$C/"
else
	python3 "$TOP/../sprint/tools/mkdist.py" mac "$C" || { echo "   no drive C, see above"; rm -rf "$C"; }
fi
if [ -d "$C" ]
then
	rm -f "$C"/AUTO/XGDOS* "$C/SPRINT.PDF"          # the ST's manual: ours is in the menu Help
	rsync -a system/ "$C/"          # our own kernel, AES, desktop and XGDOS
	rm -f "$C/make.sh"
	python3 mac/files.py "$C" "$VERSION"
	rm -rf "$B/zip"; mkdir -p "$B/zip"; cp -R "$C" "$B/zip/SpriNT Drive"
	rm -f "$B/SpriNTtoMac-C.zip" "$B/SpriNT Drive.zip"; (cd "$B/zip" && zip -qrX "../SpriNT Drive.zip" "SpriNT Drive"); rm -rf "$B/zip"
	echo "   $B/SpriNT Drive.zip: drive C alone; package.sh puts it into the package"
fi

echo "== SpriNTtoMac.app"
cc -O2 -Wall -fobjc-arc -mmacosx-version-min=12.0 -I"$TOP/host" -Imac -c mac/main.m -o "$B/obj/main.o"
cc -O2 -Wall -fobjc-arc -mmacosx-version-min=12.0 -I"$TOP/host" -Imac -c mac/gpu.m -o "$B/obj/metal.o"
cc -O2 -Wall -fobjc-arc -mmacosx-version-min=12.0 -I"$TOP/host" -Imac -c mac/metalgl.m -o "$B/obj/metalgl.o"
cc -O2 -Wall -fobjc-arc -mmacosx-version-min=12.0 -I"$TOP/host" -Imac -c mac/midi.m -o "$B/obj/macmidi.o"
cc -O2 -Wall -fobjc-arc -mmacosx-version-min=12.0 -I"$TOP/host" -Imac -c mac/sound.m -o "$B/obj/macsound.o"
cc -O2 -Wall -mmacosx-version-min=12.0 -c mac/drive.c -o "$B/obj/drive.o"
cc -O2 -Wall -fobjc-arc -mmacosx-version-min=12.0 -Imac -c mac/settings.m -o "$B/obj/settings.o"
cc -O2 -Wall -fobjc-arc -mmacosx-version-min=12.0 -I"$TOP/host" -Imac -c mac/pad.m -o "$B/obj/pad.o"
mkdir -p "$APP/Contents/MacOS" "$R"
c++ -mmacosx-version-min=12.0 -o "$APP/Contents/MacOS/SpriNTtoMac" "$B/obj/main.o" "$B/obj/drive.o" "$B/obj/settings.o" "$B/obj/pad.o" "$B/obj/metal.o" "$B/obj/metalgl.o" "$B/obj/macmidi.o" "$B/obj/macsound.o" "$B/obj/host.o" "$B/obj/atari.o" "$B/obj/macvdi.o" "$B/obj/smp.o" "$B/obj/guest.o" "$B/obj/net.o" "$B/obj/native.o" "$B/obj/audio.o" "$B/obj/hostmidi.o" "$B/obj/layer.o" "$B/obj/theme.o" "$B/obj/sysfont.o" "$B/obj/live.o" "$B/obj/shape.o" "$B/obj/wall.o" "$B/obj/small.o" "$B/obj/spread.o" "$B/obj/slide.o" "$B/obj/usage.o" "$B/obj/clip.o" "$B/obj/files.o" "$B/obj/robot.o" "$B/obj/gpu.o" "$B/obj/gl.o" "$B/obj/glsoft.o" "$B/obj/crew.o" $OBJ \
	-lz -framework Cocoa -framework QuartzCore -framework Metal -framework AudioToolbox -framework CoreAudio -framework AVFoundation -framework CoreMIDI -framework IOKit -framework GameController 2>"$B/link.log" || { cat "$B/link.log"; exit 1; }
cp mac/Info.plist "$APP/Contents/Info.plist"
cp rom/tos.img machine.cnf COPYING COPYING.DejaVu mac/Credits.html host/pixel.h mac/gpu.metal host/shade.h mac/gl.metal mac/SpriNTtoMac.icns doc/manual/SpriNTtoMac.pdf "$R/"
mkdir -p "$R/scenes"; cp host/scenes/*.h "$R/scenes/"
if [ -d "$C" ]
then
	mkdir -p "$R/C"
	rsync -a --delete "$C/" "$R/C/"		# what a new user begins with
else
	echo "   without a drive C"
fi
if [ -d WALLPAPER ]
then
	mkdir -p "$R/WALLPAPER"
	rsync -a --delete WALLPAPER/ "$R/WALLPAPER/"
fi
codesign --force --sign - "$APP" 2>/dev/null || true
echo "built $APP - start it with: sh run.sh"
