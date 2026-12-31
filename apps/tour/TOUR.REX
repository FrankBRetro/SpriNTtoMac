/* TOUR.REX - shows what SpriNTtoMac can do, by itself.  TOUR.PRG starts it.
 *
 *   TOUR [chapter ...]      only these: WINDOWS THEMES LOOKS GLASS SHELLS JOBS DEMOS CPUS
 *                           LOAD SPACES SMALL WORD HIRES DOCK EXPOSE LOUPE APPS PC SOUND GAMES
 *                           AMIGA WATER BUILD STAPLEY
 *   TOUR -chapter ...       all but these
 *
 * GAMES and AMIGA need files that are not part of SpriNTtoMac, and are left out without them:
 * C:\TOUR\GAME1.ST to GAME4.ST, SPECS's 48.ROM and MANIC.TAP, A-UAE's KICK\KICK13.ROM and DISKS\LOTUS.ADF.
 * C:\TOUR\TUNE.MOD is played instead of DREAMCND.XM.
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
all = 'WINDOWS THEMES LOOKS GLASS SHELLS JOBS DEMOS CPUS LOAD SPACES SMALL WORD HIRES DOCK EXPOSE LOUPE APPS PC SOUND GAMES AMIGA WATER BUILD STAPLEY'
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
do i = 1 to 6                           /* what the user has set */
  name = word('THEME WINDOWS MENUS DIALOGS LAYERS BACKDROP', i)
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

hush_:                                  /* nothing to read any more */
  if guide & ~away then address 'STAPLEY.1' 'HUSH'
  else 'CAPTION'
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
  do i = 1 to 6
    'SETTING' word('THEME WINDOWS MENUS DIALOGS LAYERS BACKDROP', i) old.i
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
  call say_ 'Windows', 'I can wave one about, and nobody minds.', 'In 1985 this would have been a white smear.'
  call drag c, SW%5 (-SH%6) 900 (-SW%4) (-SH%12) 900 SW%6 SH%8 900
  call drag b, (-SW%5) SH%7 800 SW%4 (-SH%7) 800
  call delay 100
  return

THEMES_:                                /* the control panel, and a real program beside it, with its dialogs */
  call say_ 'Themes', 'It can dress up as nine other systems,', 'with love, to the ones that we grew up with.'
  /* copies: the user may have chosen a look for these programs that stays the same, one folder up */
  bench = own_copy(app('FBENCH FBNCH030')); writer = own_copy(app('EDWORD EDWRD030'))
  a = 0; b = 0
  if bench = '' then do; a = start('C:\DEMOS\SHAPES.APP'); call place a, SW * .08, SH * .18; end
  else do
    a = start(bench); call place a, SW * .03, SH * .06, min(660, SW * .5), SH * .5
  end
  if writer <> '' then do; b = start(writer, letter()); call delay 120; call place b, SW * .16, SH * .28, SW * .46, SH * .5; end
  'MENU 3 "Control Panel"'
  call delay 60
  call find_ 'CONTROL PANEL'
  if h_ > 0 then 'WINDOW' h_ 'MOVE' trunc(SW * .64) trunc(SH * .06)
  names = 'GEM|Haiku|Windows 95|Amiga 1.3|Amiga 3|Classic Mac|Platinum|Aqua|NeXTSTEP|RISC OS|'
  do t = 1 to 9
    call say_ 'Themes', part(names, t + 1)'.', part('Quick, friendly, and still a joy to use.|The Start button. Everybody found it.|Real multitasking, in 1985. Hats off!|As elegant as a desktop has ever been.|It taught all of us to point and click.|Every pixel just where it should be.|It made everybody want to touch the screen.|So far ahead that it is still with us.|Beautiful letters, years before the rest.|', t)
    'SETTING THEME' t
    who = a; m_ = '"Options" "Machine description..."'
    if t // 2 = 0 then do; who = b; m_ = '"Tools" "Preferences..."'; end
    if who = 0 | (who = a & bench = '') then do; call delay 170; iterate; end
    call top who
    call delay 60
    'APP' who; call delay 8
    call dialog who, m_
    call delay 40
  end
  'SETTING THEME' old.1
  call find_ 'CONTROL PANEL'
  if h_ > 0 then 'WINDOW' h_ 'CLOSE'
  if b > 0 then address 'EDWORD.1' 'QUIT FORCE'
  return

dialog:                                 /* opens one from the menu, lets one look, and leaves it again */
  parse arg who_, entry_
  before = window(who_)
  'MENU' entry_
  if rc <> 0 then return
  call delay 130
  if window(who_) = before then return
  'KEY 011B'                            /* Esc */
  call delay 25
  if window(who_) <> before then 'WINDOW' window(who_) 'CLOSE'
  call delay 10
  return

app: procedure                          /* one of the programs made with SpIDE: 'DIR NAME030'; '' = there is none */
  parse arg dir name
  p_ = 'C:\APPS\'dir'\SPIDE\'
  if exists(p_ || name'.PRG') then return p_ || name'.PRG'
  if exists(p_ || dir'.PRG') then return p_ || dir'.PRG'
  p_ = 'C:\APPS\'dir'\'
  if exists(p_ || name'.PRG') then return p_ || name'.PRG'
  if exists(p_ || dir'.PRG') then return p_ || dir'.PRG'
  return ''

letter: procedure
  if exists('C:\TOUR\LETTER.RTF') then return 'C:\TOUR\LETTER.RTF'
  return ''

own_copy: procedure                     /* a copy in a folder of the tour has a book of its own beside it: */
  parse arg from, as                    /* the user's diary, addresses and accounts are not for a show */
  if from = '' then return ''
  if ~exists(from) then return ''
  if as = '' then as = substr(from, lastpos('\', from) + 1)
  to = 'C:\TOUR\OFFICE\'as
  if exists(to) & right(to, 4) <> '.PRG' then return to       /* programs: always the newest */
  if ~exists('C:\TOUR\OFFICE') then call makedir 'C:\TOUR\OFFICE'
  if open('i', from, 'R') = 0 then return ''
  if open('o', to, 'W') = 0 then do; call close 'i'; return ''; end
  do until eof('i'); call writech 'o', readch('i', 30000); end
  call close 'i'; call close 'o'
  return to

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
  call hush_
  'WORKSPACE NEW'; two = result; spaces = spaces two
  call delay 60
  call along two
  'LOOK 3'
  'PICTURE Live: Northern lights'
  b = start('C:\DEMOS\TEAPOT.APP'); call place b, SW * .2, SH * .3, SW * .45, SH * .45
  call say_ 'A theme for each workspace', 'Next door it is an Amiga, and the sky behind', 'it is alive. That suits it.'
  call delay 220
  call hush_
  'MOUSE' trunc(SW * .55) 8 600           /* held on the bar: both of them, and let go on the first one */
  'BUTTON DOWN'
  call delay 130
  'MOUSE' trunc(SW * .55) trunc(SH * .6) 1200
  call delay 200
  'MOUSE' trunc(SW * .55) trunc(SH * .93) 900
  call delay 100
  'BUTTON UP'
  call delay 120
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

SHELLS_:                                /* each does its jobs as its own system did, and only with its own commands */
  call say_ 'MShell', 'MShell speaks five languages,', 'and is polite in every one of them.'
  call mshell
  call place id, SW * .1, SH * .12, max(700, SW * .56), SH * .62
  handle = window(id); 'WINDOW' handle 'GLASS 85'
  call sh 'ls -l /c/apps/mshell'
  call delay 80

  call say_ 'MShell: the Amiga''s shell', 'The Amiga''s shell. Elegant,', 'and multitasking since 1985.'
  call shell_ 'ASH', 'WB13'
  amiga = tab
  call sh 'dir c:'
  call delay 80
  call say_ 'MShell: the Amiga''s shell', 'Run starts it, Status finds it, Break ends it.', 'And the window was free all the time.'
  call sh 'Run Wait 120'                /* long enough for any Mac */
  call delay 60
  n_ = spawned_('[CLI ', ']')
  call sh 'Status'
  call delay 120
  if n_ <> '' then do
    call sh 'ChangeTaskPri 5 process' n_
    call delay 60
    call sh 'Break' n_ 'all'
    call delay 120
  end

  call say_ 'MShell: VMS', 'VMS. Rock solid. Some have been', 'up for years.'
  call shell_ 'VSH', 'VMS'
  call sh 'spawn/nowait wait 00:02:00'
  call delay 60
  n_ = spawned_('process 0', ' ')
  call sh 'show system'
  call delay 120
  call say_ 'MShell: VMS', 'Spawn sends somebody out to wait.', 'Stop calls him back. He was good at it.'
  if n_ <> '' then call sh 'stop/identification='n_
  call delay 120

  call say_ 'MShell: CP/M', 'CP/M. A whole office in 64 KB.', 'One thing at a time, and that well.'
  call shell_ 'CPM', 'PHOSPHOR'
  call sh 'stat'
  call delay 60
  call sh 'pip b:copy.sub=a:profile.sub'
  call delay 50
  call sh 'dir b:'
  call delay 60
  call sh 'era b:copy.sub'
  call delay 80

  call say_ 'MShell: DOS', 'DOS. A generation knows it by heart.'
  call shell_ 'DOS', 'OCEAN'
  call sh 'dir /w c:\apps'
  call delay 90
  if exists('C:\APPS\DOZE\C.IMG') then do
    call say_ 'MShell: DOS', 'Somewhere on this disk there is a stapler.', 'DOS looks for it, and we wait...'
    call sh 'cd \apps\doze'
    call sh 'find /c "stapler" c.img c.img c.img c.img c.img c.img c.img c.img c.img c.img c.img c.img'
    call delay 100
    call say_ 'MShell', '...but nobody else has to. Next door', 'the Amiga can see what DOS is doing.'
    address 'MSHELL.1' 'SELECT' amiga
    tab = amiga
    'WINDOW' handle 'GLASS 93'
    call delay 40
    call sh 'Status COM find'
    call delay 100
    n_ = number_()
    if n_ > 0 then call sh 'Break' n_ 'all'
    call delay 120
    call say_ 'MShell', 'And can lend a hand. Thirty years', 'too late, but it is the thought that counts.'
    call delay 150
  end
  return

shell_:                                 /* a tab with that shell, in its colours */
  parse arg kind_, look_
  address 'MSHELL.1' 'NEWTAB WINDOW 1 SHELL' kind_
  tab = result
  address 'MSHELL.1' 'PRESET' tab look_
  see_ = 85; if kind_ = 'ASH' then see_ = 93     /* that one shall be blue */
  'WINDOW' handle 'GLASS' see_
  call delay 60
  return

spawned_:                               /* the number that the shell gave the last one: after this, before that */
  parse arg after_, to_
  address 'MSHELL.1' 'GETTEXT' tab 'LINES 40'
  tx_ = result; k_ = lastpos(after_, tx_)
  if k_ = 0 then return ''
  parse value substr(tx_, k_ + length(after_), 12) with n_ (to_) .
  return strip(n_)

number_:                                /* the last line that is only a number */
  address 'MSHELL.1' 'GETTEXT' tab 'LINES 6'
  tx_ = result; n_ = 0
  do while tx_ <> ''
    parse var tx_ l_ (nl) tx_
    if datatype(strip(l_), 'W') then n_ = strip(l_)
  end
  return n_

much:                                   /* enough for gzip to be busy with: $big, and it is short to type */
  big = '/c/apps/doze/c.img'
  if ~exists('C:\APPS\DOZE\C.IMG') then big = copies('/c/apps/edword/spide/*.prg /c/apps/edword/*.prg /c/apps/fview/*.prg ', 3)
  address 'MSHELL.1' 'SEND' tab '"big=''"'
  address 'MSHELL.1' 'SEND' tab '"'big'"'
  address 'MSHELL.1' 'SEND' tab '"''; clear"'
  address 'MSHELL.1' 'SENDKEY' tab 'RETURN'
  call delay 20
  big = '$big'
  return

JOBS_:
  call say_ 'Jobs', 'Control-Z stops a program where it stands,', 'and bg lets it go on behind your back.'
  call mshell
  call place id, SW * .15, SH * .16, SW * .6, SH * .6
  call much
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
  step_ = max(25 * 8 % max(n, 8), 6)     /* many of them: faster, or it takes all day */
  do t = n to 2 by -1
    call pulse_button t
    call delay step_
  end
  call delay 120
  call say_ 'Processors', 'Somebody has complained.', 'All back to work!'
  do t = 2 to n
    call pulse_button t
    call delay step_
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
  col = n; if n > 16 then col = (n + 1) % 2                     /* two columns with more than 16 */
  rows = col * 22
  y0 = 8; if rows < 84 then y0 = 8 + (84 - rows) % 2
  inner = max(rows - 5, 84) + 16        /* its work area is at the bottom of the window */
  x = wx + 112 + ((arg(1) - 1) % col) * 194
  y = wy + wh - inner + y0 + ((arg(1) - 1) // col) * 22 + 8
  'MOUSE' x y 200
  'BUTTON DOWN'; call delay 5; 'BUTTON UP'
  return

LOAD_:
  call say_ 'Load', 'I shall now start far too many programs.', 'For science.'
  a = start('C:\DEMOS\TEAPOT.APP'); call place a, SW * .62, SH * .08, SW * .34, SH * .42
  p = start('C:\PULSE.APP')
  call mshell
  call place id, SW * .03, SH * .1, SW * .57, SH * .5
  call much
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
  call say_ 'Workspaces', 'Each has a picture of its own. Hold the button', 'down on the corner, and all come like cards.'
  'MOUSE' SW-10 8 600
  'BUTTON DOWN'
  call delay 130
  'MOUSE' SW%2 trunc(SH * .7) 900
  call delay 100
  'MOUSE' SW%2 trunc(SH * .93) 900           /* the first workspace, at the lower edge */
  call delay 100
  'BUTTON UP'
  call delay 120
  call along home
  'MOUSE' SW%2 SH%2 300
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
  /* 640 x 480 with 32 bits: a small screen, but its letters have all the pixels of the display */
  call say_ 'A program for the ST', 'Now a small screen once more, but this time', 'with smooth letters. Nobody told EdWord.'
  call delay 150
  'WORKSPACE NEW 2069'; two = result
  if rc = 0 then do
    spaces = two; away = 1
    call delay 120
    page = 'C:\TOUR\WELCOME.RTF'; if ~exists(page) then page = letter
    'START IN' two writer page; a = result; started = started a
    call delay 250
    handle = window(a)
    if handle > 0 then 'WINDOW' handle 'SIZE 548 452'       /* beside the dock */
    call say_ 'A program for the ST', 'The same file on the disk, not compiled again.', 'Only the letters are drawn by the Mac.'
    call delay 400
    address 'EDWORD.1' 'QUIT FORCE'
    call delay 60
    'WORKSPACE CLOSE' two
    spaces = ''; started = ''
    'WORKSPACE' home; away = 0; 'CAPTION'
    call delay 60
  end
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

DOCK_:                                  /* the dock: all workspaces in a panel, and over an ST's screen.
                                         * From below: Dasher, GPU Pulse, Pulse, Workspaces */
  call dock_icon 4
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
  call dock_icon 4
  if h_ > 0 then call click_ dx_, dy_
  call delay 450
  'MOUSE' SW%3 trunc(SH * .8) 700; 'TAP'        /* beside it: it goes back */
  call delay 60
  call say_ 'The dock', 'Even on the ST''s own screen it comes', 'when it is called. So do I.'
  'WORKSPACE' three
  call delay 200
  'DOCK'
  call delay 120
  call dock_icon 3
  if h_ > 0 then call click_ dx_, dy_
  call delay 120
  call dock_icon 2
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

LOUPE_:                                 /* a magnifying glass, all that it can do, and a second one above it */
  if ~exists('C:\DEMOS\LOUPE.APP') then return
  call say_ 'The magnifier', 'My maker asked for this one. His eyes are', 'vintage, he says. I say: well preserved.'
  a = 0
  if exists('C:\TOUR\WELCOME.RTF') & app('EDWORD EDWRD030') <> '' then do
    a = start(app('EDWORD EDWRD030'), 'C:\TOUR\WELCOME.RTF')
    call delay 120
    call place a, SW * .05, SH * .06, SW * .5, SH * .78
  end
  b = start('C:\DEMOS\PLASMA.APP'); call place b, SW * .5, SH * .12, SW * .28, SH * .36
  g = start('C:\DEMOS\LOUPE.APP', '0 2')
  call delay 60
  call lens_ g, SW * .2, SH * .25, 900
  call lens_ g, SW * .42, SH * .25, 2200
  call delay 40
  call say_ 'The magnifier', 'It is not a picture: all below it goes on.', 'And it sees more than you ask for.'
  do t = 1 to 9                         /* a click: the next way of seeing */
    if t = 4 then call lens_ g, SW * .52, SH * .3, 900
    if t = 7 then call lens_ g, SW * .16, SH * .42, 1100
    call window g
    'MOUSE' wx + 98 wy + 98 200
    call delay 5
    'BUTTON DOWN'; call delay 5; 'BUTTON UP'
    call say_ 'The magnifier', part('Blocks, for those who miss them.|Soft. That is how my maker sees it.|Sharp. That is how his glasses see it.|Relief.|Only the edges. Very modern.|Negative. Nothing personal.|A television, as we had one.|A comic!|Water. I said that I do not swim.|', t)
    call lens_ g, wx + 98 + 60 * (1 - 2 * (t // 2)), wy + 98 + 24, 1500
    call delay 25
  end
  call window g
  'MOUSE' wx + 98 wy + 98 200; 'BUTTON DOWN'; call delay 5; 'BUTTON UP'
  call say_ 'The magnifier', 'Still too small? Then take two of them:', 'this one magnifies the magnifier.'
  h = start('C:\DEMOS\LOUPE.APP', '0 2')
  call delay 60
  call lens_ g, SW * .24, SH * .52, 700
  call lens_ h, SW * .24 + 120, SH * .52 + 70, 700
  call lens_ h, SW * .24 + 18, SH * .52 + 8, 2600
  call delay 200
  call lens_ h, SW * .24 - 60, SH * .52 + 40, 1800
  call delay 100
  if a > 0 then address 'EDWORD.1' 'QUIT FORCE'
  return

lens_:                                  /* the middle of that magnifier goes to x, y in so many ms */
  parse arg who_, x_, y_, ms_
  if window(who_) = 0 then return
  'MOUSE' wx + 98 wy + 98 300
  call delay 5
  'BUTTON DOWN'
  'MOUSE' trunc(x_) trunc(y_) ms_
  'BUTTON UP'
  call delay 10
  return

APPS_:                                  /* all of them, each with something to do */
  call say_ 'Programs made with SpIDE', 'And now an office! Letters, sheets, a diary,', 'addresses. I feel at home.'
  t_ = 'C:\TOUR\'
  list = '*EDWORD EDWRD030' letter()'/FSHEET FSHT030' t_'SHEET.CSV/*FCAL FCAL030/*FCONTACT FCON030/' ||,
         'FBENCH FBNCH030/FFRACT FFRAC030/FDRAW FDRAW030/FVIEW FVIEW030' t_'WELCOME.RTF/' ||,
         'TEXT TXT030' t_'LIST1.TXT/FDIFF FDIFF030' t_'LIST1.TXT' t_'LIST2.TXT/FSOUND FSND030' t_'CHIME.WAV/' ||,
         'DEBASE DEBAS030/BACKER BACKR030/FARCHIVE FAR030/FMIDI FMID030 C:\APPS\FMIDI\DEMO.MID/TASKMAN TASKM030/'
  n = 0; writer = 0
  call own_copy t_'DIARY.ICS', 'FCAL.ICS'
  call own_copy t_'PEOPLE.VCF', 'FCONTACT.VCF'
  do while list <> ''
    parse var list one '/' list
    parse var one dir name args
    own = left(dir, 1) = '*'; dir = strip(dir, 'L', '*')
    path = app(dir name)
    if path = '' then iterate
    if own then path = own_copy(path)
    if path = '' then iterate
    id = start(path, args)
    if id = 0 then iterate
    if dir = 'EDWORD' then call delay 100
    if dir = 'EDWORD' then writer = 1
    call place id, SW * (.01 + .115 * (n // 5)), SH * (.04 + .1 * (n // 5) + .06 * (n % 5))
    n = n + 1
    if n = 6 then call say_ 'Programs made with SpIDE', 'More of them? There is room.', 'And each one is a program for the ST.'
    if n = 12 then call say_ 'Programs made with SpIDE', 'I am running out of desk, not of memory.'
    call delay 15
  end
  call say_ 'Programs made with SpIDE', 'That makes' n'. Would you like to see', 'all of them at once? So would I.'
  call delay 80
  'EXPOSE ALL' trunc(SW * .5) trunc(SH * .5)
  call delay 80
  do t = 1 to 9
    call say_ 'Programs made with SpIDE', 'All of them change their clothes at once:', part('Haiku|Windows 95|Amiga 1.3|Amiga 3|Classic Mac|Platinum|Aqua|NeXTSTEP|RISC OS|', t)'.'
    'SETTING THEME' t
    call delay 120
  end
  'SETTING THEME' old.1
  'SETTING BACKDROP' old.6
  if writer then address 'EDWORD.1' 'QUIT FORCE'
  return

PC_:                                    /* PC GEM under DOS in Doze, and in it Fbench and EdWord for the PC */
  if ~exists('C:\APPS\DOZE\C.IMG') | ~exists('C:\APPS\DOZE\DOZE.PRG') then return
  call say_ 'A PC', 'This is a PC, inside an Atari, inside a Mac.', 'It looks rather cosy in there.'
  a = start('C:\APPS\DOZE\DOZE.PRG',, 15)
  call place a, SW * .1, SH * .08
  call delay 400
  call top a
  call type_ 'gem'; 'KEY 1C0D'
  call say_ 'A PC', 'And that is GEM, on DOS, in GEM.', 'It is stationery all the way down.'
  call delay 450
  /* its disk, whose folders come in the upper window; an icon is 80 wide */
  call pc_open 596, 106
  call delay 100
  call pc_open 222, 107                 /* FBENCH, the third */
  call delay 100
  call say_ 'A PC', 'Fbench is here, too, and measures how fast', 'a PC is that is not there.'
  call pc_open 64, 107
  call delay 400
  call pc_menu 90, 49                   /* Tests: Run all tests */
  call delay 700
  'KEY 011B'
  call delay 150
  call pc_menu 38, 161                  /* File: Quit */
  call delay 250
  call pc_menu 38, 126                  /* File: Close goes back to the disk */
  call delay 80
  call pc_open 64, 107                  /* EDWORD, the first */
  call delay 100
  call say_ 'A PC', 'And EdWord. Same program, same dictionary,', 'another processor, and it has not noticed.'
  call pc_open 64, 107
  call delay 600
  call type_ 'Hello from a PC. It has a word processor from an Atari.'
  call delay 300
  return

pc_open:                                /* an icon on the PC's desktop: click it, then File, Open */
  parse arg px_, py_
  call window a
  'MOUSE' wx + px_ wy + py_ 500
  call pc_press
  call pc_menu 38, 49
  return

pc_menu:                                /* where the title is, and how far down the entry */
  parse arg px_, py_
  call window a
  'MOUSE' wx + px_ wy + 30 400
  call delay 50
  'MOUSE' wx + px_ wy + py_ 250
  call pc_press
  return

pc_press:                               /* Doze looks at the button only now and then */
  call delay 35
  'BUTTON DOWN'; call delay 25; 'BUTTON UP'
  call delay 50
  return

SOUND_:                                 /* a module, then Bach, then both, and the mixer between them */
  tunes = 'C:\TOUR\TUNE.MOD C:\TOUR\DREAMCND.XM C:\APPS\FTRACKER\MUSIC\ENTERTNR.MOD'     /* one of the user's own; the others are in the public domain */
  player = 'C:\APPS\FMUSE\FMUS030.PRG'
  if ~exists(player) then player = 'C:\APPS\FMUSE\FMUSE.PRG'
  tune = ''
  do t = words(tunes) to 1 by -1
    if exists(word(tunes, t)) then tune = word(tunes, t)
  end
  mod = 0
  if tune <> '' & exists(player) then do
    if right(tune, 3) = '.XM' then call say_ 'Sound', 'FMUSE plays modules. Dream Candy, 24 voices,', 'by Drozerix, who gave it to everybody.'
    else if right(tune, 8) = 'TUNE.MOD' then call say_ 'Sound', 'FMUSE plays modules, the music of the', 'Amiga: small files, large trousers.'
    else call say_ 'Sound', 'FMUSE plays modules, the music of the', 'Amiga. This one is by Mr Joplin, of 1902.'
    mod = start(player, tune)
    call place mod, SW * .04, SH * .08
    call delay 100
    if ~picture_() then do
      'APP' mod; call delay 10
      'MENU "Window" "Visualiser"'
      call delay 40
    end
    'APP' mod; call delay 10
    'MENU "Options" "Fourier"'
    if picture_() then do
      'WINDOW' h_ 'SIZE' trunc(SW * .56) trunc(SH * .56); call delay 10
      'WINDOW' h_ 'MOVE' trunc(SW * .3) trunc(SH * .1)
    end
    call delay 200
    call say_ 'Sound', 'And this is what it looks like, after', 'Monsieur Fourier has sorted it.'
    call delay 450
    address 'FMUSE.1' 'PAUSE'
    call delay 40
  end
  call say_ 'Sound', 'Bach, through the MIDI port.', 'He would have wanted a stapler.'
  m = start('C:\APPS\MIXER\MIXER.APP'); call place m, SW * .03, SH * .34
  a = start('C:\APPS\MIDI\MIDIPLAY.APP', 'C:\APPS\MIDI\PRELUDE.MID'); call place a, SW * .3, SH * .55
  call delay 500
  if mod = 0 then do; call delay 200; return; end
  address 'FMUSE.1' 'PLAY'
  call say_ 'Sound', 'Both at once. That takes a mixer,', 'and somebody without any hands.'
  call delay 250
  call top m
  call slide_ 1, 256, 20
  call delay 200
  call slide_ 1, 20, 256
  call delay 100
  call slide_ 2, 256, 20
  call delay 200
  call slide_ 2, 20, 256
  call delay 100
  call say_ 'Sound', 'One goes, the other comes. I believe', 'that is called being a DJ.'
  call slide_ 0, 256, 60
  call delay 60
  call slide_ 0, 60, 256
  call delay 150
  return

picture_:                               /* FMUSE's visualiser is open: h_ */
  'WINDOWS'; wl_ = result; h_ = 0
  do while wl_ <> ''
    parse var wl_ one_ (nl) wl_
    if word(one_, 2) <> mod then iterate
    do k_ = 1 to 5
      if pos(word('Fourier Mountains Echoes Sparks Voices', k_), one_) > 0 then h_ = word(one_, 1)
    end
  end
  return h_ > 0

slide_:                                 /* a slider of the mixer, from there to there (0 to 256): see mixer.c */
  parse arg n_, v1_, v2_
  call window m
  y_ = wy + wh - 234 + n_ * 24 + 12
  if n_ > 0 then y_ = y_ + 8
  x_ = wx + 1 + 17 * 8 + 4
  'MOUSE' x_ + trunc(120 * v1_ / 256) y_ 400
  'BUTTON DOWN'
  'MOUSE' x_ + trunc(120 * v2_ / 256) y_ 1800
  'BUTTON UP'
  return

GAMES_:                                 /* disks of the user's own: C:\TOUR\GAME1.ST to GAME4.ST, and what SPECS has */
  disks = 0
  do t = 1 to 4
    if ~exists('C:\TOUR\GAME't'.ST') then leave
    disks = t
  end
  if ~exists('C:\APPS\ATARI\ATARI.PRG') then disks = 0
  specs = 'C:\APPS\SPECS\'
  if ~exists(specs'SPECS.PRG') | ~exists(specs'48.ROM') | ~exists(specs'MANIC.TAP') then specs = ''
  if disks = 0 & specs = '' then return /* as in what is given away: no games in it */
  call say_ 'Games', 'Games. Purely for compatibility testing,', 'you understand.'
  do t = 1 to disks                     /* they need their time: disks are slow, also when they are not there */
    a.t = start('C:\APPS\ATARI\ATARI.PRG', 'C:\TOUR\GAME't'.ST')
    call place a.t, SW * (.02 + .24 * (t - 1)), SH * (.05 + .16 * (t - 1))
  end
  waited = time('E')
  if specs <> '' then do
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
    if disks = 1 then call say_ 'Games', 'And an ST of its own, with everything that', 'games did to the poor hardware.'
    else call say_ 'Games', 'And' word('one two three four', disks) 'STs, with everything that games did', 'to the poor hardware.'
    do while time('E') - waited < 28; call delay 50; end
    do t = 1 to disks                   /* GAMEn.KEY: how it is played */
      if ~exists('C:\TOUR\GAME't'.KEY') then iterate
      call top a.t
      call delay 30
      call play 'C:\TOUR\GAME't'.KEY'
    end
    call delay 100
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

play: procedure expose guide away       /* lines: HOLD as for the AES, WAIT in 1/50 s, SAY line|line, HUSH */
  parse arg file
  if open('k', file, 'R') = 0 then return
  do until eof('k')
    parse value readln('k') with what_ rest_
    upper what_
    select
      when what_ = 'HOLD' then 'HOLD' rest_
      when what_ = 'WAIT' then call delay rest_
      when what_ = 'HUSH' then call hush_
      when what_ = 'SAY' then do
        parse var rest_ l1_ '|' l2_
        call say_ 'Games', l1_, l2_
      end
      otherwise nop
    end
  end
  call close 'k'
  return

AMIGA_:                                 /* A-UAE: LOTUS.UAE, with a disk of the user's own, or else DEMO.UAE */
  uae = 'C:\APPS\A-UAE\'
  if ~exists(uae'AMIGA.PRG') | ~exists(uae'KICK\KICK13.ROM') then return     /* the user's own, too */
  lotus = exists(uae'LOTUS.UAE') & exists(uae'DISKS\LOTUS.ADF')
  if lotus then demo = uae'LOTUS.UAE'
  else demo = uae'DEMO.UAE'
  if ~exists(demo) then return
  call say_ 'Amiga', 'Now something from our old friends', 'across the playground.'
  call delay 150
  a = start(uae'AMIGA.PRG', demo, 20)
  call find_ 'Amiga'                    /* the emulator is a program of its own */
  do 40 until h_ > 0; call delay 25; call find_ 'Amiga'; end
  if h_ = 0 then return
  t0 = time('E')
  if o_ <> a then started = started o_
  ax = max(4, trunc(SW * .78 - ww) % 2); ay = trunc(SH * .05)
  'WINDOW' h_ 'MOVE' ax ay
  call say_ 'Amiga', 'An Amiga 500, 7 MHz. It reads its disk', 'as it always did. There is time for tea.'
  call delay 350
  if lotus then do                      /* a click on the first picture, and the game goes on by itself */
    call hush_
    'MOUSE' ax + ww % 2 ay + wh % 2 300
    do t = 17 to 26 by 3
      do while time('E') - t0 < t; call delay 10; end
      'BUTTON DOWN'; call delay 10; 'BUTTON UP'
    end
  end
  call say_ 'Amiga', 'Copper, blitter, four voices, all of its chips,', 'in a window of an ST, in a window of a Mac.'
  call delay 400
  call hush_
  do while time('E') - t0 < 62; call delay 25; end      /* it speaks for itself */
  call say_ 'Amiga', 'Hats off. If we had been this friendly then,', 'the schoolyard would have been quieter.'
  call delay 450
  call hush_
  call delay 150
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

