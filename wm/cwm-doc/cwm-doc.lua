--lua
--needs cravgwm
-- cwm-doc - reference for cravgwm config, apps, templates and telemetry (run in text console: cwm-doc)
local V = CRAVGOS_VERSION or "0.10.0"
local P = {[[
CRAVGWM ]] .. V .. [[ - configuration reference (page 1/4)
Built-in defaults are used if /etc/cravgwm/rc.xml is missing. Templates: /etc/cravgwm/tpl/.
Configs: rc.xml  menu.xml  cravgcomp.xml  cravgbar.xml  cravgbg.xml  cravgrun.xml
         cravgterm.xml  cravgfm.xml  cravgedit.xml  cravgpaint.xml  cravgweb.xml  fetch.xml
Any XML file may use <include href="/etc/cravgwm/other.xml"/>. Max file size: 8192 bytes.
Start: boot with wmboot (pixel mode), then type: wm      Emergency exit: Ctrl+Alt+BackSpace
rc.xml:  <cravgwm>
 <desktops number="4"><name>web</name><name>code</name></desktops>
 <focus model="click|follow|none" raise="yes"/>   <placement policy="center|cascade|mouse"/>
 <autostart><run>cravgbg</run><run>cravgbar</run></autostart>   <menu file="/etc/cravgwm/menu.xml"/>
 <theme><title height="22" scale="1" align="left|center"/><border width="2"/><root color="#101820"/>
   <active title="#2a5caa" title2="#1b3f7a" text="#fff" border="#2a5caa"/><inactive .../>
   <buttons size="14" gap="4" close="#c33" max="#3a3" min="#ca3" text="#fff"/><menu bg= fg= sel= selfg= border= scale=/></theme>
Hotkeys: Super+Return/T term, Super+W web, Super+C conf, Super+E fm, Super+G edit, Super+P paint, Super+D/R run, Alt+Tab, Alt+F4
]], [[
CRAVGWM ]] .. V .. [[ - rc.xml bindings & templates (page 2/4)
 <keyboard><keybind key="A-Tab"><action name="NextWindow"/></keybind>
   <keybind key="W-Return"><action name="Execute"><command>cravgterm</command></action></keybind></keyboard>
 keys: modifiers S- C- A- W-(super) then a letter, digit, Tab Return Escape space BackSpace Delete Home End Prior Next Left Right Up Down F1..F10
 <mouse wheel="normal|inverted"><context name="Titlebar"><mousebind button="Left" action="Drag"><action name="Move"/></mousebind>
   <mousebind button="Left" action="DoubleClick"><action name="ToggleMaximize"/></mousebind></context> ...</mouse>
 contexts: Root Frame Client Titlebar Close Maximize Iconify Top Bottom Left Right TLCorner TRCorner BLCorner BRCorner
 actions: Execute(command) Exit Reconfigure ApplyTemplate(template,file) Close Raise Lower Focus Iconify Maximize Unmaximize
   ToggleMaximize Shade Unshade ToggleShade ToggleFullscreen ToggleDecorations ToggleAlwaysOnTop ToggleOmnipresent
   SendToDesktop(to) GoToDesktop(to=N|next|prev) NextWindow PreviousWindow MoveResizeTo(x,y,width,height) ShowMenu(menu) Move Resize
 menu.xml: built-in submenus: client-list-menu, client-menu, tpl-menu (lists /etc/cravgwm/tpl/*.xml and presets)
 Clipboard: Ctrl+A select all, Ctrl+C copy, Ctrl+X cut, Ctrl+V paste (shared with VirtualBox Host if enabled)
]], [[
CRAVGWM ]] .. V .. [[ - programs (page 3/4)    install: stas install cravgwm
cravgweb       GUI browser (HTTP/HTTPS/files/about:start), downloads (/downloads), .stp install, SaveImg.
cravgplay      Audio/Video Player (AC'97, SB16, PIT; PCM WAV and CVA1 clips like /home/intro.cva).
cravginst      Arch/Void-style GUI OS Installer (/dev/ata0, CravgFS v2, /etc/fstab, /mnt, stas profiles).
cravgtask      Task Manager & Freeze/Spike Tracer: Overview (FPS, loop ms, 50-frame graph, Lua/GFX/RAM/RAMFS).
cravgconf      Settings Center: inspect/edit all 12 /etc/cravgwm/*.xml files, Apply live, WM templates, wallpaper, fetch.
cravgedit      GUI text editor (.txt,.lua,.xml,.cfg,.log). Ctrl+S/O/N/A/C/X/V; saving XML configs reloads live.
cravgpaint     16-color 128x80 BMP Paint (Pen, Ers, Line, Rect, Fill, 1x/2x/3x, Open, Save, Wall).
cravgterm      Terminal: GUI apps (web conf fm edit paint run bg task/taskmgr/top), shell (perf), TTY Lua apps.
               Copy/Paste: Ctrl+Shift+C copy buffer, Ctrl+V paste, Ctrl+A select input, or [Copy]/[Paste]/[Conf] buttons.
cravgbg        Live wallpaper: cravgbg FILE.bmp | next | gradient C1 C2 | solid C | pattern grid C1 C2 | reload.
cravgbar       Panel: launchers (Term, Files, Edit, Paint, Web, Conf, Task), desktops, taskbar, exec, clock.
cravgrun       Launcher (drun, window, run modes). Tab switches mode, Enter runs, Esc closes.
cravgfm        File manager: Enter/double-click opens via assoc or cravgedit; E edit, N new, W wallpaper, F7 mkdir, Del rm.
               Writable paths in Lua apps: /home, /docs, /lua, /etc/cravgwm.
]], [[
CRAVGWM ]] .. V .. [[ - telemetry, perf & AI debugging (page 4/4)
Shell CLI:     perf             Show FPS, frame breakdown, Lua heap, GFX surfaces, RAM, RAMFS & recent spikes.
               perf dump        Write /home/perf.log (<6 KiB) and emit PERF/SPIKE lines to COM1 serial (0x3F8).
               perf reset       Clear spike event ring and reset peak counters.
GUI / Term:    Launch cravgtask from panel [Task], launcher, menu, or cravgterm (task / taskmgr / cravgtask / top).
               Press [Dump AI Log] (or 'D') in cravgtask to save /home/perf.log and send telemetry to COM1.
/home/perf.log & COM1 Format (plain-text key=value, readable without screenshots):
  PERF ms=<t> fps=<n> frame=<ms> peak=<ms> poll=<ms> tick=<ms> render=<ms> flip=<ms> gc=<ms>
       lua=<used>/<max>K free=<K>K gc_n=<n> gfx=<used>/<tot>K slots=<n>/<max> ram=<used>/<tot>K fs=<n>/<max>
  SPIKE t=<ms> dur=<ms> tag=<src> dlua=<+/-K> dgfx=<+/-K> detail="<reason>"
  Auto-emitted on freezes >= 35ms or large Lua (>=128K) / GFX (>=512K) jumps (tags: wm:frame, web:dns/tcp/tls/http/img, ...).
Lua API:       os.perf() -> stats table; os.perf_events() -> spike array; os.perf_mark(tag, dur_ms, detail);
               os.perf_dump([to_serial]) -> writes /home/perf.log + COM1; os.perf_clear() / os.perf_reset().
]]}
local n = 1
while n >= 1 and n <= #P do
  term.color(7, 0) term.clear()
  term.write(P[n])
  term.color(8, 0) term.write("\n[Enter] next page   [b] back   [q] quit")
  local k = term.getkey()
  if k == 113 or k == 27 then break elseif k == 98 then n = n - 1 else n = n + 1 end
end
term.color(7, 0) term.clear()
