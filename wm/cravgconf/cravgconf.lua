--lua
--needs cravgwm
-- cravgconf - settings center for Cravgos configs, themes, wallpaper and fetch. Config: none
local M = {single = true}
local CFGS = {
  {"rc.xml", "WM desktops, focus, hotkeys and theme"},
  {"menu.xml", "Desktop right-click application menu"},
  {"cravgterm.xml", "Terminal size, colors, prompt and aliases"},
  {"cravgweb.xml", "Web browser homepage, theme and bookmarks"},
  {"fetch.xml", "Fastfetch logo, colors and info sections"},
  {"cravgbg.xml", "Wallpaper mode, gradient, pattern or image"},
  {"cravgbar.xml", "Panel position, launchers and clock"},
  {"cravgfm.xml", "File manager bookmarks and file associations"},
  {"cravgedit.xml", "Text editor colors, line numbers and tabs"},
  {"cravgpaint.xml", "Paint default folder and canvas theme"},
  {"cravgcomp.xml", "Compositor shadows, fade and opacity"},
  {"cravgrun.xml", "App launcher modes, size and entries"}
}
local LOGOS = {"cravgos", "279", "mini", "box", "none"}

function M.new(W, args)
  local U = W.u
  local c = {
    title = "Settings Center - cravgconf", class = "cravgconf",
    w = 640, h = 440, minw = 460, minh = 280,
    bg = 0x181b24, bar = 0x232836, fg = 0xe0e6f0, dim = 0x7a849e, acc = 0x2a5caa,
    sel = 1, top = 0, msg = "Select a config to Edit or Apply", hits = {}
  }
  local TH, PH, BH, RH, SB = 28, 54, 22, 26, 10
  local TOP_H = TH + PH

  local function vrows(h) return math.max(1, (h - TOP_H - BH) // RH) end

  local function apply_cfg(file)
    if file == "rc.xml" or file == "menu.xml" or file == "cravgcomp.xml" then
      if W.menu and W.menu.reload then W.menu.reload() end
      if file == "cravgcomp.xml" and fs.exists("/etc/cravgwm/cravgcomp.xml") then
        if not W.comp and fs.exists("/apps/cwm-comp") then dofile("/apps/cwm-comp")(W) end
        if W.comp and W.comp.load then W.comp.load() end
      end
      W.reconf = true
      c.msg = "reconfigured WM from " .. file
    elseif file == "cravgbg.xml" then
      W.run("cravgbg reload")
      c.msg = "applied cravgbg.xml"
    else
      local app = file:sub(1, -5)
      local n = 0
      for _, w in ipairs(W.wins) do
        if w.c.app == app and w.c.reload then w.c:reload() w.cdirty = true n = n + 1 end
      end
      c.msg = n > 0 and ("reloaded " .. n .. " " .. app .. " window(s)") or ("saved " .. file .. " (applies on launch)")
    end
  end

  local function apply_all()
    if W.menu and W.menu.reload then W.menu.reload() end
    if W.comp and W.comp.load then W.comp.load() end
    W.reconf = true
    W.run("cravgbg reload")
    for _, w in ipairs(W.wins) do
      if w.c.reload and w.c.app ~= "cravgbg" then w.c:reload() w.cdirty = true end
    end
    c.msg = "reloaded all active WM configs"
  end

  local function set_fetch_logo(logo)
    local p = "/etc/cravgwm/fetch.xml"
    local data = fs.read(p)
    local t0, t1
    if data then t0, t1 = data:find("<fetch", 1, true) end
    if t0 and t1 then
      local p0, p1 = data:find('logo="', t0, true)
      local qch = '"'
      if not p0 then p0, p1 = data:find("logo='", t0, true) qch = "'" end
      if p0 then
        local q = data:find(qch, p1 + 1, true)
        if q then data = data:sub(1, p1) .. logo .. data:sub(q)
        else data = data:sub(1, p1) .. logo .. qch .. data:sub(p1 + 1) end
      else
        data = data:sub(1, t1) .. ' logo="' .. logo .. '"' .. data:sub(t1 + 1)
      end
    else
      data = '<fetch logo="' .. logo .. '" logocolor="11" keycolor="14" titlecolor="10" valcolor="7" osname="Cravgos 0.9.3 x86_64" show="os,kernel,uptime,shell,display,cpu,memory,network,files,palette"/>\n'
    end
    if not fs.exists("/etc") then fs.mkdir("/etc") end
    if not fs.exists("/etc/cravgwm") then fs.mkdir("/etc/cravgwm") end
    local ok, err = fs.write(p, data)
    c.msg = ok and ("fastfetch logo set to: " .. logo) or tostring(err or "write failed")
  end

  local function cur_logo()
    local root = W.ui.config("fetch")
    return root and root.a.logo or "cravgos"
  end

  function c:resize(w, h)
    self.w, self.h = w, h
    self.top = U.clamp(self.top, 0, math.max(0, #CFGS - vrows(h)))
  end

  function c:draw(s, w, h)
    gfx.fill(0, 0, w, h, self.bg)
    gfx.fill(0, 0, w, TH, self.bar)
    gfx.text(8, 6, "Cravgos Settings Center", 0xffd166)
    self.hits = {}
    local function btn(x, y, bw, bh, lbl, bg, fn)
      gfx.fill(x, y, bw, bh, bg)
      gfx.text(x + (bw - #lbl * 8) // 2, y + (bh - 16) // 2, lbl, 0xffffff)
      self.hits[#self.hits + 1] = {x, y, bw, bh, fn}
      return x + bw + 4
    end

    btn(w - 88, 4, 82, 20, "Apply All", self.acc, apply_all)

    gfx.fill(0, TH, w, PH, 0x1d212e)
    gfx.fill(0, TOP_H - 1, w, 1, 0x32394e)
    local x = 8
    gfx.text(x, TH + 6, "WM Theme:", self.dim)
    x = x + 80
    for _, nm in ipairs(W.tpls or {"default", "dark", "compact", "classic"}) do
      x = btn(x, TH + 4, #nm * 8 + 12, 20, nm, 0x32394e, function()
        W.act.ApplyTemplate(self, {template = nm})
        self.msg = "applied WM template: " .. nm
      end)
    end
    x = x + 6
    btn(x, TH + 4, 86, 20, "Next Wall", 0x2e5849, function()
      W.run("cravgbg next")
      self.msg = "wallpaper cycled (cravgbg next)"
    end)

    x = 8
    gfx.text(x, TH + 32, "Fastfetch:", self.dim)
    x = x + 88
    local cl = cur_logo()
    for _, lg in ipairs(LOGOS) do
      x = btn(x, TH + 30, #lg * 8 + 12, 20, lg, cl == lg and self.acc or 0x32394e, function() set_fetch_logo(lg) end)
    end
    btn(x + 6, TH + 30, 82, 20, "Edit XML", 0x3a324c, function()
      W.run("cravgedit /etc/cravgwm/fetch.xml")
      self.msg = "opened fetch.xml"
    end)

    local rows = vrows(h)
    for r = 1, rows do
      local idx = self.top + r
      local it = CFGS[idx]
      if not it then break end
      local y = TOP_H + (r - 1) * RH
      if idx == self.sel then gfx.fill(2, y + 1, w - SB - 4, RH - 2, 0x252b3b) end
      local exists = fs.exists("/etc/cravgwm/" .. it[1])
      gfx.text(10, y + 5, it[1], exists and 0x66b3ff or self.dim)
      local desc_w = math.max(40, w - SB - 266)
      gfx.text(142, y + 5, U.fit(it[2], desc_w), self.fg)
      local bx = w - SB - 118
      bx = btn(bx, y + 3, 48, 20, "Edit", 0x32394e, function()
        self.sel = idx
        W.run("cravgedit /etc/cravgwm/" .. it[1])
        self.msg = "editing " .. it[1]
      end)
      btn(bx, y + 3, 56, 20, "Apply", self.acc, function()
        self.sel = idx
        apply_cfg(it[1])
      end)
      self.hits[#self.hits + 1] = {0, y, w - SB - 122, RH, function() self.sel = idx end}
    end

    local eh = h - TOP_H - BH
    gfx.fill(w - SB, TOP_H, SB, eh, self.bar)
    if #CFGS > rows then
      local sh = math.max(16, eh * rows // #CFGS)
      local sy = TOP_H + (eh - sh) * self.top // math.max(1, #CFGS - rows)
      gfx.fill(w - SB + 2, sy, SB - 4, sh, self.acc)
    end

    gfx.fill(0, h - BH, w, BH, self.bar)
    gfx.text(8, h - BH + 3, U.fit(self.msg .. "  |  Enter:Edit  Space:Apply", w - 16), self.fg)
  end

  local function vis()
    local rows = vrows(c.h)
    if c.sel <= c.top then c.top = c.sel - 1
    elseif c.sel > c.top + rows then c.top = c.sel - rows end
  end

  function c:key(k, m, ev)
    if k == term.UP then self.sel = math.max(1, self.sel - 1) vis() return true
    elseif k == term.DOWN then self.sel = math.min(#CFGS, self.sel + 1) vis() return true
    elseif k == term.PGUP then self.sel = math.max(1, self.sel - vrows(self.h)) vis() return true
    elseif k == term.PGDN then self.sel = math.min(#CFGS, self.sel + vrows(self.h)) vis() return true
    elseif k == 10 then
      local it = CFGS[self.sel]
      W.run("cravgedit /etc/cravgwm/" .. it[1])
      self.msg = "editing " .. it[1]
      return true
    elseif k == 32 then
      apply_cfg(CFGS[self.sel][1])
      return true
    end
    return false
  end

  function c:mouse(ev)
    if ev.t == "wheel" then
      self.top = U.clamp(self.top - (ev.wheel > 0 and 2 or -2), 0, math.max(0, #CFGS - vrows(self.h)))
      return true
    end
    if ev.t ~= "down" or ev.btn ~= 1 then return false end
    for _, h in ipairs(self.hits or {}) do
      if U.inside(ev.x, ev.y, h[1], h[2], h[3], h[4]) then h[5]() return true end
    end
    return false
  end

  return c
end
return M
