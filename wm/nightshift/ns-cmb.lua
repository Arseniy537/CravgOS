--lua
-- ns-cmb - NIGHTSHIFT geometry, LOS, combat, bullets and doors (module of nightshift)
return function(G, L, st)
  local C = {}
  local WEP, OCT = L.WEAPONS, L.OCT_GLYPH
  local function abs(x) return x < 0 and -x or x end
  local function min(a, b) return a < b and a or b end
  local function max(a, b) return a > b and a or b end
  local function rand(a, b) return math.random(a, b) end
  local function oct(a) return ((a + 2) & 31) // 4 end
  C.oct = oct

  local function vdist(ax, ay, bx, by)
    local dx, dy = (bx - ax) // 2, by - ay
    return G.isqrt(dx * dx + dy * dy)
  end
  local function vang(ax, ay, bx, by) return G.atan32(by - ay, (bx - ax) // 2) end
  C.vdist, C.vang = vdist, vang

  local function los(x0, y0, x1, y1)
    local dx, dy = x1 - x0, y1 - y0
    local n = max(1, (max(abs(dx), abs(dy)) + 499) // 500)
    local map = st.map
    for i = 1, n - 1 do
      if map:bullet((x0 + dx * i // n) // 1000, (y0 + dy * i // n) // 1000) then return false end
    end
    return true
  end
  C.los = los

  local function popup(x, y, txt, c) st.popups[#st.popups + 1] = {x=x, y=y, txt=txt, t=900, c=c or 14} end
  local function spark(x, y, c, t, ch) st.particles[#st.particles + 1] = {x=x, y=y, t=t or 120, ch=ch or "*", c=c or 14} end
  local function decal(x, y, ch, c)
    local tx, ty = x // 1000, y // 1000
    if st.map:solid(tx, ty) then return end
    local dc = st.decals
    dc[#dc + 1] = {x=tx, y=ty, ch=ch, c=c}
    if #dc > 300 then table.remove(dc, 1) end
  end
  C.spark, C.decal = spark, decal

  function C.bullet(list, x, y, ang, speed, color, life)
    list[#list + 1] = {
      x=x, y=y, vx=G.cos32(ang) * 2 * speed // 1000, vy=G.sin32(ang) * speed // 1000,
      g=OCT[oct(ang)], c=color, life=life or 1400
    }
  end

  function C.drop_item(x, y, wp, ammo)
    if wp ~= "fists" then st.items[#st.items + 1] = {x=x, y=y, wp=wp, ammo=ammo or 0} end
  end

  function C.kill_player()
    local P = st.P
    if P.dead then return end
    P.dead = true
    for _ = 1, 8 do decal(P.x + rand(-2, 3) * 1000, P.y + rand(-1, 1) * 1000, "%", 4) end
    decal(P.x, P.y, "x", 12) decal(P.x + 1000, P.y, "%", 4)
  end

  function C.kill_enemy(e, style)
    local en = st.enemies
    for i = #en, 1, -1 do if en[i] == e then table.remove(en, i) end end
    st.kills = st.kills + 1
    st.combo = st.combo_t > 0 and (st.combo + 1) or 1
    st.combo_t = 3000
    st.max_combo = max(st.max_combo, st.combo)
    local base = (style == "gun") and 100 or (style == "exec" and 200 or 150)
    local pts = base * min(st.combo, 9)
    st.score = st.score + pts
    popup(e.x, e.y - 1000, "+" .. pts .. (st.combo > 1 and (" x" .. st.combo) or ""), st.combo > 2 and 13 or 14)
    for _ = 1, 7 do decal(e.x + rand(-2, 3) * 1000, e.y + rand(-1, 1) * 1000, rand(0, 1) == 0 and "%" or ";", 4) end
    decal(e.x, e.y, "x", 12) decal(e.x + 1000, e.y, "%", 4)
    local W = WEP[e.wp]
    C.drop_item(e.x, e.y, e.wp, W.ammo and rand(3, 7) or 0)
    local cx, cy = e.x + 1000, e.y + 500
    for _, o in ipairs(en) do
      if not o.alert and vdist(cx, cy, o.x + 1000, o.y + 500) < 18000 and los(cx, cy, o.x + 1000, o.y + 500) then
        o.alert = true o.react = 400
      end
    end
  end

  function C.noise(r)
    local P = st.P
    local cx, cy = P.x + 1000, P.y + 500
    for _, e in ipairs(st.enemies) do
      if not e.alert and vdist(cx, cy, e.x + 1000, e.y + 500) < r then e.alert = true e.react = 300 end
    end
  end

  function C.assisted_angle()
    local P = st.P
    local cx, cy = P.x + 1000, P.y + 500
    local best, bd = nil, 5
    for _, e in ipairs(st.enemies) do
      local ex, ey = e.x + 1000, e.y + 500
      if vdist(cx, cy, ex, ey) < 32000 then
        local a = vang(cx, cy, ex, ey)
        local df = abs(G.angdiff32(a, P.aim))
        if df < bd and los(cx, cy, ex, ey) then best, bd = a, df end
      end
    end
    return best or P.aim
  end

  function C.player_shot(ang)
    local P = st.P
    local W = WEP[P.weapon]
    local cx, cy = P.x + 1000, P.y + 500
    if W.pellets then
      for i = -2, 2 do C.bullet(st.bullets, cx, cy, (ang + i) & 31, W.speed, 14, 550) end
    else
      local jit = (P.weapon == "smg") and rand(-1, 1) or 0
      C.bullet(st.bullets, cx, cy, (ang + jit) & 31, W.speed, 14)
    end
    spark(cx + G.cos32(ang) * 4, cy + G.sin32(ang) * 2, 15, 60)
    P.ammo = P.ammo - 1
  end

  function C.player_attack()
    if st.cd > 0 then return end
    local P = st.P
    local W = WEP[P.weapon]
    local ang = C.assisted_angle()
    P.aim = ang
    local cx, cy = P.x + 1000, P.y + 500
    if W.melee then
      st.cd = W.cd
      spark(cx + G.cos32(ang) * W.reach * 12 // 10000, cy + G.sin32(ang) * W.reach * 6 // 10000, 15, 120, OCT[(oct(ang) + 2) & 7])
      local en = st.enemies
      for i = #en, 1, -1 do
        local e = en[i]
        local ex, ey = e.x + 1000, e.y + 500
        if vdist(cx, cy, ex, ey) <= W.reach and abs(G.angdiff32(vang(cx, cy, ex, ey), ang)) <= 6 and los(cx, cy, ex, ey) then
          if P.weapon == "fists" then
            if e.stun > 0 then C.kill_enemy(e, "exec")
            else e.stun = 2500 e.alert = true e.burst = 0 spark(ex, ey, 15, 200, "!") end
          else C.kill_enemy(e, "melee") end
        end
      end
    else
      if P.ammo <= 0 then st.cd = 250 spark(cx, cy - 1000, 8, 200, "?") return end
      st.cd = W.cd
      if P.weapon == "smg" then P.burst, P.bt = 4, 0 else C.player_shot(ang) end
      C.noise(40000)
    end
  end

  function C.update_bullets(list, dt, mine)
    local P = st.P
    for i = #list, 1, -1 do
      local b = list[i]
      b.life = b.life - dt
      local dead = b.life <= 0
      local n = max(1, (max(abs(b.vx), abs(b.vy)) * dt // 1000 + 499) // 500)
      local sdt = dt // n
      for _ = 1, n do
        if dead then break end
        b.x = b.x + b.vx * sdt // 1000 b.y = b.y + b.vy * sdt // 1000
        if st.map:bullet(b.x // 1000, b.y // 1000) then spark(b.x, b.y, 7) dead = true
        elseif mine then
          for _, e in ipairs(st.enemies) do
            if b.x >= e.x - 300 and b.x <= e.x + e.w + 300 and b.y >= e.y - 700 and b.y <= e.y + e.h + 700 then
              C.kill_enemy(e, "gun") dead = true break
            end
          end
        elseif not P.dead and b.x >= P.x - 200 and b.x <= P.x + P.w + 200 and b.y >= P.y - 600 and b.y <= P.y + P.h + 600 then
          C.kill_player() dead = true
        end
      end
      if dead then table.remove(list, i) end
    end
  end

  return C
end
