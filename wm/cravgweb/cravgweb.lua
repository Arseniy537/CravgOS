--lua
--needs cravgwm
-- cravgweb - GUI web browser (HTTP/HTTPS, local files, bookmarks). Config: /etc/cravgwm/cravgweb.xml
local M = {single = true}

function M.new(W, args)
  local U, UI = W.u, W.ui
  local c = {
    title = "cravgweb", class = "cravgweb",
    w = math.min(720, W.sw - 32), h = math.min(500, W.sh - 48), minw = 360, minh = 220,
    url = "about:start", pg_title = "Start", home = "about:start",
    lines = {}, links = {}, hist = {}, top = 0, sc = 1,
    inp = UI.input("about:start"), url_focus = false, bmk_open = false,
    bmk = {}, hlink = nil, hurl = nil, msg = "ready", bhits = {}, uhit = nil
  }
  local TH, BH, SB, PAD = 28, 22, 10, 8
  c.G = {TH = TH, BH = BH, SB = SB, PAD = PAD}
  local function vrows(h) return math.max(1, (h - TH - BH - 8) // (16 * c.sc)) end
  local function stitle()
    c.title = (c.pg_title ~= "" and c.pg_title or c.url) .. " - cravgweb"
    if c.win then c.win.title = c.title c.win.fdirty = true end
  end
  local N = dofile("/apps/cw-nav")(W, c, UI, vrows, stitle)
  function c:reload() N.reload() end
  function c:go(u, nh, rt) N.go(u, nh, rt) end
  function c:back() N.back() end
  function c:apply(a)
    a = U.trim(a or "")
    if self.win then if self.win.icon then W.restore(self.win) else W.raise(self.win) W.focus_win(self.win) end end
    if a ~= "" then N.go(a) end
  end
  N.reload()

  local LBTNS = {
    {"<", function() N.back() end},
    {"Home", function() N.go(c.home) end},
    {"Bmk", function() c.bmk_open = not c.bmk_open end},
    {"Conf", function() W.run("cravgedit /etc/cravgwm/cravgweb.xml") end}
  }

  function c:resize(w, h) self.w, self.h = w, h self.top = U.clamp(self.top, 0, math.max(0, #self.lines - vrows(h))) end
  function c:tick()
    if not self.url_focus then return false end
    local b = (os.ms() // 500) % 2
    if b ~= self.blink then self.blink = b return true end
  end

  function c:draw(s, w, h)
    gfx.fill(0, 0, w, h, self.bg)
    gfx.fill(0, 0, w, TH, self.barbg)
    local bx = 4 self.bhits = {}
    for _, b in ipairs(LBTNS) do
      local bw = #b[1] * 8 + 10
      gfx.fill(bx, 4, bw, 20, (b[1] == "Bmk" and self.bmk_open) and self.acc or 0x32394e)
      gfx.text(bx + 5, 6, b[1], self.fg)
      self.bhits[#self.bhits + 1] = {bx, bw, b[2]}
      if b[1] == "Bmk" then self.bmk_x = bx end
      bx = bx + bw + 4
    end
    local gw, gx = 30, w - 34
    gfx.fill(gx, 4, gw, 20, self.acc)
    gfx.text(gx + 7, 6, "Go", 0xffffff)
    self.bhits[#self.bhits + 1] = {gx, gw, function() N.go(self.inp.t) end}
    local ux, uw = bx, math.max(40, gx - bx - 4)
    self.uhit = {ux, uw}
    UI.box(ux, 4, uw, 20, 0x10131a, self.url_focus and self.acc or 0x3b4258)
    UI.draw_input(self.inp, ux + 4, 6, uw - 8, self.fg, 1, self.acc)

    local sc, lh, cw, rows = self.sc, 16 * self.sc, 8 * self.sc, vrows(h)
    gfx.clip(0, TH, w - SB, h - TH - BH)
    for r = 1, rows do
      local ln = self.lines[self.top + r]
      if ln then
        local px, py = PAD, TH + 4 + (r - 1) * lh
        for _, seg in ipairs(ln) do
          local txt = seg.t or ""
          if txt ~= "" then
            local tw = #txt * cw
            local hov = seg.lk and seg.lk > 0 and seg.lk == self.hlink
            if hov then gfx.fill(px, py, tw, lh, self.acc, 110) end
            gfx.text(px, py, txt, hov and 0xffffff or N.color(seg), sc)
            if seg.lk and seg.lk > 0 then gfx.fill(px, py + lh - sc, tw, sc, hov and 0xffffff or self.c_lk) end
            px = px + tw
          end
        end
      end
    end
    gfx.clip()

    local eh = h - TH - BH
    gfx.fill(w - SB, TH, SB, eh, self.barbg)
    if #self.lines > rows then
      local sh = math.max(16, eh * rows // #self.lines)
      gfx.fill(w - SB + 2, TH + (eh - sh) * self.top // math.max(1, #self.lines - rows), SB - 4, sh, self.acc)
    end

    if self.bmk_open then
      local bw, bh = math.min(280, w - 16), math.min(#self.bmk * 22 + 8, eh - 8)
      local bx0, by0 = U.clamp(self.bmk_x or 40, 4, w - bw - SB - 4), TH + 2
      UI.box(bx0, by0, bw, bh, self.barbg, self.acc)
      self.bmk_rect = {bx0, by0, bw, bh}
      for i, bm in ipairs(self.bmk) do
        local ry = by0 + 4 + (i - 1) * 22
        if ry + 20 > by0 + bh then break end
        if self.bmk_hov == i then gfx.fill(bx0 + 2, ry, bw - 4, 20, self.acc) end
        gfx.text(bx0 + 8, ry + 2, U.fit(bm.name, bw - 16), self.fg)
      end
    end

    gfx.fill(0, h - BH, w, BH, self.barbg)
    local st = self.hurl or (self.pg_title .. " [" .. (self.top + 1) .. "/" .. math.max(1, #self.lines) .. "] " .. self.msg)
    gfx.text(6, h - BH + 3, U.fit(st, w - 12), self.hurl and self.c_lk or self.fg)
  end

  function c:key(k, m, ev)
    m = m or 0
    local b = ev and ev.base or k
    if b >= 65 and b <= 90 then b = b + 32 end
    if (m & 2) ~= 0 and (m & 12) == 0 and b == 108 then
      self.url_focus, self.bmk_open = true, false
      self.inp.s, self.inp.p = 0, #self.inp.t
      return true
    end
    if k == 27 then
      if self.bmk_open then self.bmk_open = false return true end
      if self.url_focus then self.url_focus = false return true end
      return false
    end
    if self.url_focus then
      if k == 10 then N.go(self.inp.t) return true end
      if UI.edit(self.inp, k, m, ev) then return true end
    end
    local maxt, pg = math.max(0, #self.lines - vrows(self.h)), math.max(1, vrows(self.h) - 2)
    if k == term.UP then self.top = math.max(0, self.top - 1) return true
    elseif k == term.DOWN then self.top = math.min(maxt, self.top + 1) return true
    elseif k == term.PGUP then self.top = math.max(0, self.top - pg) return true
    elseif k == term.PGDN or (not self.url_focus and k == 32) then self.top = math.min(maxt, self.top + pg) return true
    elseif k == term.HOME and not self.url_focus then self.top = 0 return true
    elseif k == term.END and not self.url_focus then self.top = maxt return true
    elseif k == 8 and not self.url_focus then N.back() return true end
    return false
  end

  function c:mouse(ev)
    if ev.t == "wheel" then
      self.top = U.clamp(self.top - (ev.wheel > 0 and 3 or -3), 0, math.max(0, #self.lines - vrows(self.h)))
      return true
    end
    if ev.t == "move" then
      local chg = false
      if self.bmk_open and self.bmk_rect then
        local r = self.bmk_rect
        local hov = U.inside(ev.x, ev.y, r[1], r[2] + 4, r[3], r[4] - 8) and ((ev.y - r[2] - 4) // 22 + 1) or nil
        if hov ~= self.bmk_hov then self.bmk_hov, chg = hov, true end
      end
      local lk = N.hit(ev.x, ev.y)
      if lk ~= self.hlink then self.hlink, self.hurl, chg = lk, lk and N.link_url(lk) or nil, true end
      return chg
    end
    if ev.t ~= "down" or ev.btn ~= 1 then return false end
    if self.bmk_open and self.bmk_rect then
      local r = self.bmk_rect
      if U.inside(ev.x, ev.y, r[1], r[2], r[3], r[4]) then
        local bm = self.bmk[(ev.y - r[2] - 4) // 22 + 1]
        self.bmk_open = false
        if bm then N.go(bm.url) end
        return true
      end
      self.bmk_open = false
    end
    if ev.y < TH then
      self.url_focus = false
      for _, h in ipairs(self.bhits or {}) do if ev.x >= h[1] and ev.x < h[1] + h[2] then h[3]() return true end end
      if self.uhit and ev.x >= self.uhit[1] and ev.x < self.uhit[1] + self.uhit[2] then
        self.url_focus, self.inp.s, self.inp.p = true, 0, #self.inp.t
      end
      return true
    end
    self.url_focus = false
    local lk = N.hit(ev.x, ev.y)
    if lk then
      local u = N.link_url(lk)
      if u and u ~= "" then N.go(N.resolve(self.url, u)) end
      return true
    end
    return true
  end

  N.go(U.trim(args or "") ~= "" and args or c.home, true)
  return c
end
return M
