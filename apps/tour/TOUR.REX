/* TOUR.REX - shows what SpriNTtoMac can do, by itself.  TOUR.PRG starts it.
 *
 *   TOUR [chapter ...]      only these: WINDOWS THEMES GLASS SHELLS JOBS DEMOS CPUS LOAD
 *                           SPACES SMALL WORD EXPOSE APPS PC SOUND WATER STAPLEY
 *   TOUR -chapter ...       all but these
 *
 * It uses the AES's port, AES.1, and MShell's, MSHELL.1.  The mouse is moved by the
 * script: leave it alone meanwhile.  Everything that the tour starts it ends again,
 * and the settings are put back.
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
options results
parse upper arg what
call rxwindow 'HIDE'
signal on syntax
signal on halt
signal on break_c
address 'AES.1'
nl = '0A'x
all = 'WINDOWS THEMES GLASS SHELLS JOBS DEMOS CPUS LOAD SPACES SMALL WORD EXPOSE APPS PC SOUND WATER STAPLEY'
started = ''; spaces = ''; shell = 0; page = 0
if left(strip(what), 1) = '-' then do   /* all but these */
  no = translate(what, ' ', '-'); what = ''
  do i = 1 to words(all)
    if wordpos(word(all, i), no) = 0 then what = what word(all, i)
  end
end
if words(what) = 0 then what = all

do 100                                  /* at the start of the system: the desktop first */
  'APPS'; if pos('EMUDESK', result) > 0 then leave
  call delay 10
end
'WORKSPACE'; home = result
'WORKSPACES'; list = result
do while list <> ''
  parse var list line (nl) list
  parse var line n flag w h colours .
  if n = home then do; SW = w; SH = h; end
end
if SW < 800 | SH < 500 then do
  'CAPTION 4 The tour|It needs a workspace with 800 x 500 or more,|with 32 bits and windows as layers.'
  call delay 400
  'CAPTION'
  exit 5
end
do i = 1 to 5                           /* what the user has set */
  name = word('THEME WINDOWS MENUS DIALOGS LAYERS', i)
  'SETTING' name; old.i = result
end

do i = 1 to words(what)
  chapter = word(what, i)
  if wordpos(chapter, all) = 0 then iterate
  interpret 'call' chapter'_'
  call tidy
end
call say_ 'That was it', 'Everything is as it was before.', 'Now it is your turn.'
call delay 250
call over
exit 0

syntax:
  why = 'line' sigl':' errortext(rc)
  if open('log', 'C:\TOUR\TOUR.LOG', 'W') then do; call writeln 'log', why; call close 'log'; end
  call say_ 'The tour has tripped', why
  call delay 300
halt:
break_c:
  call tidy
  call over
  exit 10

/* ---- tools ---- */

say_:                                   /* the caption: a title and lines */
  parse arg title
  text = title
  do k = 2 to arg()
    text = text'|'arg(k)
  end
  'CAPTION 4' text
  return

start:                                  /* a program: returns its number, its window is there */
  parse arg path, args, secs
  if secs = '' then secs = 8
  'START' path args
  if rc <> 0 then return 0
  id = result
  started = started id
  do secs * 5
    call delay 10
    if window(id) > 0 then leave
  end
  if pos('\DEMOS\', path) > 0 then do 100 until pos('fps', one_) > 0
    call window id                      /* it begins to draw */
    call delay 5
  end
  return id

window:                                 /* the upper window of a program: sets wx wy ww wh */
  parse arg who
  'WINDOWS'; wl_ = result
  do while wl_ <> ''
    parse var wl_ one_ (nl) wl_
    parse var one_ handle owner wx wy ww wh .
    if owner = who then return handle
  end
  return 0

place:                                  /* place its window: x y w h; w = '': as large as it is */
  parse arg who, x, y, w_, h_
  handle = window(who)
  if handle = 0 then return
  if w_ <> '' then do
    'WINDOW' handle 'SIZE' trunc(w_) trunc(h_)
    call delay 6
  end
  'WINDOW' handle 'MOVE' trunc(x) trunc(y)
  call delay 6
  return

top:
  handle = window(arg(1))
  if handle > 0 then 'WINDOW' handle 'FRONT'
  call delay 5
  return

drag:                                   /* a window by its title bar, over there and on */
  parse arg who, path
  handle = window(who)
  if handle = 0 then return
  x = wx + trunc(ww / 3); y = wy + 9
  'MOUSE' x y 500
  'BUTTON DOWN'
  do while path <> ''
    parse var path dx dy ms path
    x = x + dx; y = y + dy
    'MOUSE' x y ms
  end
  'BUTTON UP'
  return

tidy:                                   /* ends what has been started, the last one first */
  'MOUSE' SW%2 SH%2 200                 /* away from the menus */
  if shell then do
    if show('P', 'MSHELL.1') then address 'MSHELL.1' 'QUIT'
    shell = 0
    call delay 20
  end
  do k = words(started) to 1 by -1
    'QUIT' word(started, k)
    call delay 3
  end
  if words(started) > 0 then call delay 40
  'APPS'; left_ = nl || result
  do k = 1 to words(started)            /* one that knows no AP_TERM: close its windows */
    who_ = word(started, k)
    if pos(nl || who_' ', left_) = 0 then iterate
    do 8
      h_ = window(who_)
      if h_ = 0 then leave
      'WINDOW' h_ 'CLOSE'
      call delay 10
    end
  end
  do k = words(spaces) to 1 by -1
    'WORKSPACE CLOSE' word(spaces, k)
    call delay 25
  end
  if words(spaces) > 0 then 'WORKSPACE' home
  started = ''; spaces = ''
  return

over:
  do i = 1 to 5
    'SETTING' word('THEME WINDOWS MENUS DIALOGS LAYERS', i) old.i
  end
  'CAPTION'
  return

sh:                                     /* a key at a time, so that one can read it */
  parse arg text
  address 'MSHELL.1'
  do k = 1 to length(text)
    'SEND' tab '"'substr(text, k, 1)'"'
    call delay 2
  end
  'SENDKEY' tab 'RETURN'
  address 'AES.1'
  return

mshell:
  shell = 1
  id = start('C:\APPS\MSHELL\MSHELL.PRG')
  do 60 until show('P', 'MSHELL.1')
    call delay 10
  end
  call delay 60
  address 'MSHELL.1' 'TABS'
  parse var result tab .
  address 'AES.1'
  return id

/* ---- the chapters ---- */

WINDOWS_:
  call say_ 'Windows', 'Each GEM window is a layer of its own.', 'Dragging one costs its program nothing.'
  a = start('C:\DEMOS\PLASMA.APP'); call place a, SW * .10, SH * .15
  b = start('C:\DEMOS\TEAPOT.APP'); call place b, SW * .45, SH * .20
  c = start('C:\DEMOS\WATER.APP'); call place c, SW * .28, SH * .42
  call delay 60
  call drag c, SW%5 (-SH%6) 900 (-SW%4) (-SH%12) 900 SW%6 SH%8 900
  call say_ 'Windows', 'All of them go on while they are moved,', 'and nothing behind them is drawn again.'
  call drag b, (-SW%5) SH%7 800 SW%4 (-SH%7) 800
  call delay 100
  return

THEMES_:
  call say_ 'Themes', 'The title bars of nine other systems.', 'The control panel goes with them.'
  a = start('C:\DEMOS\SHAPES.APP'); call place a, SW * .08, SH * .18
  'MENU 3 "Control Panel"'
  call delay 60
  'WINDOWS'; list = result
  do while list <> ''
    parse var list line (nl) list
    if pos('CONTROL PANEL', line) > 0 then 'WINDOW' word(line, 1) 'MOVE' trunc(SW * .5) trunc(SH * .3)
  end
  names = 'GEM|Haiku|Windows 95|Amiga 1.3|Amiga 3|Classic Mac|Platinum|Aqua|NeXTSTEP|RISC OS|'
  do t = 1 to 9
    'SETTING THEME' t
    call say_ 'Themes', part(names, t + 1), 'Panel "Themes"; a program can choose its own.'
    call delay 75
  end
  'SETTING THEME' old.1
  'WINDOWS'; list = result
  do while list <> ''
    parse var list line (nl) list
    if pos('CONTROL PANEL', line) > 0 then 'WINDOW' word(line, 1) 'CLOSE'
  end
  return

part: procedure
  parse arg s, n
  do n - 1; parse var s . '|' s; end
  parse var s p '|' .
  return p

GLASS_:
  call say_ 'Glass', 'Windows, menus and dialogs can be seen through,', 'and what is behind them is blurred.'
  a = start('C:\DEMOS\PLASMA.APP'); call place a, SW * .15, SH * .2, SW * .45, SH * .5
  call mshell
  call place id, SW * .3, SH * .35
  handle = window(id)
  call sh 'ls -l /c'
  do s = 100 to 30 by -5
    'WINDOW' handle 'GLASS' s
    call delay 8
  end
  call drag id, (-SW%6) (-SH%8) 900 SW%5 SH%10 900
  'SETTING DIALOGS 40'; 'SETTING MENUS 40'
  call say_ 'Glass', 'Dialogs and menus: panel "Screens".'
  'APP EMUDESK'
  call delay 20
  'MENU 3 9'
  call delay 150
  'PRESS OK'
  if rc <> 0 then 'KEY 1C0D'
  'WINDOW' handle 'GLASS 100'
  'SETTING DIALOGS' old.4; 'SETTING MENUS' old.3
  return

SHELLS_:
  call say_ 'MShell', 'One terminal, five shells: a Unix one,', 'the Amiga''s, VMS, CP/M and DOS.'
  call mshell
  call place id, SW * .12, SH * .14, SW * .6, SH * .6
  call sh 'ls -l /c/apps/mshell'
  call delay 80
  say.1 = 'ASH dir c:'; say.2 = 'VSH show system'; say.3 = 'CPM dir'; say.4 = 'DOS dir /w c:\apps'
  title.1 = 'The Amiga''s shell'; title.2 = 'VMS'; title.3 = 'CP/M'; title.4 = 'DOS'
  look.1 = 'WB20'; look.2 = 'VMS'; look.3 = 'PHOSPHOR'; look.4 = 'OCEAN'
  do t = 1 to 4
    parse var say.t kind line
    call say_ 'MShell:' title.t, 'Each tab has its own shell, colours and font.'
    address 'MSHELL.1' 'NEWTAB SHELL' kind
    tab = result
    address 'MSHELL.1' 'PRESET' tab look.t
    call delay 60
    call sh line
    call delay 110
  end
  return

JOBS_:
  call say_ 'Jobs', 'Control-Z stops a program, bg and fg let it go on.', 'The tab shows what is running.'
  call mshell
  call place id, SW * .15, SH * .16, SW * .6, SH * .6
  big = '/c/apps/doze/c.img'
  if ~exists('C:\APPS\DOZE\C.IMG') then big = '/c/apps/spide/*.prg /c/apps/edword/*.prg /c/apps/*/*.prg'
  call sh 'gzip -9 -c' big '> /dev/null &'
  call sh 'gzip -9 -c' big '> /dev/null &'
  call delay 40
  call sh 'jobs'
  call delay 80
  call sh 'gzip -9 -c' big '> /dev/null'
  call delay 50
  address 'MSHELL.1' 'SENDKEY' tab '^Z'
  call delay 60
  call sh 'jobs'
  call delay 80
  call sh 'bg'
  call delay 40
  call sh 'jobs'
  call delay 80
  call say_ 'Jobs', 'And killall ends all of them.'
  do t = 1 to 8
    address 'MSHELL.1' 'SEND' tab '"gzip -9 -c' big big '> /dev/null &"'
    address 'MSHELL.1' 'SENDKEY' tab 'RETURN'
    call delay 3
  end
  call sh 'killall gzip'
  call delay 60
  call sh 'jobs'
  call delay 100
  return

DEMOS_:
  call say_ 'All at once', 'Ten programs that never stop drawing.', 'What the GPU draws goes straight into the window.'
  list = 'TEAPOT PLASMA GALAXY FIRE PLANET LINES FLIGHT WATER SHAPES TEAPOTS'
  p = start('C:\PULSE.APP')
  do t = 1 to 10
    id = start('C:\DEMOS\'word(list, t)'.APP')
    call place id, SW * (.02 + .2 * ((t - 1) // 5)), SH * (.06 + .36 * ((t - 1) % 5)), SW * .19, SH * .33
  end
  call say_ 'All at once', 'Each is a GEM program with a window, a menu and a', 'process of its own. Pulse shows the processors.'
  call top p
  call delay 300
  return

CPUS_:
  call say_ 'Processors', 'SpriNTtoMac has several 68030s.', 'Teapots, drawn by them and not by the GPU:'
  p = start('C:\PULSE.APP')
  call window p
  px = wx; py = wy; ph = wh; pw = ww
  a = start('C:\DEMOS\TEAPOT.APP'); call place a, SW * .02, SH * .08, SW * .3, SH * .4
  b = start('C:\DEMOS\SHAPES.APP'); call place b, SW * .34, SH * .08, SW * .3, SH * .4
  c = start('C:\DEMOS\PLASMA.APP'); call place c, SW * .66, SH * .08, SW * .3, SH * .4
  d = start('C:\DEMOS\FIRE.APP'); call place d, SW * .5, SH * .52, SW * .3, SH * .36
  'APP' a; call delay 10; 'MENU "Draw" 68030'
  'APP' b; call delay 10; 'MENU "Draw" 68030'
  call delay 150
  n = cpus()
  call say_ 'Processors', 'A click in Pulse switches one of them off...'
  call top p
  call delay 30
  call window p
  do 2                                  /* beside the buttons: now it has the mouse */
    'MOUSE' wx + 40 wy + wh - 40 300
    'BUTTON DOWN'; call delay 5; 'BUTTON UP'
    call delay 20
  end
  do t = n to 2 by -1
    call pulse_button t
    call delay 25
  end
  call delay 120
  call say_ 'Processors', '...and on again.'
  do t = 2 to n
    call pulse_button t
    call delay 25
  end
  call delay 120
  return

cpus: procedure                         /* how many there are */
  n = 0
  if open('c', 'U:\KERN\CPUS', 'R') then do
    do until eof('c')
      w_ = word(readln('c'), 1)
      if left(w_, 3) = 'cpu' & datatype(substr(w_, 4), 'W') then n = n + 1
    end
    call close 'c'
  end
  return max(n, 1)

pulse_button:                           /* the button of processor arg(1): see pulse.c */
  call window p
  rows = n * 22
  y0 = 8; if rows < 84 then y0 = 8 + (84 - rows) % 2
  inner = max(rows, 84) + 16            /* its work area is at the bottom of the window */
  x = wx + 112; y = wy + wh - inner + y0 + (arg(1) - 1) * 22 + 8
  'MOUSE' x y 200
  'BUTTON DOWN'; call delay 5; 'BUTTON UP'
  return

LOAD_:
  call say_ 'Load', 'How much work can wait before one feels it?'
  a = start('C:\DEMOS\TEAPOT.APP'); call place a, SW * .62, SH * .08, SW * .34, SH * .42
  p = start('C:\PULSE.APP')
  call mshell
  call place id, SW * .03, SH * .1, SW * .57, SH * .5
  big = '/c/apps/doze/c.img'
  if ~exists('C:\APPS\DOZE\C.IMG') then big = '/c/apps/spide/*.prg /c/apps/edword/*.prg /c/apps/*/*.prg'
  do t = 1 to 40
    address 'MSHELL.1' 'SEND' tab '"gzip -9 -c' big '> /dev/null &"'
    address 'MSHELL.1' 'SENDKEY' tab 'RETURN'
    call delay 3
  end
  do t = 1 to 10
    call say_ 'Load', '40 programs that never wait. Load average:' load(), 'A window is moved by the mouse all the same.'
    if t // 3 = 1 then call drag a, (-SW%7) (SH%7) 500 SW%7 (-SH%7) 500
    call delay 40
  end
  t0 = time('E')
  address 'MSHELL.1' 'RUN' tab '"ls -l /c/apps" TIMEOUT 20'
  call say_ 'Load', 'And a directory still takes' format(time('E') - t0,, 2) 'seconds in the shell.'
  call delay 150
  call sh 'killall gzip'
  call delay 60
  return

load: procedure
  l = '?'
  if open('c', 'U:\KERN\LOADAVG', 'R') then do; l = word(readln('c'), 1); call close 'c'; end
  return l

SPACES_:
  call say_ 'Workspaces', 'As on the Amiga: several screens, each with its', 'own programs, menu bar, size and colours.'
  a = start('C:\DEMOS\GALAXY.APP'); call place a, SW * .2, SH * .2, SW * .5, SH * .5
  'WORKSPACE NEW'; two = result; spaces = spaces two
  call delay 150
  'START IN' two 'C:\DEMOS\PLANET.APP'; b = result; started = started b
  call delay 80
  call say_ 'Workspaces', 'Pull one down by its menu bar:', 'behind it the other one goes on.'
  'MOUSE' trunc(SW * .55) 8 600
  'BUTTON DOWN'
  'MOUSE' trunc(SW * .55) trunc(SH * .6) 1200
  call delay 60
  'MOUSE' trunc(SW * .55) trunc(SH * .3) 700
  'MOUSE' trunc(SW * .55) trunc(SH * .75) 700
  call delay 60
  'MOUSE' trunc(SW * .55) 8 900
  'BUTTON UP'
  'MOUSE' SW%2 SH%2 300
  call delay 60
  return

SMALL_:
  'MOUSE' SW%2 SH%2 200
  call say_ 'The ST''s own screens', 'A workspace in ST low: 320 x 200, 16 colours,', 'in a window on this one.'
  'WORKSPACE NEW 402 SMALL'; two = result; spaces = spaces two
  call delay 200
  call say_ 'The ST''s own screens', 'The gadget in its menu bar makes it as large', 'as this window, and small again.'
  'WORKSPACE SIZE' two
  call delay 150
  'WORKSPACE SIZE' two
  call delay 100
  return

WORD_:
  writer = 'C:\APPS\EDWORD\EDWORD.PRG'
  if ~exists(writer) then return
  call say_ 'A program for the ST', 'EdWord on a screen of 640 x 200 with 4 colours,', 'in a window.'
  'WORKSPACE NEW 409 SMALL'; two = result; spaces = spaces two
  call delay 120
  'START IN' two 'COARSE' writer; a = result; started = started a
  call delay 250
  'TYPE This is the medium resolution of 1985.'
  call delay 100
  call say_ 'A program for the ST', 'The same, as large as the screen:'
  'WORKSPACE SIZE' two
  'MOUSE' SW%2 SH%2 300                /* away from the menus */
  call delay 60
  'TYPE  It is still 640 x 200.'
  call delay 150
  address 'EDWORD.1' 'QUIT FORCE'
  call delay 60
  'WORKSPACE CLOSE' two
  spaces = ''; started = ''
  'WORKSPACE' home
  call delay 60
  call say_ 'A program for the ST', 'And here, with letters from XGDOS in the', 'full resolution of the Mac''s display.'
  a = start(writer,, 12)
  call place a, SW * .08, SH * .1, SW * .7, SH * .7
  'TYPE The same program, in 32 bits and with fine text.'
  call delay 250
  address 'EDWORD.1' 'QUIT FORCE'
  return

EXPOSE_:
  call say_ 'All windows', 'In the menu at the right: all windows,', 'those of one program, or all workspaces.'
  do t = 1 to 6
    id = start('C:\DEMOS\'word('TEAPOT PLASMA GALAXY WATER PLANET FIRE', t)'.APP')
    call place id, SW * (.05 + .08 * t), SH * (.05 + .07 * t)
  end
  call delay 50
  'EXPOSE ALL' trunc(SW * .5) trunc(SH * .5)
  call delay 60
  'WORKSPACE NEW'; two = result; spaces = spaces two
  call delay 120
  'EXPOSE WORKSPACES'
  call delay 60
  return

APPS_:
  call say_ 'Programs made with SpIDE', 'Drawn in the user''s theme.'
  list = 'FSHEET\SPIDE\FSHEET.PRG FCAL\SPIDE\FCAL.PRG FDRAW\SPIDE\FDRAW.PRG EDCOUNTS\SPIDE\EDCOUNTS.PRG FCONTACT\SPIDE\FCONTACT.PRG'
  n = 0
  do t = 1 to words(list)
    path = 'C:\APPS\'word(list, t)
    if ~exists(path) then iterate
    id = start(path)
    call place id, SW * (.03 + .07 * n), SH * (.06 + .07 * n)
    n = n + 1
  end
  do t = 1 to 4
    v = word('1 7 4 9', t)
    'SETTING THEME' v
    call say_ 'Programs made with SpIDE', 'They change with the theme:' part('Haiku|Aqua|Amiga 3|RISC OS|', t)
    call delay 150
  end
  'SETTING THEME' old.1
  return

PC_:
  if ~exists('C:\APPS\DOZE\C.IMG') then return
  call say_ 'A PC', 'Doze is a 386, made of a 68030, made of a Mac.', 'It starts FreeDOS...'
  a = start('C:\APPS\DOZE\DOZE.PRG',, 15)
  call place a, SW * .1, SH * .08
  call delay 400
  'TYPE gem'; 'KEY 1C0D'
  call say_ 'A PC', '...and the GEM of the PC, in a window of this one.'
  call delay 500
  return

SOUND_:
  call say_ 'Sound', 'What programs send to the MIDI port the Mac plays.', 'The mixer has a slider for each program.'
  m = start('C:\APPS\MIXER\MIXER.APP'); call place m, SW * .55, SH * .15
  a = start('C:\APPS\MIDI\MIDIPLAY.APP', 'C:\APPS\MIDI\PRELUDE.MID'); call place a, SW * .1, SH * .15
  call delay 700
  return

WATER_:
  call say_ 'Hide and show', 'Windows sink into the water,', 'and their waves meet.'
  do t = 1 to 5
    id = start('C:\DEMOS\'word('TEAPOT PLASMA GALAXY PLANET SHAPES', t)'.APP')
    call place id, SW * (.04 + .19 * (t - 1)), SH * (.12 + .3 * (t // 2)), SW * .26, SH * .36
  end
  call delay 40
  'HIDE ALL'
  call delay 130
  'HIDE NONE'
  call delay 130
  return

STAPLEY_:
  if ~exists('C:\STAPLEY\STAPLEY.APP') then return
  call say_ 'Stapley', 'He watches what you do, and helps.', 'Nobody has asked him to.'
  a = start('C:\STAPLEY\STAPLEY.APP')
  do 40 until show('P', 'STAPLEY.1')
    call delay 10
  end
  call delay 60
  address 'STAPLEY.1' 'SAY I notice you are watching a tour.|Can I help you with that?'
  call delay 250
  call say_ 'Stapley', 'A right click on him has the answer: "Detonate".'
  address 'STAPLEY.1' 'DETONATE'
  call delay 350
  return
