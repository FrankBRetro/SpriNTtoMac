#!/bin/sh
# longnames.sh drive - the files that longnames.c wants, in the folder LN of a drive C that is not in use otherwise
# (P.TOS, a program that ends with 7, has to be there as "A program with a name.tos")
D=$1/LN; mkdir "$D" || exit 1
printf one >"$D/My long name.text"; printf d1 >"$D/Document-1.txt"; printf d2 >"$D/Document-2.txt"; printf old >"$D/settings-old.inf"
printf gr >"$D/Grün und blau.txt"; printf x >"$D/日本.txt"; printf r >"$D/readme.txt"; printf m >"$D/Mixed.txt"
