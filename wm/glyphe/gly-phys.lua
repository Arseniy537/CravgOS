--lua
-- gly-phys - GLYPHE tilemap and AABB fixed-point physics (1000 units = 1 tile)
return function(G, S)
  local CHR, ch, co = S.CHR, S.ch, S.co
  local function abs(x) return x < 0 and -x or x end
  local function min(a, b) return a < b and a or b end
  local function max(a, b) return a > b and a or b end

  local Map = {}
  Map.__index = Map

  function G.tilemap(rows, legend)
    local lg = {}
    if legend then
      for k, v in pairs(legend) do
        local kb = type(k) == "number" and k or k:byte(1)
        local gb = v.gb or (v.glyph and v.glyph:byte(1)) or kb
        lg[kb] = {gb = gb, color = v.color or 7, solid = v.solid == true, bullet = v.bullet == true}
      end
    end
    local w = 0
    for y = 1, #rows do w = max(w, #rows[y]) end
    return setmetatable({w = w, h = #rows, rows = rows, ov = {}, legend = lg}, Map)
  end

  function Map:getb(tx, ty)
    if tx < 0 or tx >= self.w or ty < 0 or ty >= self.h then return 32 end
    local v = self.ov[ty * self.w + tx]
    if v then return v end
    local r = self.rows[ty + 1]
    return r and r:byte(tx + 1) or 32
  end

  function Map:get(tx, ty)
    return CHR[self:getb(tx, ty)] or " "
  end

  function Map:set(tx, ty, c)
    if tx >= 0 and tx < self.w and ty >= 0 and ty < self.h then
      self.ov[ty * self.w + tx] = type(c) == "number" and c or c:byte(1)
    end
  end

  function Map:solid(tx, ty)
    if tx < 0 or tx >= self.w then return true end
    local t = self.legend[self:getb(tx, ty)]
    return t ~= nil and t.solid
  end

  function Map:bullet(tx, ty)
    if tx < 0 or tx >= self.w or ty < 0 or ty >= self.h then return true end
    local t = self.legend[self:getb(tx, ty)]
    return t ~= nil and t.bullet
  end

  function Map:draw()
    local cx, cy = G.cam.x // 1000, G.cam.y // 1000
    local leg, ov, mw, mh, sw, sh = self.legend, self.ov, self.w, self.h, S.W, S.H
    for sy = 0, sh - 1 do
      local ty = sy + cy
      if ty >= 0 and ty < mh then
        local row, base, rbase = self.rows[ty + 1], sy * sw, ty * mw
        for sx = 0, sw - 1 do
          local tx = sx + cx
          if tx >= 0 and tx < mw then
            local b = ov[rbase + tx] or row:byte(tx + 1)
            if b and b ~= 32 then
              local t = leg[b]
              if t then ch[base + sx] = t.gb co[base + sx] = t.color
              else ch[base + sx] = b co[base + sx] = 7 end
            end
          end
        end
      end
    end
  end

  function G.body(t)
    t.vx, t.vy, t.on_ground = t.vx or 0, t.vy or 0, false
    return t
  end

  function G.overlap(a, b)
    return a.x < b.x + b.w and b.x < a.x + a.w and a.y < b.y + b.h and b.y < a.y + a.h
  end

  local function hits(map, x, y, w, h)
    local tx0, tx1 = x // 1000, (x + w - 1) // 1000
    local ty0, ty1 = y // 1000, (y + h - 1) // 1000
    for ty = ty0, ty1 do
      for tx = tx0, tx1 do if map:solid(tx, ty) then return true end end
    end
    return false
  end

  function G.step_body(b, map, dt)
    b.vy = min(b.vy + (b.gravity or G.gravity) * dt // 1000, G.maxfall)
    b.on_ground, b.hit_x, b.bonk = false, false, nil
    local stepmax = max(abs(b.vx), abs(b.vy)) * dt // 1000
    local n = max(1, (stepmax + 399) // 400)
    local sdt = dt // n
    local rem = dt - sdt * n
    for i = 1, n do
      local u = sdt + (i == 1 and rem or 0)
      b.x = b.x + b.vx * u // 1000
      if map and hits(map, b.x, b.y, b.w, b.h) then
        if b.vx > 0 then b.x = ((b.x + b.w - 1) // 1000) * 1000 - b.w
        else b.x = (b.x // 1000 + 1) * 1000 end
        b.vx, b.hit_x = 0, true
      end
      b.y = b.y + b.vy * u // 1000
      if map and hits(map, b.x, b.y, b.w, b.h) then
        if b.vy > 0 then
          b.y = ((b.y + b.h - 1) // 1000) * 1000 - b.h
          b.on_ground = true
        else
          local ty, best, bd = b.y // 1000, nil, 1000000000
          for tx = b.x // 1000, (b.x + b.w - 1) // 1000 do
            if map:solid(tx, ty) then
              local d = abs(tx * 1000 + 500 - (b.x + b.w // 2))
              if d < bd then best, bd = tx, d end
            end
          end
          b.y = (ty + 1) * 1000
          if best then b.bonk = {best, ty} end
        end
        b.vy = 0
      end
    end
  end
end
