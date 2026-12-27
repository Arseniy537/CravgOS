--lua
-- ccv-loop - Zoom-aware rendering, fast cursor, hit-testing, panning and main loop
return function(W)
  local U, C = W.u, W.cam
  local ARROW = {"X","XX","X.X","X..X","X...X","X....X","X.....X","X......X","X.......X","X........X","X.....XXXXX","X..X..X","X.X X..X","XX  X..X","X    X..X","     X..X","      X..X","      X..X","       XX"}

  function W.mkcursor()
    W.cur, W.cur_bg, W.cdrawn = gfx.surface(12, 19), gfx.surface(12, 19), false
    if not W.cur or not W.cur_bg then
      if W.cur then gfx.free(W.cur) W.cur = nil end
      if W.cur_bg then gfx.free(W.cur_bg) W.cur_bg = nil end
      return
    end
    gfx.target(W.cur)
    for y, row in ipairs(ARROW) do
      for x = 1, #row do
        local ch = row:sub(x, x)
        if ch == "X" then gfx.raw(x - 1, y - 1, 1, 1, 0xFF000000) elseif ch == "." then gfx.raw(x - 1, y - 1, 1, 1, 0xFFFFFFFF) end
      end
    end
    gfx.target(0)
  end

  function W.move(w, x, y) w.x, w.y = x, y W.dirty = true end
  function W.pick(sx, sy)
    if sy < C.hud_h then return nil, "HUD" end
    local wx, wy = C.s2w(sx, sy)
    for i = #W.wins, 1, -1 do
      local w = W.wins[i]
      if not w.kind and not w.closed and not w.icon then
        local fw, fh = W.fsize(w)
        if U.inside(wx, wy, w.x, w.y, fw, fh) then return w, W.deco.hit(w, wx - w.x, wy - w.y), wx - w.x, wy - w.y end
      end
    end
    return nil, "Root", wx, wy
  end

  local drag, cap = nil, nil
  local function client_mouse(w, ev, t, b)
    if not w or w.closed or not w.c or not w.c.mouse then return end
    local wx, wy = C.s2w(ev.x, ev.y)
    local bd, th = W.mets(w)
    local ok, res = pcall(w.c.mouse, w.c, {t = t, x = wx - w.x - bd, y = wy - w.y - bd - th, btn = b or 0, mods = ev.mods, wheel = ev.wheel})
    if ok and res then w.cdirty = true W.dirty = true end
  end

  local function on_key(ev)
    local k, m = ev.base or ev.key, ev.mods
    if k == 8 and m == 6 then W.quit = true return end
    if (m & 2) ~= 0 then
      if k == 61 or k == 43 then C.zoom_at(C.z + 15, W.sw // 2, (W.sh + C.hud_h) // 2) return end
      if k == 45 then C.zoom_at(C.z - 15, W.sw // 2, (W.sh + C.hud_h) // 2) return end
      if k == 48 then C.reset() return end
      if k == 102 or k == 70 then C.fit_all() return end
    end
    if (m & 4) ~= 0 then
      local ps = (80 * 100) // C.z
      if k == 259 then C.x = C.x - ps W.dirty = true return end
      if k == 260 then C.x = C.x + ps W.dirty = true return end
      if k == 257 then C.y = C.y - ps W.dirty = true return end
      if k == 258 then C.y = C.y + ps W.dirty = true return end
    end
    if (m & 8) ~= 0 and k == 10 then W.spawn("cravgterm") return end
    local f = W.focus
    if f and not f.closed and f.c and f.c.key then
      local ok, res = pcall(f.c.key, f.c, ev.key, m, ev)
      if ok and res then f.cdirty = true W.dirty = true end
    end
  end

  local function on_mouse(ev)
    W.mx, W.my = ev.x, ev.y
    if drag then
      if ev.up ~= 0 or ev.btn == 0 or (drag.w and drag.w.closed) then drag = nil return end
      if drag.k == "pan" then
        C.x = drag.cx - ((ev.x - drag.sx) * 100) // C.z
        C.y = drag.cy - ((ev.y - drag.sy) * 100) // C.z
        W.dirty = true
      elseif drag.k == "move" then
        local wx, wy = C.s2w(ev.x, ev.y)
        W.move(drag.w, wx - drag.ox, wy - drag.oy)
      end
      return
    end
    if ev.wheel ~= 0 then
      local w, ctx = W.pick(ev.x, ev.y)
      if ctx == "Root" or (ev.mods & 2) ~= 0 or not w then C.zoom_at(C.z + (ev.wheel > 0 and 15 or -15), ev.x, ev.y) return end
      if ctx == "Client" then client_mouse(w, ev, "wheel", 0) end
      return
    end
    if (ev.down & 6) ~= 0 then
      local w, ctx = W.pick(ev.x, ev.y)
      if (ev.down & 4) ~= 0 or ctx == "Root" or not w then drag = {k = "pan", sx = ev.x, sy = ev.y, cx = C.x, cy = C.y} return end
    end
    if (ev.down & 1) ~= 0 then
      if C.click_hud(ev.x, ev.y) then return end
      if (ev.mods & 4) ~= 0 then drag = {k = "pan", sx = ev.x, sy = ev.y, cx = C.x, cy = C.y} return end
      local w, ctx = W.pick(ev.x, ev.y)
      if not w then drag = {k = "pan", sx = ev.x, sy = ev.y, cx = C.x, cy = C.y} return end
      W.raise(w) W.focus_win(w)
      if ctx == "Close" then W.close(w) return end
      if ctx == "Iconify" then W.iconify(w) return end
      if ctx == "Maximize" then C.focus_win(w) return end
      if ctx == "Titlebar" or ctx == "Top" or ctx == "Frame" then
        local wx, wy = C.s2w(ev.x, ev.y)
        drag = {k = "move", w = w, ox = wx - w.x, oy = wy - w.y}
        return
      end
      if ctx == "Client" then cap = w client_mouse(w, ev, "down", 1) end
    elseif (ev.up & 1) ~= 0 then
      if cap then client_mouse(cap, ev, "up", 1) cap = nil end
    elseif ev.dx ~= 0 or ev.dy ~= 0 then
      local t = cap
      if not t then local w, ctx = W.pick(ev.x, ev.y) if ctx == "Client" then t = w end end
      if t then client_mouse(t, ev, "move", 0) end
    end
  end

  local function render()
    for _, w in ipairs(W.wins) do
      if not w.kind and not w.closed and not w.icon and (w.cdirty or w.fdirty) then
        if w.cdirty and w.c.draw and w.cs then
          gfx.target(w.cs) gfx.clip() pcall(w.c.draw, w.c, w.cs, w.cw, w.ch) gfx.target(0) gfx.clip()
        end
        w.cdirty = false
        if w.fs and w.cs then pcall(W.deco.draw, w) end
        w.fdirty = false
        W.dirty = true
      end
    end
    local mx, my = W.mx, W.my
    local has_cur = W.cur and W.cur_bg
    local need_cur = has_cur and (not W.cdrawn or mx ~= W.cmx or my ~= W.cmy)
    if not W.dirty then
      if not need_cur then return end
      local ox, oy = W.cmx, W.cmy
      gfx.target(0) gfx.clip()
      if W.cdrawn then gfx.blit(W.cur_bg, ox, oy) end
      gfx.target(W.cur_bg) gfx.clip() gfx.blit(0, 0, 0, nil, mx, my, 12, 19) gfx.target(0)
      gfx.blit(W.cur, mx, my, 255)
      if W.cdrawn then
        if math.abs(ox - mx) < 12 and math.abs(oy - my) < 19 then
          local fx, fy = math.min(ox, mx), math.min(oy, my)
          gfx.flip(fx, fy, math.max(ox, mx) + 12 - fx, math.max(oy, my) + 19 - fy)
        else gfx.flip(ox, oy, 12, 19) gfx.flip(mx, my, 12, 19) end
      else gfx.flip(mx, my, 12, 19) end
      W.cmx, W.cmy, W.cdrawn = mx, my, true
      return
    end
    W.dirty = false
    gfx.target(0) gfx.clip(0, 0, W.sw, W.sh)
    C.draw_grid()
    gfx.clip(0, C.hud_h, W.sw, W.sh - C.hud_h)
    for _, w in ipairs(W.wins) do
      if not w.kind and not w.closed and not w.icon and w.fs then
        local fw, fh = W.fsize(w)
        local sx, sy = C.w2s(w.x, w.y)
        local sw2, sh2 = math.max(8, (fw * C.z) // 100), math.max(8, (fh * C.z) // 100)
        if sx + sw2 > 0 and sx < W.sw and sy + sh2 > C.hud_h and sy < W.sh then
          if C.z == 100 then gfx.blit(w.fs, sx, sy) else gfx.scale(w.fs, sx, sy, sw2, sh2) end
        end
      end
    end
    gfx.clip(0, 0, W.sw, W.sh)
    C.draw_hud()
    C.draw_minimap()
    if #W.logs > 0 then
      local now, ly = os.ms(), C.hud_h + 4
      for _, l in ipairs(W.logs) do
        if now - l[2] < 10000 then gfx.fill(6, ly, #l[1] * 8 + 8, 16, 0x450a0a, 220) gfx.text(10, ly, l[1], 0xfca5a5) ly = ly + 18 end
      end
    end
    if has_cur then
      gfx.target(W.cur_bg) gfx.clip() gfx.blit(0, 0, 0, nil, mx, my, 12, 19) gfx.target(0)
      gfx.blit(W.cur, mx, my, 255)
      W.cmx, W.cmy, W.cdrawn = mx, my, true
    end
    gfx.flip(0, 0, W.sw, W.sh)
  end

  function W.ccv_run()
    local last = os.ms()
    while not W.quit do
      local ev, n = gfx.poll(), 0
      while ev and n < 64 do
        pcall(ev.type == "key" and on_key or on_mouse, ev)
        n = n + 1
        ev = gfx.poll()
      end
      local now = os.ms()
      local dt = now - last
      last = now
      for _, w in ipairs(W.wins) do
        if not w.kind and not w.closed and w.c and w.c.tick then
          local ok, chg = pcall(w.c.tick, w.c, dt)
          if ok and chg then w.cdirty = true W.dirty = true end
        end
      end
      if type(native) == "table" and native.take_launch then
        local lc = native.take_launch()
        if lc then W.run(lc) end
      end
      render()
    end
  end
end
