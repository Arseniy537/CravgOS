--lua
--needs cravgwm
-- cravgbar - panel in the style of tint2: launchers, desktops, taskbar, clock. Config: /etc/cravgwm/cravgbar.xml
local M = {single = true}
local RUL = {Apps="Прил",Term="Терм",Web="Сеть",View="Фото",Media="Медиа",Files="Файлы",Task="Задачи",Conf="Настр"}
function M.new(W, args)
  local UI, U = W.ui, W.u
  local a, h
  local c = {title = "cravgbar", kind = "dock", edge = "bottom", size = 28, class = "cravgbar", w = W.sw, h = 28,
    bg = 0x1e1e2e, fg = 0xdddddd, hl = 0x2a5caa, sc = 1, items = {}, sig = "", hit = {}}
  function c:reload()
    local root = UI.config("cravgbar")
    a = (root and root.a) or {position = "bottom", height = "28", bg = "0x1e1e2e", fg = "0xdddddd", highlight = "0x2a5caa"}
    h = U.num(a.height, 28)
    self.edge = a.position == "top" and "top" or "bottom"
    self.size, self.h = h, h
    self.bg = U.color(a.bg, 0x1e1e2e)
    self.fg = U.color(a.fg, 0xdddddd)
    self.hl = U.color(a.highlight, 0x2a5caa)
    self.sc = U.num(a.scale, 1)
    self.items = {}
    local items_node = root and root:child("items")
    if items_node then
      for _, n in ipairs(items_node.k or {}) do self.items[#self.items + 1] = n end
    else
      self.items = {
        {tag = "launcher", a = {label = "Apps", command = "cravgnative /bin/cravgstore.elf"}},
        {tag = "launcher", a = {label = "Term", command = "cravgterm"}},
        {tag = "launcher", a = {label = "Web", command = "cravgnative /bin/liteweb.elf"}},
        {tag = "launcher", a = {label = "Media", command = "cravgnative /bin/cravgmedia.elf"}},
        {tag = "launcher", a = {label = "Files", command = "cravgfm"}},
        {tag = "launcher", a = {label = "Task", command = "cravgtask"}},
        {tag = "launcher", a = {label = "Conf", command = "cravgconf"}},
        {tag = "desktops", a = {}},
        {tag = "taskbar", a = {}},
        {tag = "power", a = {}},
        {tag = "clock", a = {format = "%H:%M"}},
        {tag = "tray", a = {}}
      }
    end
  end
  c:reload()
  local function text(self, i, t, x, w) gfx.text(x + 6, (h - 16 * self.sc) // 2, U.fit(t, w - 12, self.sc), self.fg, self.sc) end
  local function add_tray(put, sc)
    if os.kbd_layout then
      local lay = os.kbd_layout() == "ru" and "RU" or "EN"
      put(#lay * 8 * sc + 12, "right", function(px, w)
        gfx.fill(px, 4, w, h - 8, lay == "RU" and 0x2563eb or 0x334155)
        text(c, 0, lay, px, w)
      end, function() os.kbd_layout("toggle") c.sig = "" end)
    end
    if type(audio) == "table" and audio.info and audio.volume then
      local ai = audio.info()
      local v = ai and ai.volume or 80
      local vs = "V" .. tostring(v)
      put(#vs * 8 * sc + 12, "right", function(px, w)
        gfx.fill(px, 4, w, h - 8, v > 0 and 0x1e3a5f or 0x475569)
        text(c, 0, vs, px, w)
      end, function(wh)
        local nv = wh and (wh > 0 and math.min(100, v + 5) or math.max(0, v - 5)) or (v >= 100 and 0 or math.min(100, v + 25))
        audio.volume(nv) c.sig = ""
      end)
    end
    if os.net_info then
      local ni = os.net_info()
      local ns = ni and (ni.up and "NET" or (ni.ok and "LAN" or "OFF")) or "OFF"
      local nc = ni and (ni.up and 0x15803d or (ni.ok and 0xa16207 or 0x475569)) or 0x475569
      put(#ns * 8 * sc + 12, "right", function(px, w)
        gfx.fill(px, 4, w, h - 8, nc)
        text(c, 0, ns, px, w)
      end)
    end
    if os.perf then
      local pf = os.perf()
      local rk = pf and pf.ram_used_kib or 0
      local rs = tostring(rk // 1024) .. "." .. tostring((rk % 1024) * 10 // 1024) .. "M"
      put(#rs * 8 * sc + 12, "right", function(px, w)
        gfx.fill(px, 4, w, h - 8, 0x2b3648)
        text(c, 0, rs, px, w)
      end, function() W.run("cravgtask") end)
    end
  end
  function c:layout()
    local x, r, hits, draw = 4, W.sw - 4, {}, {}
    local sc, ru = self.sc, os.lang and os.lang() == "ru"
    local function tw(s) return gfx.textw and gfx.textw(s, sc) or (#s * 8 * sc) end
    local function put(w, side, d, hit)
      local px
      if side == "right" then r = r - w px = r r = r - 4 else px = x x = x + w + 4 end
      draw[#draw + 1] = {px, w, d}
      if hit then hits[#hits + 1] = {px, w, hit} end
    end
    local tasks, has_tray
    for _, n in ipairs(self.items) do
      local t, na = n.tag, n.a
      if t == "launcher" then
        local lab = na.label or na.command or "?"
        if ru and RUL[lab] then lab = RUL[lab] end
        put(tw(lab) + 14, "left", function(px, w) gfx.fill(px, 3, w, h - 6, self.hl, 90) text(self, 0, lab, px, w) end, function() W.run(na.command) end)
      elseif t == "desktops" then
        for i = 1, W.cfg.desktops do
          local lab = W.cfg.dnames[i] or tostring(i)
          put(#lab * 8 * sc + 14, "left", function(px, w) if W.desk == i then gfx.fill(px, 3, w, h - 6, self.hl) end text(self, 0, lab, px, w) end, function() W.goto(i) end)
        end
      elseif t == "clock" then
        local s = U.clock(na.format or "%H:%M")
        put(#s * 8 * sc + 14, "right", function(px, w) text(self, 0, s, px, w) end)
      elseif t == "power" then
        put(38 * sc, "right", function(px, w)
          gfx.fill(px, 4, w, h - 8, 0x991b1b)
          text(self, 0, "Pwr", px, w)
        end, function()
          if W.act and W.act.ShowMenu then W.act.ShowMenu({ev = {x = W.sw - 140, y = W.sh - h - 10}}, {menu = "root-menu"}) end
        end)
      elseif t == "tray" then
        has_tray = true
        add_tray(put, sc)
      elseif t == "text" then
        local s = na.value or ""
        put(#s * 8 * sc + 14, "right", function(px, w) text(self, 0, s, px, w) end)
      elseif t == "exec" then
        local now = os.ms()
        if not n.last or now - n.last > U.num(na.interval, 10000) then
          n.last = now
          local o = os.exec(na.command or "")
          n.out = o and U.trim(o:sub(1, (o:find("\n", 1, true) or #o + 1) - 1)) or "(os.exec denied)"
        end
        local s = n.out or ""
        put(#s * 8 * sc + 14, "right", function(px, w) text(self, 0, s, px, w) end)
      elseif t == "taskbar" then tasks = true end
    end
    if not has_tray then add_tray(put, sc) end
    if tasks then
      local list = {}
      for _, w in ipairs(W.wins) do if not w.kind and (w.desk == 0 or w.desk == W.desk) then list[#list + 1] = w end end
      local room = r - x
      local bw = math.min(U.num(a.taskwidth, 170), #list > 0 and room // #list - 4 or room)
      for _, w in ipairs(list) do
        draw[#draw + 1] = {x, bw, function(px, ww) if W.focus == w and not w.icon then gfx.fill(px, 3, ww, h - 6, self.hl) else gfx.fill(px, 3, ww, h - 6, self.fg, 24) end
          text(self, 0, (w.icon and "- " or "") .. w.title, px, ww) end}
        hits[#hits + 1] = {x, bw, function() if W.focus == w and not w.icon then W.iconify(w) else if w.icon then W.restore(w) else W.raise(w) W.focus_win(w) end end end}
        x = x + bw + 4
      end
    end
    self.hit, self.drawl = hits, draw
  end
  function c:draw(s, w, hh)
    gfx.fill(0, 0, w, hh, self.bg)
    gfx.fill(0, self.edge == "top" and hh - 1 or 0, w, 1, self.hl)
    self:layout()
    for _, d in ipairs(self.drawl) do d[3](d[1], d[2]) end
  end
  function c:tick()
    local lay = (os.kbd_layout and os.kbd_layout() or "en") .. (os.lang and os.lang() or "en")
    local sig = {W.desk, W.focus and W.focus.id or 0, U.clock("%H%M%S"), lay}
    for _, w in ipairs(W.wins) do if not w.kind then sig[#sig + 1] = w.title .. (w.icon and "i" or "") .. w.desk end end
    sig = table.concat(sig, "|")
    if sig ~= self.sig then self.sig = sig return true end
  end
  function c:mouse(ev)
    if ev.t == "wheel" and ev.wheel and ev.wheel ~= 0 then
      for _, hh in ipairs(self.hit) do if ev.x >= hh[1] and ev.x < hh[1] + hh[2] then hh[3](ev.wheel) return true end end
      return false
    end
    if ev.t ~= "down" or ev.btn ~= 1 then return false end
    for _, hh in ipairs(self.hit) do if ev.x >= hh[1] and ev.x < hh[1] + hh[2] then hh[3]() return true end end
    return false
  end
  return c
end
return M
