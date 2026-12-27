--lua
--needs cravgwm
-- cravgterm - terminal window: shell commands, interactive TTY apps, GUI launchers, clipboard. Config: cravgterm.xml
local M = {}
function M.new(W, args)
 local U, UI = W.u, W.ui
 local c = {title = "terminal", class = "cravgterm", w = 640, h = 400, fg = 0xcccccc, bg = 0x101010,
  prompt = "$ ", lines = {}, inp = UI.input(""), hist = {}, hi = 0, off = 0, alias = {}, sc = 1, maxl = 200, _u = U, _ui = UI}
 local TH, mods = 20, {}
 local function mod(n)
  if not mods[n] and fs.exists("/apps/" .. n) then mods[n] = dofile("/apps/" .. n) end
  return mods[n]
 end
 function c:reload()
  local root = W.xml.load("/etc/cravgwm/cravgterm.xml") or {a = {}, list = function() return {} end}
  local a = root.a
  self.sc = U.num(a.scale, 1)
  if not self.win then self.w, self.h = U.num(a.width, 640), U.num(a.height, 400) end
  self.fg, self.bg = U.color(a.fg, 0xcccccc), U.color(a.bg, 0x101010)
  self.prompt, self.maxl = a.prompt or "$ ", U.num(a.scrollback, 200)
  self.alias = {}
  for _, e in ipairs(root:list("alias")) do self.alias[e.a.name or ""] = e.a.value end
 end
 c:reload()
 function c:print(s)
  local cols = math.max(8, self.w // (8 * self.sc))
  for _, l in ipairs(U.split(tostring(s), "\n")) do
   repeat self.lines[#self.lines + 1] = l:sub(1, cols) l = l:sub(cols + 1) until #l == 0
  end
  while #self.lines > self.maxl do table.remove(self.lines, 1) end
  self.off = 0
 end
 local function paste_clip()
  local s = os.getclip and os.getclip() or "" if s == "" then return end
  local nl = s:find("\n", 1, true) if nl then s = s:sub(1, nl - 1) end
  if s:sub(-1) == "\r" then s = s:sub(1, -2) end
  if s ~= "" then c.inp.t = c.inp.t:sub(1, c.inp.p) .. s .. c.inp.t:sub(c.inp.p + 1) c.inp.p = c.inp.p + #s c.inp.s = nil end
 end
 local function copy_buf() if os.setclip and #c.lines > 0 then os.setclip(table.concat(c.lines, "\n", math.max(1, #c.lines - 24), #c.lines)) end end
 local function run_out(line)
  local o, e = os.exec(line)
  if o then if o:sub(-1) == "\n" then o = o:sub(1, -2) end if #o > 0 then c:print(o) end return true end
  return false, e
 end
 function c:exec(line)
  local fn = mod("ct-exec")
  if fn then fn(W, self, run_out, mod, line) else self:print("ct-exec missing") end
 end
 local BTNS = {{"Copy", copy_buf}, {"Paste", paste_clip}, {"Conf", function() if fs.exists("/apps/cravgedit") then W.run("cravgedit /etc/cravgwm/cravgterm.xml") end end}}
 c:print("cravgterm: type help")
 if args and U.trim(args) ~= "" then c.init_cmd = U.trim(args) end
 function c:resize(w, h)
  self.w, self.h = w, h
  if self.mode and mods["ct-games"] and mods["ct-games"].resize then mods["ct-games"].resize(self, w, h) end
 end
 function c:close()
  if self.tty then self.tty.aborted = true end
  if self.tty_surf then gfx.free(self.tty_surf) self.tty_surf = nil end
  if self.mdata or self.mode then self.mode, self.mdata = nil, nil collectgarbage() end
 end
 function c:draw(s, w, h)
  if self.tty then self.tty.draw(s, w, h) return end
  if self.mode and mods["ct-games"] and mods["ct-games"].draw(self, w, h) then return end
  local sc = self.sc
  gfx.fill(0, 0, w, h, self.bg) gfx.fill(0, 0, w, TH, 0x1e1e2e)
  gfx.text(6, 2, "cravgterm  Ctrl+Shift+C copy  Ctrl+V paste", 0x8892b0)
  local bx = w - 4 self.bhits = {}
  for i = #BTNS, 1, -1 do
   local b = BTNS[i] local bw = #b[1] * 8 + 10 bx = bx - bw
   gfx.fill(bx, 2, bw, 16, 0x32324c) gfx.text(bx + 5, 2, b[1], 0xdddddd)
   self.bhits[#self.bhits + 1] = {bx, bw, b[2]} bx = bx - 4
  end
  local lh = 16 * sc
  local rows = math.max(1, ((h - TH) // lh) - 1)
  local first = math.max(1, #self.lines - rows + 1 - self.off)
  for i = 0, rows - 1 do local l = self.lines[first + i] if l then gfx.text(4, TH + i * lh, l, self.fg, sc) end end
  local y = TH + rows * lh
  gfx.text(4, y, self.prompt, 0x66dd66, sc)
  UI.draw_input(self.inp, 4 + #self.prompt * 8 * sc, y, w - 8 - #self.prompt * 8 * sc, self.fg, sc)
 end
 function c:tick()
  if self.init_cmd then local ic = self.init_cmd self.init_cmd = nil self:exec(ic) return true end
  if self.tty then if self.tty.cur then local b = (os.ms() // 500) % 2 if b ~= self.blink then self.blink = b return true end end return false end
  if self.mode and mods["ct-games"] and (self.mode == "matrix" or self.mode == "snake") then return mods["ct-games"].tick(self) end
  local b = (os.ms() // 500) % 2 if b ~= self.blink then self.blink = b return true end
 end
 function c:key(k, m, ev)
  m = m or 0
  if self.tty then self.tty.kq[#self.tty.kq + 1] = k return true end
  if self.mode and mods["ct-games"] and mods["ct-games"].key(self, k, m, ev) then return true end
  local b = ev and ev.base or k if b >= 65 and b <= 90 then b = b + 32 end
  if (m & 3) == 3 and (m & 12) == 0 and b == 99 then copy_buf() return true end
  if (m & 3) == 3 and (m & 12) == 0 and b == 118 then paste_clip() return true end
  if k == 10 then local l = self.inp.t self.inp = UI.input("") self:exec(l) return true end
  if k == term.UP then if #self.hist > 0 then self.hi = math.min(self.hi + 1, #self.hist) self.inp = UI.input(self.hist[#self.hist - self.hi + 1]) end return true end
  if k == term.DOWN then self.hi = math.max(self.hi - 1, 0) self.inp = UI.input(self.hi > 0 and self.hist[#self.hist - self.hi + 1] or "") return true end
  if k == term.PGUP then self.off = math.min(self.off + 5, #self.lines) return true end
  if k == term.PGDN then self.off = math.max(self.off - 5, 0) return true end
  return UI.edit(self.inp, k, m, ev)
 end
 function c:mouse(ev)
  if self.tty or self.mode == "matrix" or self.mode == "snake" then return false end
  if ev.t == "wheel" then self.off = U.clamp(self.off + (ev.wheel > 0 and 3 or -3), 0, #self.lines) return true end
  if ev.t == "down" and ev.btn == 1 and ev.y < TH then
   for _, h in ipairs(self.bhits or {}) do if ev.x >= h[1] and ev.x < h[1] + h[2] then h[3]() return true end end
   return true
  end
 end
 return c
end
return M
