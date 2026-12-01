--lua
-- gly-be - GLYPHE backends for CravgOS: native cravgwm window (G.win) and term (G.run)
return function(G, S)
  local PAL = {
    [0] = 0x050810, 0x2244AA, 0x22AA44, 0x22AAAA, 0xCC3333, 0xAA33AA, 0xCC8833, 0xCCCCCC,
    0x667085, 0x5588FF, 0x55FF55, 0x66EEFF, 0xFF5555, 0xFF66FF, 0xFFDD55, 0xFFFFFF
  }
  local CHR, rbuf = S.CHR, {}

  local function min(a, b) return a < b and a or b end

  local function mapkey(k, ev)
    if k == term.LEFT then return "left"
    elseif k == term.RIGHT then return "right"
    elseif k == term.UP then return "up"
    elseif k == term.DOWN then return "down"
    elseif k == 32 then return "space"
    elseif k == 10 or k == 13 then return "enter"
    elseif k == 27 then return "esc"
    elseif k == 3 then return "quit" end
    local b = (ev and ev.base) or k
    if b >= 65 and b <= 90 then b = b + 32 end
    if b >= 97 and b <= 122 then return CHR[b] end
    return nil
  end

  function G.term_backend()
    local b = {}
    function b.open() term.clear() term.cursor(false) end
    function b.close() term.color(7, 0) term.clear() term.cursor(true) end
    function b.now() return os.ms() end
    function b.sleep(ms) if ms > 0 then os.sleep(ms) end end
    function b.poll()
      local keys = {}
      local k = term.key()
      while k do
        local nm = mapkey(k, nil)
        if nm then keys[#keys + 1] = nm end
        k = term.key()
      end
      return keys
    end
    function b.present(c_arr, o_arr, w, h)
      for y = 0, h - 1 do
        local base, x = y * w, 0
        while x < w do
          local c = o_arr[base + x]
          local x1 = x + 1
          while x1 < w and o_arr[base + x1] == c do x1 = x1 + 1 end
          local n = 0
          for px = x, x1 - 1 do n = n + 1 rbuf[n] = CHR[c_arr[base + px]] or " " end
          term.color(c, 0)
          term.put(x, y, table.concat(rbuf, "", 1, n))
          x = x1
        end
      end
    end
    return b
  end

  function G.win(W_wm, scene, opts)
    opts = opts or {}
    G.init({w = opts.w or 80, h = opts.h or 25, fps = opts.fps or 30, hold_ms = opts.hold_ms or 210})
    local sw, sh = S.W, S.H
    local gw, gh = sw * 8, sh * 16
    local c = {
      title = opts.title or "GLYPHE", class = opts.class or "glyphe",
      w = min(opts.winw or gw, W_wm.sw - 24), h = min(opts.winh or gh, W_wm.sh - 48),
      minw = 320, minh = 200, kq = {}, surf = nil
    }
    local frame_ms = 1000 // G.fps
    local last = os.ms()
    S.running = true
    S.held, S.pressed = {}, {}
    G.switch(scene, opts.arg)
    G.clear()
    if G.scene.draw then G.scene.draw() end

    local function draw_cells()
      local ch, co = S.ch, S.co
      gfx.fill(0, 0, gw, gh, PAL[0])
      for y = 0, sh - 1 do
        local base, x = y * sw, 0
        while x < sw do
          if ch[base + x] == 32 then x = x + 1
          else
            local col = co[base + x]
            local x1, n = x + 1, 0
            while x1 < sw and (ch[base + x1] == 32 or co[base + x1] == col) do x1 = x1 + 1 end
            for px = x, x1 - 1 do n = n + 1 rbuf[n] = CHR[ch[base + px]] or " " end
            gfx.text(x * 8, y * 16, table.concat(rbuf, "", 1, n), PAL[col] or 0xCCCCCC)
            x = x1
          end
        end
      end
    end

    function c:key(k, m, ev)
      local nm = mapkey(k, ev)
      if nm then self.kq[#self.kq + 1] = nm end
      return true
    end

    function c:tick()
      if not S.running then if self.win then W_wm.close(self.win) end return false end
      local t = os.ms()
      if t - last < frame_ms then return false end
      S.now_ms = t
      G.time = t
      local p = {}
      S.pressed = p
      local kq, h = self.kq, S.held
      for i = 1, #kq do
        local k = kq[i]
        if k == "quit" then S.running = false end
        h[k] = t
        p[k] = true
        kq[i] = nil
      end
      G.dt = min(t - last, 50)
      last = t
      if not S.running then if self.win then W_wm.close(self.win) end return false end
      local sc = G.scene
      if sc and sc.update then sc.update(G.dt) end
      if not S.running then if self.win then W_wm.close(self.win) end return false end
      sc = G.scene
      G.clear()
      if sc and sc.draw then sc.draw() end
      return true
    end

    function c:resize(w, h) self.w, self.h = w, h end

    function c:draw(s, w, h)
      if w == gw and h == gh then draw_cells() return end
      if not self.surf then self.surf = gfx.surface(gw, gh) end
      if self.surf then
        gfx.target(self.surf) draw_cells() gfx.target(s) gfx.scale(self.surf, 0, 0, w, h)
      else gfx.fill(0, 0, w, h, PAL[0]) draw_cells() end
    end

    function c:close()
      S.running = false
      if self.surf then gfx.free(self.surf) self.surf = nil end
    end
    return c
  end

  function G.run(scene, arg)
    local B = S.B or G.term_backend()
    S.running = true
    S.held, S.pressed = {}, {}
    B.open()
    local ok, err = pcall(function()
      G.switch(scene, arg)
      local frame_ms = 1000 // G.fps
      local last = B.now()
      while S.running do
        local t = B.now()
        S.now_ms = t
        G.time = t
        local p = {}
        S.pressed = p
        local h = S.held
        for _, k in ipairs(B.poll()) do
          if k == "quit" then S.running = false end
          h[k] = t
          p[k] = true
        end
        G.dt = min(t - last, 50)
        last = t
        local sc = G.scene
        if sc and sc.update then sc.update(G.dt) end
        sc = G.scene
        G.clear()
        if sc and sc.draw then sc.draw() end
        B.present(S.ch, S.co, S.W, S.H)
        local spent = B.now() - t
        if spent < frame_ms then B.sleep(frame_ms - spent) end
      end
    end)
    B.close()
    if not ok then print(err) end
  end
end
