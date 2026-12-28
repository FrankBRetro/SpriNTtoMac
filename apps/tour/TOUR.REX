/* TOUR.REX - shows what SpriNTtoMac can do, by itself.  TOUR.PRG starts it.
 *
 *   TOUR [chapter ...]      only these: WINDOWS THEMES LOOKS GLASS SHELLS JOBS DEMOS CPUS
 *                           LOAD SPACES SMALL WORD HIRES DOCK EXPOSE APPS PC SOUND GAMES WATER
 *                           BUILD STAPLEY
 *   TOUR -chapter ...       all but these
 *
 * It uses the AES's port, AES.1, and MShell's, MSHELL.1.  The mouse is moved by the
 * script: leave it alone meanwhile.  Everything that the tour starts it ends again,
 * and the settings are put back.
 *
 * Stapley leads it, if he is there: say_ goes through his port, STAPLEY.1.  He comes along
 * to other workspaces with layers; elsewhere, and without him, it is a caption.  The last chapter is his last, too.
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
all = 'WINDOWS THEMES LOOKS GLASS SHELLS JOBS DEMOS CPUS LOAD SPACES SMALL WORD HIRES DOCK EXPOSE APPS PC SOUND GAMES WATER BUILD STAPLEY'
started = ''; spaces = ''; shell = 0; guide = 0; away = 0; gone = 0; spide = 0; travelled = 0; staple = 0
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

put = ''
call aside
call meet
do i = 1 to words(what)
  chapter = word(what, i)
  if wordpos(chapter, all) = 0 then iterate
  interpret 'call' chapter'_'
  call tidy
end
if gone then 'CAPTION 4 That was it|Everything is as it was before.|Nearly everything.'
else call say_ 'That was it', 'Everything is as it was before.', 'Now it is your turn.'
call delay 300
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

meet:                                   /* the guide */
  if ~exists('C:\STAPLEY\STAPLEY.APP') then return
  if ~show('P', 'STAPLEY.1') then 'START C:\STAPLEY\STAPLEY.APP'   /* he may have asked for this himself */
  do 60 until show('P', 'STAPLEY.1'); call delay 10; end
  if ~show('P', 'STAPLEY.1') then return
  address 'STAPLEY.1' 'GUIDE ON'
  if rc <> 0 then return                /* an older one, who only has ideas of his own */
  guide = 1
  call find_program 'STAPLEY'; staple = o_
  call delay 80
  call walk .5, 1
  call delay 120
  call say_ 'Welcome', 'Welcome to SpriNTtoMac', '- Tyndrum v1.0'
  call delay 350
  call say_ 'Welcome', 'I am Staple-y, and I shall', 'be holding this tour together.'
  call delay 300
  call say_ 'Welcome', 'Please keep your hands, and your mouse,', 'inside the vehicle at all times.'
  call delay 300
  call walk .78, 1
  return

walk:                                   /* he goes there: parts of the screen */
  parse arg x_, y_
  if guide then address 'STAPLEY.1' 'WALK' trunc(SW * x_) trunc(SH * y_)
  return

along:                                  /* he comes along to that workspace, if it is one with layers */
  parse arg to_
  away = 1
  if ~guide then return
  'APP' staple 'GOTO' to_
  if rc <> 0 then return
  if to_ <> home then travelled = 1
  do 20                                 /* he goes when he next waits for something */
    call delay 5
    if window(staple) > 0 then do; away = 0; leave; end
  end
  return

back:                                   /* and home again */
  if travelled then 'APP' staple 'GOTO' home
  travelled = 0
  call delay 10
  return

say_:                                   /* a title, which is only for the caption, and lines */
  parse arg title
  text = ''
  do k = 2 to arg()
    text = text'|'arg(k)
  end
  if guide & ~away then address 'STAPLEY.1' 'SAY' substr(text, 2)
  else 'CAPTION 4' title || text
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
  call back
  do k = words(spaces) to 1 by -1
    'WORKSPACE CLOSE' word(spaces, k)
    call delay 25
  end
  if words(spaces) > 0 then 'WORKSPACE' home
  if away then 'CAPTION'
  away = 0
  started = ''; spaces = ''
  return

aside:                                  /* what the user has open goes beyond the right edge until the end */
  'WINDOWS'; wl_ = result
  do while wl_ <> ''
    parse var wl_ one_ (nl) wl_
    parse var one_ handle . wx wy ww wh . title_
    if strip(title_) = '' | ~datatype(wh, 'W') | wx >= SW then iterate   /* the dock, and helpers without a name */
    put = put handle wx wy
    'WINDOW' handle 'MOVE' SW + 20 wy
  end
  if put <> '' then call delay 40
  return

over:
  do while words(put) > 2
    parse var put handle wx wy put
    'WINDOW' handle 'MOVE' wx wy
  end
  if guide & ~gone then address 'STAPLEY.1' 'GUIDE OFF'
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
  call say_ 'Windows', 'These are windows. Each is a layer of its own,', 'like a sheet of paper. I know about paper.'
  a = start('C:\DEMOS\PLASMA.APP'); call place a, SW * .10, SH * .15
  b = start('C:\DEMOS\TEAPOT.APP'); call place b, SW * .45, SH * .20
  c = start('C:\DEMOS\WATER.APP'); call place c, SW * .28, SH * .42
  call delay 60
  call drag c, SW%5 (-SH%6) 900 (-SW%4) (-SH%12) 900 SW%6 SH%8 900
  call say_ 'Windows', 'I can wave one about, and nobody minds.', 'In 1985 this would have been a white smear.'
  call drag b, (-SW%5) SH%7 800 SW%4 (-SH%7) 800
  call delay 100
  return

THEMES_:
  call say_ 'Themes', 'It can dress up as nine other systems,', 'with love, to the ones that we grew up with.'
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
    call say_ 'Themes', part(names, t + 1)'.', part('Quick, friendly, and still a joy to use.|The Start button. Everybody found it.|Real multitasking, in 1985. Hats off!|As elegant as a desktop has ever been.|It taught all of us to point and click.|Every pixel just where it should be.|It made everybody want to touch the screen.|So far ahead that it is still with us.|Beautiful letters, years before the rest.|', t)
    call delay 170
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

LOOKS_:                                 /* another theme in each workspace */
  call say_ 'A theme for each workspace', 'Every workspace can have its own style.', 'This one shall be Aqua.'
  'LOOK 7'
  a = start('C:\DEMOS\GALAXY.APP'); call place a, SW * .2, SH * .2, SW * .5, SH * .5
  call delay 150
  'WORKSPACE NEW'; two = result; spaces = spaces two
  call delay 60
  call along two
  'LOOK 3'
  'PICTURE Live: Northern lights'
  b = start('C:\DEMOS\TEAPOT.APP'); call place b, SW * .2, SH * .3, SW * .45, SH * .45
  call say_ 'A theme for each workspace', 'Next door it is an Amiga, and the sky behind', 'it is alive. That suits it.'
  call delay 150
  'MOUSE' trunc(SW * .55) 8 600
  'BUTTON DOWN'
  'MOUSE' trunc(SW * .55) trunc(SH * .5) 1200
  call delay 200
  'MOUSE' trunc(SW * .55) 8 900
  'BUTTON UP'
  call delay 60
  'PICTURE -'
  call back
  'WORKSPACE' home; away = 0; 'CAPTION'
  'LOOK -'
  return

GLASS_:
  call say_ 'Glass', 'This terminal is made of frosted glass.', 'People who type in glass houses...'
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
  call say_ 'Glass', 'Dialogs and menus, too. Clearly.'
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
  call say_ 'MShell', 'MShell speaks five languages,', 'and is polite in every one of them.'
  call mshell
  call place id, SW * .12, SH * .14, SW * .6, SH * .6
  call sh 'ls -l /c/apps/mshell'
  call delay 80
  say.1 = 'ASH dir c:'; say.2 = 'VSH show system'; say.3 = 'CPM dir'; say.4 = 'DOS dir /w c:\apps'
  title.1 = 'The Amiga''s shell'; title.2 = 'VMS'; title.3 = 'CP/M'; title.4 = 'DOS'
  look.1 = 'WB20'; look.2 = 'VMS'; look.3 = 'PHOSPHOR'; look.4 = 'OCEAN'
  quip.1 = 'Elegant, and multitasking since 1985.'
  quip.2 = 'Rock solid. Some have been up for years.'
  quip.3 = 'A whole office in 64 KB. Respect.'
  quip.4 = 'A generation knows it by heart.'
  do t = 1 to 4
    parse var say.t kind line
    call say_ 'MShell:' title.t, title.t'.', quip.t
    address 'MSHELL.1' 'NEWTAB SHELL' kind
    tab = result
    address 'MSHELL.1' 'PRESET' tab look.t
    call delay 60
    call sh line
    call delay 110
  end
  return

JOBS_:
  call say_ 'Jobs', 'Control-Z stops a program where it stands,', 'and bg lets it go on behind your back.'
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
  call say_ 'Jobs', 'And this is killall.', 'I look away when they do that.'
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
  call say_ 'All at once', 'Ten programs that never stop drawing.', 'Please count them, in case one escapes.'
  list = 'TEAPOT PLASMA GALAXY FIRE PLANET LINES FLIGHT WATER SHAPES TEAPOTS'
  p = start('C:\PULSE.APP')
  do t = 1 to 10
    id = start('C:\DEMOS\'word(list, t)'.APP')
    call place id, SW * (.02 + .2 * ((t - 1) // 5)), SH * (.06 + .36 * ((t - 1) % 5)), SW * .19, SH * .33
  end
  call say_ 'All at once', 'Each is an ordinary GEM program.', 'The Mac''s GPU does the heavy lifting.'
  call top p
  call delay 300
  return

CPUS_:
  call say_ 'Processors', 'It has several 68030s. Atari gave you one,', 'and thought that generous.'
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
  call say_ 'Processors', 'Let us switch some off, and see', 'whether anybody complains.'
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
  call say_ 'Processors', 'Somebody has complained.', 'All back to work!'
  do t = 2 to n
    call pulse_button t
    call delay 25
  end
  call delay 60
  call threads
  return

threads:                                /* the meters in the menu bar (PROCBAR.ACC), and what opens out of them */
  call find_program 'PROCBAR'
  own_ = o_
  key_ = 'PLACE 'own_' '; 'BAR'; parse var result (key_) mx my mw mh .
  if own_ = 0 | ~datatype(mw, 'W') then return
  call say_ 'Threads', 'The meters in the menu bar open, too, like', 'the ones of BeOS: every thread, and live.'
  call delay 60
  /* he cannot talk while that is open: it has the mouse, and the screen */
  call click_ mx + mw % 2, my + mh % 2
  call delay 40
  call lowest own_
  if ah > 0 then do
    'MOUSE' ax + aw * 2 % 3 ay + 2 + (ah - 4) * 5 % 12 500  /* the third of its six lines */
    call delay 80
    call window own_
    if ww > aw then do
      'MOUSE' wx + ww - 40 ay + 2 + (ah - 4) * 5 % 12 400
      call delay 350
      do t = 2 to 6 by 2                /* over some of the lines: what can be done with them */
        'MOUSE' wx + ww % 4 wy + wh * t % 9 400
        call delay 80
      end
    end
  end
  call click_ SW * .3, SH * .95         /* beside it: it closes */
  call delay 20
  call say_ 'Threads', 'Each can have a nice level of its own.', 'BeOS did all that first. Thank you!'
  call delay 200
  return

lowest:                                 /* the lowest window of a program: ax ay aw ah */
  ah = 0
  'WINDOWS'; wl_ = result
  do while wl_ <> ''
    parse var wl_ one_ (nl) wl_
    parse var one_ . owner x_ y_ w_ hh_ .
    if owner = arg(1) then do; ax = x_; ay = y_; aw = w_; ah = hh_; end
  end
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
  call say_ 'Load', 'I shall now start far too many programs.', 'For science.'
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
    call say_ 'Load', '40 programs, none of which ever waits.', 'Load average:' load()'. My pulse: steady.'
    if t // 3 = 1 then call drag a, (-SW%7) (SH%7) 500 SW%7 (-SH%7) 500
    call delay 40
  end
  t0 = time('E')
  address 'MSHELL.1' 'RUN' tab '"ls -l /c/apps" TIMEOUT 20'
  call say_ 'Load', 'And a directory still took', format(time('E') - t0,, 2) 'seconds. I have waited longer for toner.'
  call delay 150
  call sh 'killall gzip'
  call delay 60
  return

load: procedure
  l = '?'
  if open('c', 'U:\KERN\LOADAVG', 'R') then do; l = word(readln('c'), 1); call close 'c'; end
  return l

SPACES_:
  call say_ 'Workspaces', 'One desk is never enough. This one has', 'another behind it. Follow me, please.'
  a = start('C:\DEMOS\GALAXY.APP'); call place a, SW * .2, SH * .2, SW * .5, SH * .5
  'WORKSPACE NEW'; two = result; spaces = spaces two
  call delay 60
  call along two
  b = start('C:\DEMOS\PLANET.APP'); call place b, SW * .2, SH * .3, SW * .45, SH * .45
  call say_ 'Workspaces', 'Each has a picture of its own. Pull this one', 'down by its menu bar: behind it is the other.'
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
  call say_ 'Workspaces', 'And I am in both, but never at once.', 'I have checked.'
  call delay 200
  return

SMALL_:
  'MOUSE' SW%2 SH%2 200
  call say_ 'The ST''s own screens', 'A whole ST in a window: 320 x 200, 16 colours.', 'We thought that was photographic.'
  'WORKSPACE NEW 402 SMALL'; two = result; spaces = spaces two
  call delay 200
  call say_ 'The ST''s own screens', 'And enlarged, for those of us', 'whose eyes are also from 1985.'
  'WORKSPACE SIZE' two
  call delay 150
  'WORKSPACE SIZE' two
  call delay 100
  return

WORD_:
  writer = 'C:\APPS\EDWORD\EDWORD.PRG'; letter = 'C:\TOUR\LETTER.RTF'   /* large letters: it is a small screen */
  if ~exists(writer) then return
  if ~exists(letter) then letter = ''
  call say_ 'A program for the ST', 'EdWord, exactly as an ST shows it:', '640 x 200, four colours, in a window.'
  'WORKSPACE NEW 409 SMALL'; two = result; spaces = spaces two
  call delay 120
  'START IN' two 'COARSE' writer letter; a = result; started = started a
  call delay 250
  'KEY 5000'; 'KEY 5000'                /* below the first line */
  'TYPE This is the medium resolution of 1985.'
  call delay 100
  call say_ 'A program for the ST', 'The same again, only larger:'
  'WORKSPACE SIZE' two
  'MOUSE' SW%2 SH%2 300                /* away from the menus */
  call delay 60
  'TYPE  It is still 640 x 200.'
  call delay 150
  address 'EDWORD.1' 'QUIT FORCE'
  call delay 60
  'WORKSPACE CLOSE' two
  spaces = ''; started = ''
  'WORKSPACE' home; away = 0; 'CAPTION'
  call delay 60
  call say_ 'A program for the ST', 'And this is the very same program with its', 'glasses on: every pixel that the Mac has.'
  a = start(writer, letter, 12)
  call place a, SW * .08, SH * .1, SW * .7, SH * .7
  'KEY 5000'; 'KEY 5000'
  'TYPE The same program, in 32 bits and with fine text.'
  call delay 250
  address 'EDWORD.1' 'QUIT FORCE'
  return

HIRES_:                                 /* the same page: 640 x 400 in a window and large, then the Mac's pixels */
  writer = 'C:\APPS\EDWORD\EDWORD.PRG'; page = 'C:\TOUR\WELCOME.RTF'
  if ~exists(writer) | ~exists(page) then return
  call say_ 'High resolution', '640 x 400, in black and white. In 1985', 'one needed a second monitor for this.'
  'WORKSPACE NEW 152 SMALL'; two = result; spaces = spaces two
  call delay 120
  'START IN' two 'COARSE' writer page; a = result; started = started a
  call delay 350
  call say_ 'High resolution', 'It fills the whole screen, too.'
  call delay 100
  'WORKSPACE SIZE' two
  'MOUSE' SW%2 SH%2 300
  call delay 100
  call say_ 'High resolution', 'Every pixel is as large as a biscuit.', 'We loved it.'
  call delay 250
  address 'EDWORD.1' 'QUIT FORCE'
  call delay 60
  'WORKSPACE CLOSE' two
  spaces = ''; started = ''
  'WORKSPACE' home; away = 0; 'CAPTION'
  call delay 60
  call say_ 'High resolution', 'On the Mac''s screen, not upscaled:', 'letters made of square pixels.'
  'START COARSE' writer page; a = result; started = started a
  call delay 200
  call place a, SW * .04, SH * .06, SW * .8, SH * .72
  call delay 300
  address 'EDWORD.1' 'QUIT FORCE'
  call delay 60
  started = ''
  call say_ 'High resolution', 'And upscaled to Retina. The program', 'has no idea. Please do not tell it.'
  a = start(writer, page, 12)
  call place a, SW * .04, SH * .06, SW * .8, SH * .72
  call delay 400
  address 'EDWORD.1' 'QUIT FORCE'
  return

DOCK_:                                  /* the dock: all workspaces in a panel, and over an ST's screen */
  call dock_icon 3
  if h_ = 0 then return
  a = start('C:\DEMOS\TEAPOT.APP'); call place a, SW * .05, SH * .1, SW * .34, SH * .4
  'WORKSPACE NEW'; two = result; spaces = spaces two
  call delay 60
  b = start('C:\DEMOS\PLASMA.APP'); call place b, SW * .2, SH * .2, SW * .5, SH * .5
  'WORKSPACE' home
  call delay 60
  'WORKSPACE NEW 402'; three = result; spaces = spaces three      /* (it lies on the one that it is opened from) */
  call delay 100
  'WORKSPACE' home
  call walk .3, 1
  call delay 100
  call say_ 'The dock', 'All workspaces, in a box, and alive.', 'I like small boxes. Staples come in them.'
  call dock_icon 3
  if h_ > 0 then call click_ dx_, dy_
  call delay 450
  'MOUSE' SW%3 trunc(SH * .8) 700; 'TAP'        /* beside it: it goes back */
  call delay 60
  call say_ 'The dock', 'Even on the ST''s own screen it comes', 'when it is called. So do I.'
  'WORKSPACE' three
  call delay 200
  'DOCK'
  call delay 120
  call dock_icon 2
  if h_ > 0 then call click_ dx_, dy_
  call delay 120
  call dock_icon 1
  if h_ > 0 then call click_ dx_, dy_
  call say_ 'The dock', '16 colours below, 16 million above.', 'Nobody told the ST.'
  call delay 400
  do t = 1 to 2
    call find_program word('PULSE GPUPULSE', t)
    if o_ > 0 then 'QUIT' o_
  end
  call delay 60
  'WORKSPACE' home
  call walk .78, 1
  return

dock_icon:                              /* the n-th from below in the dock: dx_ dy_; h_ = 0: there is none */
  parse arg nth_
  call find_program 'LAUNCH'
  own_ = o_; h_ = 0
  'WINDOWS'; wl_ = result
  do while wl_ <> ''
    parse var wl_ one_ (nl) wl_
    parse var one_ hh_ oo_ wx wy ww wh .
    if oo_ = own_ & ww < 130 & wh > 130 then h_ = hh_
    if h_ > 0 then leave
  end
  if h_ = 0 then return
  cell_ = 68                            /* as dock.c: icons of 48, 40 or 32, and their names */
  if (wh - 25) // cell_ <> 0 then cell_ = 60
  if (wh - 25) // cell_ <> 0 then cell_ = 52
  dx_ = wx + ww % 2; dy_ = wy + wh - 9 - trunc((nth_ - .6) * cell_)
  return

EXPOSE_:
  call say_ 'All windows', 'Have you lost a window?', 'I can see all of them from here.'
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
  call say_ 'Programs made with SpIDE', 'An office! Sheets, a calendar, addresses.', 'I feel at home.'
  list = 'FSHEET\SPIDE\FSHEET.PRG FCAL\SPIDE\FCAL.PRG FDRAW\SPIDE\FDRAW.PRG FSOUND\SPIDE\FSOUND.PRG FCONTACT\SPIDE\FCONTACT.PRG'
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
    call say_ 'Programs made with SpIDE', 'All of them change their clothes at once:', part('Haiku|Aqua|Amiga 3|RISC OS|', t)'.'
    call delay 150
  end
  'SETTING THEME' old.1
  return

PC_:
  if ~exists('C:\APPS\DOZE\C.IMG') then return
  call say_ 'A PC', 'This is a PC, inside an Atari, inside a Mac.', 'It looks rather cosy in there.'
  a = start('C:\APPS\DOZE\DOZE.PRG',, 15)
  call place a, SW * .1, SH * .08
  call delay 400
  'TYPE gem'; 'KEY 1C0D'
  call say_ 'A PC', 'And that is GEM, on DOS, in GEM.', 'It is stationery all the way down.'
  call delay 500
  return

SOUND_:
  call say_ 'Sound', 'Bach, through the MIDI port.', 'He would have wanted a stapler.'
  m = start('C:\APPS\MIXER\MIXER.APP'); call place m, SW * .55, SH * .15
  a = start('C:\APPS\MIDI\MIDIPLAY.APP', 'C:\APPS\MIDI\PRELUDE.MID'); call place a, SW * .1, SH * .15
  call delay 700
  return

GAMES_:                                 /* disks of the user's own: C:\TOUR\GAME1.ST to GAME4.ST, and what SPECS has */
  disks = 0
  do t = 1 to 4
    if exists('C:\TOUR\GAME't'.ST') then disks = t
  end
  specs = 'C:\APPS\SPECS\'
  if ~exists(specs'48.ROM') then specs = ''
  if disks = 0 & specs = '' then return
  call say_ 'Games', 'Games. Purely for compatibility testing,', 'you understand.'
  do t = 1 to disks                     /* they need their time: disks are slow, also when they are not there */
    a.t = start('C:\APPS\ATARI\ATARI.PRG', 'C:\TOUR\GAME't'.ST')
    call place a.t, SW * (.02 + .4 * ((t - 1) // 2)), SH * (.06 + .4 * ((t - 1) % 2))
  end
  waited = time('E')
  if specs <> '' & exists(specs'MANIC.TAP') then do
    call delay 100
    z = start(specs'SPECS.PRG', specs'MANIC.TAP'); call place z, SW * .33, SH * .24
    call say_ 'Games', 'A Spectrum, on an ST, on a Mac. Half of us', 'wrote our first program on one of these.'
    call delay 420
    call say_ 'Games', 'Let me play. How hard can it be', 'without any fingers?'
    'HOLD 1C 300'                       /* the keys themselves: P goes right, O left, Space jumps */
    call delay 130
    keys = '19 1100/19 250 39/19 700/19 250 39/19 900/18 600/19 1600 39/19 1200'
    do while keys <> ''
      parse var keys k '/' keys
      'HOLD' k
    end
    call delay 100
    call say_ 'Games', 'We shall not mention the score.'
    call delay 200
    'QUIT' z
    call delay 40
  end
  if disks > 0 then do
    call top a.1
    if disks = 1 then call say_ 'Games', 'And an ST of its own, with everything that', 'games did to the poor hardware. It plays alone.'
    else call say_ 'Games', 'And' word('one two three four', disks) 'STs, with everything that games did', 'to the poor hardware. They play alone.'
    do while time('E') - waited < 75; call delay 50; end
  end
  return

WATER_:
  call say_ 'Hide and show', 'Hide all, and they sink. Show all,', 'and up they come. I do not swim.'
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

BUILD_:                                 /* SpIDE opens, builds and starts Marshal, which is a real program */
  tool = 'C:\APPS\SPIDE\SPIDE.PRG'
  if exists('C:\APPS\SPIDE\SPIDEMAC.PRG') then tool = 'C:\APPS\SPIDE\SPIDEMAC.PRG'
  yard = 'C:\APPS\MARSHAL\SRC\MARSHAL'
  if ~exists(tool) | ~exists(yard'.PRJ') then return
  call say_ 'SpIDE', 'This is SpIDE. It makes programs, and it', 'is a program. Do not think about it.'
  ide = start(tool)
  do 60 until show('P', 'SPIDE.1'); call delay 10; end
  if ~show('P', 'SPIDE.1') then return
  address 'SPIDE.1' 'OPEN' yard'.PRJ'
  call delay 60
  address 'SPIDE.1' 'OPEN C:\APPS\MARSHAL\SRC\MAIN.FRM'
  call say_ 'SpIDE', 'A window with a yard, a table and buttons,', 'put there with the mouse.'
  call delay 350
  address 'SPIDE.1' 'OPEN' yard'.C'
  call say_ 'SpIDE', 'And this is what makes it go.', 'Here is one I prepared earlier.'
  do t = 120 to 420 by 60
    address 'SPIDE.1' 'GOTO' t
    call delay 35
  end
  address 'SPIDE.1' 'BUILD NOWAIT'
  t0 = time('E'); what_ = 'COMPILING'
  do while pos('ING', what_) > 0
    address 'SPIDE.1' 'STATUS'; what_ = result
    call say_ 'SpIDE', word('Compiling Assembling Built', wordpos(what_, 'COMPILING ASSEMBLING DONE') + (wordpos(what_, 'COMPILING ASSEMBLING DONE') = 0))'...', trunc(time('E') - t0) 'seconds. No paper jams so far.'
    call delay 50
    if time('E') - t0 > 90 then leave
  end
  if what_ <> 'DONE' then do
    call say_ 'SpIDE', 'It did not build.', 'I blame the paper.'
    call delay 200
    return
  end
  call say_ 'SpIDE', 'Built, with a compiler and an assembler', 'that run here, too. And start!'
  call delay 120
  address 'SPIDE.1' 'RUN'
  call delay 200
  call find_ 'Marshal'
  if h_ = 0 then return
  m = o_; started = started m
  'QUIT' ide; call delay 60             /* tidy: SpIDE has done its work */
  'WORKSPACE NEW'; two = result; spaces = spaces two; call delay 100; 'WORKSPACE' home
  a = start('C:\DEMOS\TEAPOT.APP'); call place a, SW * .02, SH * .6, SW * .28, SH * .34
  b = start('C:\DEMOS\PLASMA.APP'); call place b, SW * .33, SH * .66, SW * .22, SH * .28
  call place m, SW * .06, SH * .04
  call top m
  call say_ 'Marshal', 'Marshal, for people with too many workspaces.', 'All of them at a glance, small enough to staple.'
  call delay 350
  call say_ 'Marshal', 'Take the teapot, and put it', 'in the other workspace. Mind the lid.'
  call shunt a, two
  call delay 250
  call say_ 'Marshal', 'It did not even stop turning.', 'And back again, because I miss it.'
  'IN' two 'WINDOWS'
  call delay 200
  'APP' a 'GOTO' home
  call delay 200
  call say_ 'Marshal', 'It gives a whole workspace another nice level,', 'or another theme, or a rest.'
  call delay 300
  return

find_:                                  /* a window by its title: sets h_ and o_, its program */
  parse arg name_
  h_ = 0; o_ = 0
  do 40 until h_ > 0
    'WINDOWS'; wl_ = result
    do while wl_ <> ''
      parse var wl_ one_ (nl) wl_
      if pos(name_, one_) > 0 then do; parse var one_ h_ o_ wx wy ww wh .; leave; end
    end
    if h_ = 0 then call delay 10
  end
  return

shunt:                                  /* in Marshal's yard: the window of a program over to another workspace */
  parse arg who_, where_
  call find_ 'Marshal'
  /* two pictures in the yard, above each other: see lay_out() in MARSHAL.C */
  yx = wx + 9; yy = wy + wh - 440 + 8; yw = ww - 280 - 18; yh = 392
  call window who_                      /* where it is, and so where it is in the first picture */
  mx = wx + ww % 3; my = wy + wh * .8   /* its lower part: Marshal's own window is above it */
  best = 0
  do cols = 1 to 2
    rows = 3 - cols
    sc = min(((yw - 14) % cols - 14) / SW, ((yh - 14) % rows - 34) / SH)
    if sc > best then do; best = sc; bc = cols; end
  end
  br = 3 - bc
  cw = (yw - 14) % bc; ch = (yh - 14) % br
  x1 = yx + 7 + (cw - SW * best) % 2; y1 = yy + 7 + (ch - 20 - SH * best) % 2
  x2 = x1; y2 = y1
  if bc = 2 then x2 = x1 + cw; else y2 = y1 + ch
  'MOUSE' trunc(x1 + mx * best) trunc(y1 + my * best) 700
  'BUTTON DOWN'; call delay 10
  'MOUSE' trunc((x1 + x2) / 2 + mx * best) trunc((y1 + y2) / 2 + my * best * .8) 700
  'MOUSE' trunc(x2 + SW * best * .5) trunc(y2 + SH * best * .5) 700
  call delay 20
  'BUTTON UP'
  return

STAPLEY_:                               /* he makes a program.  One window, one button */
  tool = 'C:\APPS\SPIDE\SPIDE.PRG'
  if exists('C:\APPS\SPIDE\SPIDEMAC.PRG') then tool = 'C:\APPS\SPIDE\SPIDEMAC.PRG'
  if ~guide then return
  if ~exists(tool) then do; call boom; return; end
  call say_ 'Staple-y', 'I have learned a lot today. I should like', 'to make a program, too. All by myself.'
  call delay 300
  ide = start(tool)
  do 60 until show('P', 'SPIDE.1'); call delay 10; end
  address 'SPIDE.1'
  /* (TOUR.PRG has put away what he made the last time) */
  'MENU New project'; call delay 60
  'SET name BUTTON'; call delay 60
  'CLICK OK'
  'SET file.name C:\TOUR\BUTTON.PRJ'; call delay 60
  'CLICK file.ok'; call delay 60
  'FORMS'
  if result <> '' then do; 'KEY Return'; call delay 40; end       /* it is there from the last time */
  address 'AES.1'
  call find_ 'MAIN.FRM'
  if h_ = 0 then do; call boom; return; end
  call say_ 'Staple-y', 'One window. One button.', 'A classic.'
  fx = wx; fy = wy
  call click_ fx + 30, fy + 52          /* "Button" in the list of tools, then in the form */
  call click_ fx + 200, fy + 96
  address 'SPIDE.1'
  'KEY Return'; call delay 60           /* its properties */
  'SET text Press me'; call delay 40
  'SET w 96'; 'SET h 32'; call delay 60
  'CLICK OK'
  address 'AES.1'
  call say_ 'Staple-y', '"Press me". That is what I would want', 'to read on a button.'
  call delay 250
  'MOUSE' fx + 220 fy + 104 400
  'BUTTON DOWN'; 'BUTTON UP'; 'BUTTON DOWN'; 'BUTTON UP'    /* a double click: its routine */
  call delay 80
  call say_ 'Staple-y', 'Now it needs to do something.', 'I found this line in my own manual.'
  address 'SPIDE.1'
  call type_ 'strex_ask("STAPLEY", "DETONATE", &answer);'
  'GOTO 1'; 'KEY Return'; 'GOTO 1'
  call type_ '#include <strex.h>'
  'KEY Return'
  call type_ 'static char *answer;'
  address 'AES.1'
  call say_ 'Staple-y', 'I do not know what "detonate" means,', 'but it sounds helpful.'
  call delay 200
  address 'SPIDE.1' 'BUILD'
  built = rc
  if built = 0 then address 'SPIDE.1' 'RUN'
  if built <> 0 then do; call boom; return; end
  call delay 150
  call find_ 'BUTTON'
  call say_ 'Staple-y', 'My first program! Look at it. It is beautiful.', 'Somebody press it.'
  call delay 350
  call find_program 'BUTTON'
  if h_ > 0 then do
    started = started o_
    call click_ wx + 145, wy + wh - 192 + 64
  end
  gone = 1
  call delay 520
  if show('P', 'STAPLEY.1') then address 'STAPLEY.1' 'DETONATE'
  call delay 300
  return

boom:
  call say_ 'Staple-y', 'And that button there?', 'What does "Detonate" mean?'
  call delay 250
  address 'STAPLEY.1' 'DETONATE'
  gone = 1
  call delay 800
  return

find_program:                           /* the window of a program with that name in the list of APPS */
  parse arg name_
  h_ = 0; o_ = 0
  'APPS'; al_ = result
  do while al_ <> ''
    parse var al_ one_ (nl) al_
    if word(one_, words(one_)) = name_ then do; o_ = word(one_, 1); h_ = window(o_); end
  end
  return

click_:
  parse arg cx_, cy_
  'MOUSE' trunc(cx_) trunc(cy_) 600
  'BUTTON DOWN'; call delay 5; 'BUTTON UP'
  call delay 30
  return

type_:                                  /* as if somebody typed it */
  parse arg t_
  do k_ = 1 to length(t_)
    'TYPE' substr(t_, k_, 1)
    call delay 3
  end
  return

