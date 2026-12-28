; SpIDE form
form main "Marshal" window 720 440 sizable remember open=main_open resize=main_resize
canvas yard 8 8 440 392 "" across=stretch down=stretch draw=yard_draw click=yard_click
label which 456 8 256 16 "Workspace 1" across=right
label l1 456 34 56 16 "Theme:" across=right
combo theme 520 32 192 16 "As the others\nGEM\nHaiku\nWindows 95\nAmiga 1.3\nAmiga 3\nClassic Mac\nPlatinum\nAqua\nNeXTSTEP\nRISC OS" across=right change=theme_changed
label l2 456 58 56 16 "Nice:" across=right
combo nice 520 56 192 16 "First\nBefore others\nNormal\nAfter others\nLater\nWhen all is idle" across=right change=nice_changed
label l3 520 76 192 16 "for all of its programs" across=right
table apps 456 100 256 300 "Program:12\nCPU:5>\nNice:4>\nState:7" across=right down=stretch change=apps_changed
button show 456 408 80 24 "Go there" across=right down=bottom click=space_show
button tile 544 408 80 24 "Tidy" across=right down=bottom click=space_tile
button pause 632 408 80 24 "Pause" across=right down=bottom click=space_pause
label tip 8 412 432 16 "Drag a window, also to another workspace." across=stretch down=bottom
