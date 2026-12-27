--lua
-- ccv-cam - Infinite 2D camera, blueprint grid, zoom HUD bar and live minimap (module of cravgcanvas)
return function(W)
  local U = W.u
  local HUD_H = 28
  local MM_W, MM_H = 172, 114
  local C = {x = -40, y = -20, z = 100, hud_h = HUD_H, hits = {}, mm = nil}
  W.cam = C

  function C.w2s(wx, wy)
    return (wx - C.x) * C.z // 100, HUD_H + ((wy - C.y) * C.z // 100)
  end
  function C.s2w(sx, sy)
    return C.x + (sx * 100) // C.z, C.y + ((sy - HUD_H) * 100) // C.z
  end
  function C.zoom_at(nz, psx, psy)
    nz = U.clamp(nz, 25, 200)
    if nz == C.z then return end
    local wx, wy = C.s2w(psx, psy)
    C.z = nz
    C.x = wx - (psx * 100) // C.z
    C.y = wy - ((psy - HUD_H) * 100) // C.z
    W.dirty = true
  end
  function C.reset()
    C.x, C.y, C.z = -20, -10, 100
    W.dirty = true
  end
  function C.focus_win(w)
    if not w or w.kind then return end
    local fw, fh = W.fsize(w)
    local vw, vh = (W.sw * 100) // C.z, ((W.sh - HUD_H) * 100) // C.z
    C.x = w.x + fw // 2 - vw // 2
    C.y = w.y + fh // 2 - vh // 2
    W.dirty = true
  end
  function C.fit_all()
    local x1, y1, x2, y2
    for _, w in ipairs(W.wins) do
      if not w.kind and not w.closed and not w.icon then
        local fw, fh = W.fsize(w)
        x1 = x1 and math.min(x1, w.x) or w.x
        y1 = y1 and math.min(y1, w.y) or w.y
        x2 = x2 and math.max(x2, w.x + fw) or (w.x + fw)
        y2 = y2 and math.max(y2, w.y + fh) or (w.y + fh)
      end
    end
    if not x1 then C.reset() return end
    local bw, bh = math.max(200, x2 - x1 + 100), math.max(150, y2 - y1 + 100)
    local zx = (W.sw * 100) // bw
    local zy = ((W.sh - HUD_H) * 100) // bh
    C.z = U.clamp(math.min(zx, zy), 25, 115)
    local vw, vh = (W.sw * 100) // C.z, ((W.sh - HUD_H) * 100) // C.z
    C.x = (x1 + x2) // 2 - vw // 2
    C.y = (y1 + y2) // 2 - vh // 2
    W.dirty = true
  end

  function C.draw_grid()
    gfx.fill(0, HUD_H, W.sw, W.sh - HUD_H, 0x0b1120)
    local step = C.z >= 65 and 100 or 200
    local major = 400
    local wx0, wy0 = C.s2w(0, HUD_H)
    local wx1, wy1 = C.s2w(W.sw, W.sh)
    local gx = (wx0 // step) * step
    while gx <= wx1 do
      local sx = (gx - C.x) * C.z // 100
      if sx >= 0 and sx < W.sw then
        local col = gx == 0 and 0x2b4c7e or (gx % major == 0 and 0x162238 or 0x101a2e)
        gfx.fill(sx, HUD_H, 1, W.sh - HUD_H, col)
      end
      gx = gx + step
    end
    local gy = (wy0 // step) * step
    while gy <= wy1 do
      local sy = HUD_H + ((gy - C.y) * C.z // 100)
      if sy >= HUD_H and sy < W.sh then
        local col = gy == 0 and 0x2b4c7e or (gy % major == 0 and 0x162238 or 0x101a2e)
        gfx.fill(0, sy, W.sw, 1, col)
      end
      gy = gy + step
    end
    local ox, oy = C.w2s(0, 0)
    if ox >= 0 and ox < W.sw - 40 and oy >= HUD_H and oy < W.sh - 16 then
      gfx.text(ox + 4, oy + 2, "(0,0)", 0x3b6096)
    end
  end

  local function hbtn(x, y, bw, lbl, bg, fn)
    gfx.fill(x, y, bw, 20, bg)
    local tw = gfx.textw and gfx.textw(lbl, 1) or (#lbl * 8)
    gfx.text(x + (bw - tw) // 2, y + 2, lbl, 0xffffff)
    C.hits[#C.hits + 1] = {x, y, bw, 20, fn}
    return x + bw + 4
  end

  function C.draw_hud()
    C.hits = {}
    gfx.fill(0, 0, W.sw, HUD_H, 0x131b2e)
    gfx.fill(0, HUD_H - 1, W.sw, 1, 0x2a5caa)
    local x = 6
    gfx.text(x, 6, "CANVAS", 0x38bdf8)
    x = x + 56
    x = hbtn(x, 4, 48, "Apps", 0x1e3a5f, function() W.run("cravgnative /bin/cravgstore.elf") end)
    x = hbtn(x, 4, 46, "Term", 0x1e3a5f, function() W.spawn("cravgterm") end)
    x = hbtn(x, 4, 40, "Web",  0x1e3a5f, function() W.run("cravgnative /bin/liteweb.elf") end)
    x = hbtn(x, 4, 52, "Files",0x1e3a5f, function() W.spawn("cravgfm") end)
    x = hbtn(x, 4, 44, "Edit", 0x1e3a5f, function() W.spawn("cravgedit") end)
    x = hbtn(x, 4, 50, "Paint",0x1e3a5f, function() W.spawn("cravgpaint") end)
    x = hbtn(x, 4, 46, "Conf", 0x1e3a5f, function() W.spawn("cravgconf") end)

    -- Правая зона: управление зумом, фит, координаты и выход
    local rx = W.sw - 340
    rx = hbtn(rx, 4, 24, "-", 0x26344d, function() C.zoom_at(C.z - 15, W.sw // 2, (W.sh + HUD_H) // 2) end)
    rx = hbtn(rx, 4, 48, tostring(C.z) .. "%", 0x2a5caa, function() C.zoom_at(100, W.sw // 2, (W.sh + HUD_H) // 2) end)
    rx = hbtn(rx, 4, 24, "+", 0x26344d, function() C.zoom_at(C.z + 15, W.sw // 2, (W.sh + HUD_H) // 2) end)
    rx = hbtn(rx, 4, 38, "Fit", 0x1f4e5f, function() C.fit_all() end)
    rx = hbtn(rx, 4, 42, "0,0", 0x26344d, function() C.reset() end)
    local coord = tostring(C.x) .. "," .. tostring(C.y)
    gfx.text(rx + 2, 6, U.fit(coord, 88), 0x94a3b8)
    hbtn(W.sw - 48, 4, 42, "Exit", 0x7f1d1d, function() W.quit = true end)
  end

  function C.draw_minimap()
    local mx0, my0 = W.sw - MM_W - 10, W.sh - MM_H - 10
    local vw, vh = (W.sw * 100) // C.z, ((W.sh - HUD_H) * 100) // C.z
    local bx1, by1, bx2, by2 = C.x, C.y, C.x + vw, C.y + vh
    for _, w in ipairs(W.wins) do
      if not w.kind and not w.closed and not w.icon then
        local fw, fh = W.fsize(w)
        bx1, by1 = math.min(bx1, w.x), math.min(by1, w.y)
        bx2, by2 = math.max(bx2, w.x + fw), math.max(by2, w.y + fh)
      end
    end
    bx1, by1, bx2, by2 = bx1 - 150, by1 - 150, bx2 + 150, by2 + 150
    local bw, bh = math.max(1, bx2 - bx1), math.max(1, by2 - by1)
    C.mm = {x = mx0, y = my0, w = MM_W, h = MM_H, bx1 = bx1, by1 = by1, bw = bw, bh = bh}

    gfx.fill(mx0, my0, MM_W, MM_H, 0x0d1424, 225)
    gfx.fill(mx0, my0, MM_W, 1, 0x2a5caa)
    gfx.fill(mx0, my0 + MM_H - 1, MM_W, 1, 0x2a5caa)
    gfx.fill(mx0, my0, 1, MM_H, 0x2a5caa)
    gfx.fill(mx0 + MM_W - 1, my0, 1, MM_H, 0x2a5caa)
    gfx.text(mx0 + 4, my0 + 2, "MINIMAP", 0x64748b)

    local pad = 16
    local iw, ih = MM_W - 8, MM_H - pad - 4
    for _, w in ipairs(W.wins) do
      if not w.kind and not w.closed and not w.icon then
        local fw, fh = W.fsize(w)
        local rx = mx0 + 4 + ((w.x - bx1) * iw) // bw
        local ry = my0 + pad + ((w.y - by1) * ih) // bh
        local rw = math.max(4, (fw * iw) // bw)
        local rh = math.max(3, (fh * ih) // bh)
        gfx.fill(rx, ry, rw, rh, w == W.focus and 0x38bdf8 or 0x2563eb, 210)
      end
    end
    local vx = mx0 + 4 + ((C.x - bx1) * iw) // bw
    local vy = my0 + pad + ((C.y - by1) * ih) // bh
    local vrw = math.max(6, (vw * iw) // bw)
    local vrh = math.max(4, (vh * ih) // bh)
    gfx.fill(vx, vy, vrw, 1, 0xfacc15)
    gfx.fill(vx, vy + vrh - 1, vrw, 1, 0xfacc15)
    gfx.fill(vx, vy, 1, vrh, 0xfacc15)
    gfx.fill(vx + vrw - 1, vy, 1, vrh, 0xfacc15)
  end

  function C.click_hud(sx, sy)
    if sy < HUD_H then
      for _, h in ipairs(C.hits) do
        if U.inside(sx, sy, h[1], h[2], h[3], h[4]) then h[5]() return true end
      end
      return true
    end
    local m = C.mm
    if m and U.inside(sx, sy, m.x, m.y, m.w, m.h) then
      local wx = m.bx1 + ((sx - m.x - 4) * m.bw) // math.max(1, m.w - 8)
      local wy = m.by1 + ((sy - m.y - 16) * m.bh) // math.max(1, m.h - 20)
      local vw, vh = (W.sw * 100) // C.z, ((W.sh - HUD_H) * 100) // C.z
      C.x, C.y = wx - vw // 2, wy - vh // 2
      W.dirty = true
      return true
    end
    return false
  end
end
