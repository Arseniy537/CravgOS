--lua
-- ct-tty - in-window 80x25 VGA TTY runner for cravgterm
local T = {}
local PAL = {[0]=0,0xAA,0xAA00,0xAAAA,0xAA0000,0xAA00AA,0xAA5500,0xAAAAAA,0x555555,0x5555FF,0x55FF55,0x55FFFF,0xFF5555,0xFF55FF,0xFFFF55,0xFFFFFF}
local CHR = {}
for i = 0, 255 do CHR[i] = i > 32 and string.char(i) or " " end

function T.run(W, c, path, is_lua)
 if c.tty then return end
 collectgarbage()
 local ch, at = c._tty_ch, c._tty_at
 if not ch then ch, at = {}, {} c._tty_ch, c._tty_at = ch, at end
 local st = {cx = 0, cy = 0, fg = 7, bg = 0, attr = 7, cur = true, dirty = true, kq = {}, aborted = false}
 for i = 1, 2000 do ch[i] = 32 at[i] = 7 end
 c.tty = st
 local cs = {}
 local function draw_grid()
  gfx.fill(0, 0, 640, 400, 0)
  for y = 0, 24 do
   local row, x = y * 80, 0
   while x < 80 do
    local a = at[row + x + 1] local x1 = x + 1
    while x1 < 80 and at[row + x1 + 1] == a do x1 = x1 + 1 end
    local bg, fg = (a >> 4) & 15, a & 15
    if bg ~= 0 then gfx.fill(x * 8, y * 16, (x1 - x) * 8, 16, PAL[bg]) end
    local has, n = false, 0
    for k = x, x1 - 1 do local b = ch[row + k + 1] if b > 32 then has = true end n = n + 1 cs[n] = CHR[b] or " " end
    if has then gfx.text(x * 8, y * 16, table.concat(cs, "", 1, n), PAL[fg]) end
    x = x1
   end
  end
  if st.cur and (os.ms() // 500) % 2 == 0 then gfx.fill(st.cx * 8, st.cy * 16 + 14, 8, 2, PAL[at[st.cy * 80 + st.cx + 1] & 15]) end
 end
 function st.draw(s, w, h)
  if w == 640 and h == 400 then draw_grid() return end
  if not c.tty_surf then c.tty_surf = gfx.surface(640, 400) end
  if c.tty_surf then gfx.target(c.tty_surf) draw_grid() gfx.target(s) gfx.scale(c.tty_surf, 0, 0, w, h)
  else gfx.fill(0, 0, w, h, 0) draw_grid() end
 end
 local lt, lr = os.ms(), 0
 local function do_reconf() W.conf.load() W.damage_all() end
 local function pump(force)
  if st.aborted or W.quit then error("__tty_abort__", 0) end
  local ev, n = gfx.poll(), 0
  while ev and n < 64 do
   local ok, e = pcall(ev.type == "key" and W.input.key or W.input.mouse, ev)
   if not ok then W.log("input: " .. tostring(e)) end
   if st.aborted or W.quit then error("__tty_abort__", 0) end
   n = n + 1 ev = gfx.poll()
  end
  local now = os.ms()
  if now - lt >= 10 then
   local dt = now - lt lt = now
   for _, w in ipairs(W.wins) do
    if w.c.tick and W.visible(w) then
     local tok, chg = pcall(w.c.tick, w.c, dt)
     if tok then if chg then w.cdirty = true end else W.log("tick: " .. tostring(chg)) end
    end
   end
   if W.comp then W.comp.tick(dt) end
   if #W.logs > 0 and now - W.logs[1][2] > 15000 then table.remove(W.logs, 1) W.damage(0, 0, W.sw, 90) end
  end
  if W.reconf then W.reconf = false pcall(do_reconf) end
  if st.dirty then st.dirty = false if c.win then c.win.cdirty = true end end
  if force or (c.win and c.win.cdirty) or now - lr >= 16 then lr = now pcall(W.render) end
  if st.aborted or W.quit then error("__tty_abort__", 0) end
 end
 local function scroll() for i = 1, 1920 do ch[i] = ch[i + 80] at[i] = at[i + 80] end for i = 1921, 2000 do ch[i] = 32 at[i] = st.attr end end
 local function putb(b)
  if b == 10 then st.cx = 0 st.cy = st.cy + 1 if st.cy >= 25 then scroll() st.cy = 24 end
  elseif b == 13 then st.cx = 0
  elseif b == 8 then if st.cx > 0 then st.cx = st.cx - 1 end
  elseif b == 9 then for _ = 1, 4 - (st.cx % 4) do putb(32) end
  else
   local idx = st.cy * 80 + st.cx + 1 ch[idx] = b at[idx] = st.attr st.cx = st.cx + 1
   if st.cx >= 80 then st.cx = 0 st.cy = st.cy + 1 if st.cy >= 25 then scroll() st.cy = 24 end end
  end
 end
 local ot, op, oe, os_sl = {}, _G.print, _G.edit, os.sleep
 for _, k in ipairs({"clear", "at", "color", "write", "put", "fill", "key", "getkey", "readline", "cursor", "size"}) do ot[k] = term[k] end
 function term.size() return 80, 25 end
 function term.clear() for i = 1, 2000 do ch[i] = 32 at[i] = st.attr end st.cx, st.cy, st.dirty = 0, 0, true end
 function term.at(x, y) st.cx = W.u.clamp(x, 0, 79) st.cy = W.u.clamp(y, 0, 24) st.dirty = true end
 function term.color(f, b) st.fg = f & 15 if b ~= nil then st.bg = b & 15 end st.attr = (st.bg << 4) | st.fg end
 function term.cursor(on) st.cur = not not on st.dirty = true end
 function term.write(a, b, c2, d, e, f, g, h)
  local v = {a, b, c2, d, e, f, g, h}
  local n = h ~= nil and 8 or g ~= nil and 7 or f ~= nil and 6 or e ~= nil and 5 or d ~= nil and 4 or c2 ~= nil and 3 or b ~= nil and 2 or a ~= nil and 1 or 0
  for i = 1, n do local s = tostring(v[i]) for j = 1, #s do putb(s:byte(j)) end end
  st.dirty = true
 end
 function term.put(x, y, s)
  if s == nil or y < 0 or y >= 25 then return end
  s = tostring(s)
  for i = 1, #s do local px = x + i - 1 if px >= 0 and px < 80 then local idx = y * 80 + px + 1 ch[idx] = s:byte(i) at[idx] = st.attr end end
  st.dirty = true
 end
 function term.fill(x, y, w, h, cv)
  local b = 32
  if type(cv) == "number" then b = cv & 255 elseif cv ~= nil then local s = tostring(cv) if #s > 0 then b = s:byte(1) end end
  for py = math.max(0, y), math.min(24, y + h - 1) do
   for px = math.max(0, x), math.min(79, x + w - 1) do local idx = py * 80 + px + 1 ch[idx] = b at[idx] = st.attr end
  end
  st.dirty = true
 end
 function term.key() pump(false) if #st.kq > 0 then return table.remove(st.kq, 1) end end
 function term.getkey() while #st.kq == 0 do pump(true) os_sl(4) end return table.remove(st.kq, 1) end
 function term.readline()
  local buf = ""
  while true do
   local k = term.getkey()
   if k == 10 then putb(10) st.dirty = true pump(false) return buf
   elseif k == 27 then putb(10) st.dirty = true pump(false) return ""
   elseif k == 8 then if #buf > 0 then buf = buf:sub(1, -2) putb(8) putb(32) putb(8) st.dirty = true end
   elseif k >= 32 and k < 256 and #buf < 159 then buf = buf .. (CHR[k] or string.char(k)) putb(k) st.dirty = true end
  end
 end
 _G.print = function(a, b, c2, d, e, f, g, h)
  local v = {a, b, c2, d, e, f, g, h}
  local n = h ~= nil and 8 or g ~= nil and 7 or f ~= nil and 6 or e ~= nil and 5 or d ~= nil and 4 or c2 ~= nil and 3 or b ~= nil and 2 or a ~= nil and 1 or 0
  for i = 1, n do if i > 1 then putb(9) end local s = tostring(v[i]) for j = 1, #s do putb(s:byte(j)) end end
  putb(10) st.dirty = true
 end
 _G.edit = function(ep)
  if fs.exists("/apps/cravgedit") then
   local ew = W.run("cravgedit " .. tostring(ep))
   if ew then
    while not st.aborted and not W.quit do
     local ok = false for _, w in ipairs(W.wins) do if w == ew then ok = true break end end
     if not ok then break end
     pump(true) os_sl(4)
    end
    return true
   end
  end
  return false, "cravgedit not installed"
 end
 os.sleep = function(ms)
  if not ms or ms <= 0 then return end
  if ms <= 12 then os_sl(ms) return end
  local stop = os.ms() + ms
  while os.ms() < stop do pump(false) local rem = stop - os.ms() if rem > 0 then os_sl(math.min(10, rem)) end end
 end
 local ok, err = pcall(function()
  if is_lua then dofile(path)
  elseif fs.exists("/apps/ct-stas") then dofile("/apps/ct-stas")(fs.read(path) or "", pump)
  else error("ct-stas missing") end
  pump(false)
 end)
 for k, v in pairs(ot) do term[k] = v end
 _G.print, _G.edit, os.sleep = op, oe, os_sl
 if c.tty_surf then gfx.free(c.tty_surf) c.tty_surf = nil end
 c.tty = nil
 collectgarbage()
 if c.win then c.win.cdirty = true end
 if not ok and err ~= "__tty_abort__" then c:print("error: " .. tostring(err)) end
end
return T
