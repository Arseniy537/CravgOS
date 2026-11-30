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
    lines = {}, links = {}, imgs = {}, hist = {}, top = 0, sc = 1,
    inp = UI.input("about:start"), url_focus = false, bmk_open = false,
    bmk = {}, hlink = nil, hurl = nil, msg = "ready", bhits = {}, uhit = nil
  }
  local TH, BH, SB, PAD = 28, 22, 10, 8
  c.G = {TH = TH, BH = BH, SB = SB, PAD = PAD}
  local function vrows(h) return math.max(1, (h - TH - BH - 8) // (16 * c.sc)) end
  local function stitle()
    local p = c.loading and "Loading " or ""
    c.title = p .. (c.pg_title ~= "" and c.pg_title or c.url) .. " - cravgweb"
    if c.win then c.win.title = c.title c.win.fdirty = true end
  end
  local N = dofile("/apps/cw-nav")(W, c, UI, vrows, stitle)
  local D = dofile("/apps/cw-draw")(W, c, UI, N, vrows)
  function c:reload() N.reload() end
  function c:go(u, nh, rt) N.go(u, nh, rt) end
  function c:back() N.back() end
  function c:close() if self.loading and web and web.stop then pcall(web.stop) end N.free_imgs() end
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
    local chg = false
    if self.loading and N.step() then chg = true end
    if self.url_focus then
      local b = (os.ms() // 500) % 2
      if b ~= self.blink then self.blink, chg = b, true end
    end
    return chg
  end
  function c:draw(s, w, h) D.draw(s, w, h, LBTNS) end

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
      if self.loading then N.stop() return true end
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
