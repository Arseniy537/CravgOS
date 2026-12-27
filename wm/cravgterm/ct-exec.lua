--lua
-- ct-exec - command routing for cravgterm (calls run_out from cravgterm.lua for os.exec allowlist)
local GM = {fm = "cravgfm", edit = "cravgedit", paint = "cravgpaint", run = "cravgrun", bg = "cravgbg", web = "cravgnative /bin/liteweb.elf", browse = "cravgnative /bin/liteweb.elf", liteweb = "cravgnative /bin/liteweb.elf", browser = "cravgnative /bin/liteweb.elf", lw = "cravgnative /bin/liteweb.elf", oldweb = "cravgweb", view = "cravgnative /bin/cravgview.elf", cravgview = "cravgnative /bin/cravgview.elf", media = "cravgnative /bin/cravgmedia.elf", cravgmedia = "cravgnative /bin/cravgmedia.elf", play = "cravgnative /bin/cravgmedia.elf", vid = "cravgnative /bin/cravgmedia.elf", video = "cravgnative /bin/cravgmedia.elf", store = "cravgnative /bin/cravgstore.elf", cravgstore = "cravgnative /bin/cravgstore.elf", emu = "cravgnative /bin/cravgemu.elf", chip8 = "cravgnative /bin/cravgemu.elf", cravgemu = "cravgnative /bin/cravgemu.elf", wasm = "cravgnative /bin/cravgwasm.elf", cravgwasm = "cravgnative /bin/cravgwasm.elf", cravgplay = "cravgplay", conf = "cravgconf", settings = "cravgconf", task = "cravgtask", taskmgr = "cravgtask", cravgtask = "cravgtask", top = "cravgtask", installer = "cravginst", install = "cravginst", cravginst = "cravginst", native = "cravgnative", cravgnative = "cravgnative", demo = "cravgnative /bin/demo.elf", hello = "cravgnative /bin/hello.elf"}
local TA = {luaide = 1, tetris = 1, calendar = 1, ["cwm-doc"] = 1, nim = 1, tower = 1, math = 1, dice = 1, fact = 1, bench = 1, kvak = 1, nightshift = 1, blockfire = 1}
local CO = {wm = 1, wmboot = 1, textboot = 1, reboot = 1, halt = 1, crashtest = 1, gui = 1, desktop = 1, gfx = 1}
local CF = {termconf = "cravgterm.xml", config = "cravgterm.xml", fetchconf = "fetch.xml", webconf = "cravgweb.xml"}

return function(W, c, run_out, mod, line)
 local U = W.u
 local function ensure(pkg)
  if fs.exists("/apps/" .. pkg) then return true end
  c:print("installing " .. pkg .. "...")
  run_out("stas install " .. pkg)
  return fs.exists("/apps/" .. pkg)
 end
 c:print(c.prompt .. line)
 line = U.trim(line)
 if line == "" then return end
 c.hist[#c.hist + 1] = line c.hi = 0
 local sp = line:find(" ", 1, true)
 local cmd, rest = line:sub(1, (sp or #line + 1) - 1), sp and U.trim(line:sub(sp + 1)) or ""
 if c.alias[cmd] then
  line = c.alias[cmd] .. (rest ~= "" and (" " .. rest) or "")
  sp = line:find(" ", 1, true)
  cmd, rest = line:sub(1, (sp or #line + 1) - 1), sp and U.trim(line:sub(sp + 1)) or ""
 end
 if cmd == "clear" or cmd == "cls" then c.lines = {}
 elseif cmd == "exit" or cmd == "quit" then W.close(c.win)
 elseif cmd == "whoami" then if not run_out("whoami") and not run_out("user") then c:print("user") end
 elseif cmd == "ver" then if not run_out("ver") then c:print("Cravgos " .. (CRAVGOS_VERSION or "0.10.0")) end
 elseif cmd == "help" then
  c:print("builtins: clear cls exit quit whoami ver help lua shot poweroff reboot reconfig\ngui: store web [url] view [img] media [f] emu [rom] wasm [f] fm edit paint task conf\nshell: apps locale [en|ru] hwinfo lspci lsblk fatls fastfetch perf ls cd cat ping curl stas")
 elseif cmd == "shot" or cmd == "screenshot" then
  if W.act and W.act.Screenshot then W.act.Screenshot() c:print("screenshot saved to /home/shot_*.bmp") else c:print("unavailable") end
 elseif cmd == "locale" or cmd == "lang" then
  if not os.lang then c:print("unavailable")
  elseif rest == "" then c:print("locale: " .. os.lang() .. " (usage: locale en | locale ru)")
  else local nl = os.lang(rest) W.damage_all() c:print("locale: " .. nl) end
 elseif cmd == "poweroff" or cmd == "shutdown" then
  if os.poweroff then os.poweroff() else c:print("run from console") end
 elseif cmd == "reboot" then
  if os.reboot then os.reboot() else c:print("run from console") end
 elseif CF[cmd] then
  if fs.exists("/apps/cravgedit") then W.run("cravgedit /etc/cravgwm/" .. CF[cmd]) else c:print("cravgedit not installed") end
 elseif cmd == "reconfig" then c:reload() W.reconf = true c:print("reconfigured")
 elseif cmd == "rctpl" then
  if rest == "" then local l = fs.list("/etc/cravgwm/tpl") or {} c:print("templates: default dark compact classic" .. (#l > 0 and (" | /etc/cravgwm/tpl: " .. table.concat(l, " ")) or ""))
  else W.act.ApplyTemplate(c, {template = rest}) c:print("applied template: " .. rest) end
 elseif cmd == "lua" then
  if rest:sub(1, 1) == "/" and fs.exists(rest) then local tm = mod("ct-tty") if tm then tm.run(W, c, rest, true) else c:print("ct-tty missing") end
  else
   local f, e = load("return " .. rest, "=term") if not f then f, e = load(rest, "=term") end
   if not f then c:print(e) else local r = {pcall(f)} if not r[1] then c:print(tostring(r[2])) else local o = {} for i = 2, #r do o[#o + 1] = tostring(r[i]) end c:print(table.concat(o, "  ")) end end
  end
 elseif cmd == "matrix" or cmd == "snake" or cmd == "guess" or cmd == "rps" then
  local gm = mod("ct-games") if gm then gm.start(c, cmd) else c:print("ct-games missing") end
 elseif GM[cmd] then
  local app = GM[cmd]
  local sp3 = app:find(" ", 1, true)
  local base_app = sp3 and app:sub(1, sp3 - 1) or app
  if fs.exists("/apps/" .. base_app) or ((cmd == "web" or cmd == "browse" or cmd == "conf" or cmd == "settings" or base_app == "cravgtask" or base_app == "cravgplay" or base_app == "cravginst" or base_app == "cravgnative") and ensure(base_app)) then
   W.run(app .. (rest ~= "" and (" " .. rest) or ""))
  else c:print(base_app .. " not installed (run: stas install " .. base_app .. ")") end
 elseif cmd == "stas" then
  local sp2 = rest:find(" ", 1, true)
  local sub, arg = rest:sub(1, (sp2 or #rest + 1) - 1), sp2 and U.trim(rest:sub(sp2 + 1)) or ""
  if sub == "run" and arg ~= "" then c:exec(arg) else local ok, e = run_out(line) if not ok then c:print(tostring(e)) end end
 else
  local ap = "/apps/" .. cmd
  if TA[cmd] and not fs.exists(ap) then ensure(cmd) end
  local src = (not W.apps[cmd] and fs.exists(ap)) and fs.read(ap) or nil
  local is_lua = src ~= nil and src:sub(1, 5) == "--lua"
  if W.apps[cmd] ~= nil or (is_lua and src:find("M.new", 1, true) ~= nil) then W.run(line)
  elseif src ~= nil then local tm = mod("ct-tty") if tm then tm.run(W, c, ap, is_lua) else c:print("ct-tty missing") end
  elseif TA[cmd] then c:print(cmd .. " not installed (run: stas install " .. cmd .. ")")
  elseif CO[cmd] and not (cmd == "wm" and (rest:sub(1, 3) == "set" or rest == "list")) then c:print(cmd .. ": run from text console (Ctrl+Alt+BackSpace exits WM)")
  else
   local ok, e = run_out(line)
   if cmd == "lxrun" or cmd == "winrun" then if W.damage_all then W.damage_all() else W.dirty = true end end
   if not ok then c:print(e and e:find("not allowed", 1, true) and ("unknown command: " .. cmd .. "  (try 'help')") or tostring(e)) end
  end
 end
end
