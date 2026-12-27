#!/bin/sh
# make.sh - builds the files of this folder: the kernel from ../kernel, the AES and
# the desktop from fAES with the parts that only SpriNTtoMac has (LAYERS=1), and the
# control panel with SpIDE's looks from the ST's SpriNT.
#   sh system/make.sh [folder of fAES [folder of SpriNT]]
set -e
cd "$(dirname "$0")/.."; TOP=$(pwd); AES=${1:-$TOP/../new-aes/emutos-standalone-desktop}; ST=${2:-$TOP/../sprint}
make -C kernel install
cd "$AES"
make -f loadaes.mk UNIQUE=uk LAYERS=1 obj/aesmac/GEMAES.SYS
make emudesk LAYERS=1
mkdir -p "$TOP/system/GEM"
cp obj/aesmac/GEMAES.SYS "$TOP/system/GEM/"
cp obj/deskmac/EMUDESK.PRG "$TOP/system/"
make -C "$ST/acc" macpanel.acc
cp "$ST/acc/macpanel.acc" "$TOP/system/SPRPANEL.ACC"
