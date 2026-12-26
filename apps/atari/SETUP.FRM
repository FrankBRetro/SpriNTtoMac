; SpIDE form
form setup "Settings" dialog 456 312 modal settings
label l1 16 18 96 16 "Machine:"
combo machine 120 16 144 16 "ST\nMega ST\nSTE\nMega STE\nTT\nFalcon"
label l2 16 42 96 16 "Memory:"
combo memory 120 40 144 16 "512 KB\n1 MB\n2 MB\n4 MB\n8 MB\n14 MB"
label l3 16 66 96 16 "Monitor:"
combo monitor 120 64 144 16 "Colour\nMonochrome\nVGA"
label l4 16 90 96 16 "Speed:"
combo speed 120 88 240 16 "As the original\n2 times as fast\n4 times as fast\n8 times as fast\nAs fast as the Mac can"
check borders 16 120 424 16 "Show the borders, too"
check quick 16 144 424 16 "Floppy disks load faster than they did"
box b1 16 168 424 88 "Files"
label l5 32 186 72 16 "Drive C:"
edit drive 112 184 272 16 "" max=120
button pick1 392 184 32 16 "..." click=pick_drive
label l6 32 210 72 16 "TOS:"
edit tos 112 208 272 16 "" max=120
button pick2 392 208 32 16 "..." click=pick_tos
label l7 112 232 312 16 "Empty: EmuTOS, which is built in"
button ok 240 272 88 16 "OK" default close
button cancel 344 272 88 16 "Cancel" cancel
