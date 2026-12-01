--lua
--needs cravgwm
-- cravgtask - Task Manager, Performance & Freeze/Spike Tracer. Config: none
local M = {single = true}

function M.new(W, args)
  local U = W.u
  local UI = dofile("/apps/ctk-ui")
  local fhist, lhist = {}, {}
  for i = 1, 50 do fhist[i], lhist[i] = 0, 0 end

  local c = {
    title = "Task Manager - cravgtask", class = "cravgtask",
    w = math.min(640, W.sw - 24), h = math.min(440, W.sh - 44), minw = 480, minh = 300,
    bg = 0x161922, bar = 0x202534, card = 0x1c202d, bd = 0x2f374d,
    fg = 0xe0e6f0, dim = 0x7a849e, acc = 0x2a5caa,
    ok = 0x38c172, warn = 0xffd166, bad = 0xff5555, cyan = 0x66ccff,
    tab = "over", fhist = fhist, lhist = lhist, fidx = 0,
    perf = {}, evs = {}, last_sample = 0,
    stop = 0, ssel = 1, wtop = 0, wsel = 1,
    msg = "1-3:Tab  G:GC  D:Dump AI Log  C:Clear", hits = {}
  }

  local function set_tab(t)
    local a = U.trim(t or ""):lower()
    if a == "spikes" or a == "freezes" then c.tab = "spikes"
    elseif a == "windows" or a == "wins" or a == "tasks" then c.tab = "wins"
    elseif a == "over" or a == "overview" then c.tab = "over" end
  end
  set_tab(args)

  local function sample()
    c.perf = os.perf and os.perf() or {}
    local sc = c.perf.spike_count or 0
    if sc ~= c.ev_sc or c.tab == "spikes" or not c.evs then
      c.evs = os.perf_events and os.perf_events() or {}
      c.ev_sc = sc
    end
    c.fidx = (c.fidx % 50) + 1
    fhist[c.fidx] = c.perf.frame_ms or 0
    lhist[c.fidx] = c.perf.lua_used or 0
    c.last_sample = os.ms()
  end

  local function do_gc()
    local b = os.perf and (os.perf().lua_used or 0) or 0
    collectgarbage()
    sample()
    local a = c.perf.lua_used or 0
    c.msg = string.format("GC: %d -> %d KiB (freed %d KiB)", b, a, math.max(0, b - a))
  end

  local function do_dump()
    if os.perf_dump then
      os.perf_dump(true)
      c.msg = "dumped /home/perf.log + COM1 serial"
    elseif fs and fs.write then
      local p = c.perf
      local s = string.format("PERF ms=%d fps=%d lua=%d/%dK gfx=%d/%dK\n",
        os.ms(), p.fps or 0, p.lua_used or 0, p.lua_max or 2560, p.gfx_used or 0, p.gfx_total or 0)
      fs.write("/home/perf.log", s)
      c.msg = "wrote /home/perf.log"
    end
  end

  local function do_clear()
    if os.perf_clear then os.perf_clear() elseif os.perf_reset then os.perf_reset() end
    for i = 1, 50 do fhist[i], lhist[i] = 0, 0 end
    c.stop, c.ssel = 0, 1
    sample()
    c.msg = "cleared spike log & peak counters"
  end

  local function focus_sel()
    local w = W.wins[c.wsel]
    if not w then return end
    if w.kind == "desktop" or w.kind == "dock" then
      c.msg = "cannot focus " .. w.kind
      return
    end
    if w.icon then W.restore(w) else W.raise(w) W.focus_win(w) end
    c.msg = "focused #" .. (w.id or 0) .. " " .. (w.title or "")
  end

  local function kill_sel()
    local w = W.wins[c.wsel]
    if not w then return end
    if w.kind then
      c.msg = "protected " .. w.kind .. " window"
      return
    end
    local wid, wt = w.id or 0, w.title or "?"
    W.close(w)
    c.wsel = U.clamp(c.wsel, 1, math.max(1, #W.wins))
    c.msg = "closed #" .. wid .. " " .. wt
  end

  c.act = {
    sample = sample, gc = do_gc, dump = do_dump, clear = do_clear,
    focus = focus_sel, kill = kill_sel
  }

  sample()

  function c:apply(a)
    set_tab(a)
    sample()
    if self.win then
      if self.win.icon then W.restore(self.win) else W.raise(self.win) W.focus_win(self.win) end
    end
    self.cdirty = true
  end

  function c:resize(w, h)
    self.w, self.h = w, h
    self.stop = math.max(0, math.min(self.stop, math.max(0, #self.evs - 1)))
    self.wtop = math.max(0, math.min(self.wtop, math.max(0, #W.wins - 1)))
  end

  function c:tick(dt)
    local now = os.ms()
    if now - self.last_sample >= 250 then
      sample()
      return true
    end
    return false
  end

  function c:draw(s, w, h)
    UI.draw(self, W, w, h)
  end

  function c:key(k, m, ev)
    if k == 49 then self.tab = "over" return true
    elseif k == 50 then self.tab = "spikes" sample() return true
    elseif k == 51 then self.tab = "wins" return true
    elseif k == 9 then
      self.tab = self.tab == "over" and "spikes" or (self.tab == "spikes" and "wins" or "over")
      if self.tab == "spikes" then sample() end
      return true
    elseif k == 103 or k == 71 then do_gc() return true
    elseif k == 100 or k == 68 then do_dump() return true
    elseif k == 99 or k == 67 then do_clear() return true
    end
    if self.tab == "spikes" then
      local n = #self.evs
      local rows = UI.srows(self.h)
      if k == term.UP then self.ssel = math.max(1, self.ssel - 1)
      elseif k == term.DOWN then self.ssel = math.min(math.max(1, n), self.ssel + 1)
      elseif k == term.PGUP then self.ssel = math.max(1, self.ssel - rows)
      elseif k == term.PGDN then self.ssel = math.min(math.max(1, n), self.ssel + rows)
      else return false end
      if self.ssel <= self.stop then self.stop = math.max(0, self.ssel - 1)
      elseif self.ssel > self.stop + rows then self.stop = math.max(0, self.ssel - rows) end
      return true
    elseif self.tab == "wins" then
      local n = #W.wins
      local rows = UI.wrows(self.h)
      if k == term.UP then self.wsel = math.max(1, self.wsel - 1)
      elseif k == term.DOWN then self.wsel = math.min(math.max(1, n), self.wsel + 1)
      elseif k == term.PGUP then self.wsel = math.max(1, self.wsel - rows)
      elseif k == term.PGDN then self.wsel = math.min(math.max(1, n), self.wsel + rows)
      elseif k == 10 then focus_sel() return true
      elseif k == term.DEL then kill_sel() return true
      else return false end
      if self.wsel <= self.wtop then self.wtop = math.max(0, self.wsel - 1)
      elseif self.wsel > self.wtop + rows then self.wtop = math.max(0, self.wsel - rows) end
      return true
    end
    return false
  end

  function c:mouse(ev)
    if ev.t == "wheel" then
      local d = ev.wheel > 0 and -2 or 2
      if self.tab == "spikes" then
        self.stop = U.clamp(self.stop + d, 0, math.max(0, #self.evs - UI.srows(self.h)))
        return true
      elseif self.tab == "wins" then
        self.wtop = U.clamp(self.wtop + d, 0, math.max(0, #W.wins - UI.wrows(self.h)))
        return true
      end
      return false
    end
    if ev.t ~= "down" or ev.btn ~= 1 then return false end
    for i = 1, self.nhits or 0 do
      local h = self.hits[i]
      if U.inside(ev.x, ev.y, h[1], h[2], h[3], h[4]) then h[5]() return true end
    end
    return false
  end

  return c
end

return M
