#!/bin/sh
# package.sh - what others get: build/SpriNTtoMac-<version>.zip, after build.sh.
#   sh package.sh
# In it, in one folder: READ ME FIRST.pdf, SpriNTtoMac.app without a drive in it, and SpriNT Drive.zip,
# which belongs into Documents.  The app finds it there, and helps those who have put it somewhere else
# (findDrive in mac/main.m, drive_find() in mac/drive.c).
#
# SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen - GNU GPL v2 or later, see COPYING
set -e
cd "$(dirname "$0")"; B=$PWD/build
APP=SpriNTtoMac.app; DRIVE="$B/SpriNT Drive.zip"; READ=doc/install/READ-ME-FIRST.pdf
for f in "$APP/Contents/MacOS/SpriNTtoMac" "$DRIVE" "$READ"; do [ -f "$f" ] || { echo "package.sh: no $f. First: sh build.sh"; exit 1; }; done
[ "$DRIVE" -nt system/GEM/GEMAES.SYS ] || { echo "package.sh: the system is newer than $DRIVE. First: sh build.sh"; exit 1; }
VERSION=$(sed -n 's/.*CFBundleShortVersionString<\/key><string>\([^<]*\).*/\1/p' mac/Info.plist)
N="SpriNTtoMac $VERSION"; Z="$B/SpriNTtoMac-$VERSION.zip"
rm -rf "$B/package"; mkdir -p "$B/package/$N"
rsync -a --exclude /Contents/Resources/C "$APP" "$B/package/$N/"
cp "$DRIVE" "$B/package/$N/"; cp "$READ" "$B/package/$N/READ ME FIRST.pdf"
# nothing that is only here: what must never be given to others
if unzip -l "$DRIVE" | grep -iE '\.(mod|xm|s3m|sndh|st|msa|adf|rom|key|mp3)$'; then echo "package.sh: that must not be in it"; exit 1; fi
find "$B/package" -name .DS_Store -delete; xattr -cr "$B/package" 2>/dev/null || true
codesign --force --sign - "$B/package/$N/$APP" && codesign --verify --strict "$B/package/$N/$APP"
rm -f "$Z"; (cd "$B/package" && ditto -c -k --keepParent "$N" "$Z"); rm -rf "$B/package"
ls -lh "$Z"; echo "Try it as somebody would who has just got it: on another Mac, or as another user"
