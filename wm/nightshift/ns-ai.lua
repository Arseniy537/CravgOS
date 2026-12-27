--lua
-- ns-ai - NIGHTSHIFT flow-field, enemy AI, doors and thrown weapons (module of nightshift)
return function(G, L, st, C)
  local A = {}
  local WEP, OCT = L.WEAPONS, L.OCT_GLYPH
  local function abs(x) return x < 0 and -x or x end
  local function min(a, b) return a < b and a or b end
  local function max(a, b) return a > b and a or b end
  local function rand(a, b) return math.random(a, b) end

  function A.compute_flow()
    local flow, mw, mh, pass = {}, st.mw, st.mh, st.pass
    local sx, sy = st.P.x // 1000, st.P.y // 1000
    local q, h, t = {sx + sy * mw}, 1, 1
    flow[q[1]] = 0
    local NX, NY = {1,-1,0,0}, {0,0,1,-1}
    while h <= t do
      local c = q[h] h = h + 1
      local cx, cy, d = c % mw, c // mw, flow[c] + 1
      for k = 1, 4 do
        local nx, ny = cx + NX[k], cy + NY[k]
        if nx >= 0 and nx < mw and ny >= 0 and ny < mh then
          local ni = nx + ny * mw
          if not flow[ni] and pass[ni] then flow[ni] = d t = t + 1 q[t] = ni end
        end
      end
    end
    st.flow = flow
  end

  local function chase(e, ang)
    local mw, flow = st.mw, st.flow
    local ex, ey = (e.x + 500) // 1000, (e.y + 500) // 1000
    local best, bx, by = flow[ex + ey * mw] or 999999, ex, ey
    local NX, NY = {1,-1,0,0}, {0,0,1,-1}
    for k = 1, 4 do
      local nx, ny = ex + NX[k], ey + NY[k]
      local d = flow[nx + ny * mw]
      if d and d < best then best, bx, by = d, nx, ny end
    end
    local sp = e.spd
    if bx == ex and by == ey then return G.cos32(ang) * 2 * sp // 1000, G.sin32(ang) * sp // 1000
    elseif bx ~= ex then return (bx > ex and 1 or -1) * 2 * sp, G.clamp((ey * 1000 - e.y) * 8, -sp, sp)
    else return G.clamp((ex * 1000 - e.x) * 8, -2 * sp, 2 * sp), (by > ey and 1 or -1) * sp end
  end

  function A.update_enemy(e, dt)
    e.anim = e.anim + dt
    if e.stun > 0 then e.stun = e.stun - dt e.vx, e.vy = 0, 0 G.step_body(e, st.map, dt) return end
    if e.burst > 0 then
      e.bt = e.bt - dt
      if e.bt <= 0 then
        C.bullet(st.ebullets, e.x + 1000, e.y + 500, (e.baim + rand(-1, 1)) & 31, 26000, 12)
        e.burst = e.burst - 1 e.bt = 100
      end
    end
    local P = st.P
    local cx, cy, pcx, pcy = e.x + 1000, e.y + 500, P.x + 1000, P.y + 500
    local dist, ang = C.vdist(cx, cy, pcx, pcy), C.vang(cx, cy, pcx, pcy)
    local seen = false
    if not P.dead and dist < (e.alert and 40000 or 24000) and C.los(cx, cy, pcx, pcy) then
      if e.alert or dist < 4000 or abs(G.angdiff32(ang, e.fa)) <= 6 then seen = true end
    end
    if seen and not e.alert then e.alert = true e.react = 350 end
    if e.react > 0 then e.react = e.react - dt e.fa = ang e.vx, e.vy = 0, 0 G.step_body(e, st.map, dt) return end
    local W, tvx, tvy = WEP[e.wp], 0, 0
    if e.wind < 0 then e.wind = min(0, e.wind + dt) end
    if not e.alert then
      if e.patrol then tvx, tvy = G.cos32(e.fa) * 7, G.sin32(e.fa) * 3500 // 1000
      else e.turn = e.turn - dt if e.turn <= 0 then e.fa = (e.fa + (rand(0,1)==0 and 8 or -8)) & 31 e.turn = rand(2000, 5000) end end
    elseif not P.dead then
      if W.melee then
        if seen and dist <= W.reach - 200 then
          e.fa = ang if e.wind >= 0 then e.wind = e.wind + dt end
          if e.wind >= 300 then
            C.spark(cx + G.cos32(ang) * 4, cy + G.sin32(ang) * 2, 12, 120, OCT[(C.oct(ang) + 2) & 7])
            if dist <= W.reach + 500 then C.kill_player() end
            e.wind = -700
          end
        else if e.wind > 0 then e.wind = 0 end tvx, tvy = chase(e, ang) end
      else
        if seen and dist < 28000 then
          e.fa = ang if e.wind >= 0 then e.wind = e.wind + dt end
          if e.wind >= W.ewind then
            if W.pellets then for i = -2, 2 do C.bullet(st.ebullets, cx, cy, (ang + i) & 31, 26000, 12, 700) end
            elseif e.wp == "smg" then e.burst, e.bt, e.baim = 3, 0, ang
            else C.bullet(st.ebullets, cx, cy, ang, 26000, 12) end
            C.spark(cx + G.cos32(ang) * 4, cy + G.sin32(ang) * 2, 12, 60)
            e.wind = -W.ecd
          end
          if dist > 16000 then tvx, tvy = chase(e, ang) end
        else if e.wind > 0 then e.wind = 0 end tvx, tvy = chase(e, ang) end
      end
    end
    if (tvx ~= 0 or tvy ~= 0) and e.alert then e.fa = G.atan32(tvy, tvx // 2) end
    local ox, oy = e.x, e.y
    e.vx, e.vy = tvx, tvy
    G.step_body(e, st.map, dt)
    if not e.alert and e.patrol and (tvx ~= 0 or tvy ~= 0) and C.vdist(ox, oy, e.x, e.y) < 3500 * dt * 3 // 10000 then
      e.fa = (e.fa + (rand(0, 1) == 0 and 8 or -8)) & 31
    end
  end

  function A.update_doors()
    for _, grp in ipairs(st.doors) do
      if not grp.open then
        local function hit_a(a)
          local x0, x1, y0, y1 = a.x - 1000, a.x + a.w + 1000, a.y - 1000, a.y + a.h + 1000
          for _, t in ipairs(grp.tiles) do
            local tx, ty = t[1] * 1000, t[2] * 1000
            if x0 < tx + 1000 and tx < x1 and y0 < ty + 1000 and ty < y1 then return true end
          end
        end
        if hit_a(st.P) then grp.open = true
        else for _, e in ipairs(st.enemies) do if hit_a(e) then grp.open = true break end end end
        if grp.open then for _, t in ipairs(grp.tiles) do st.map:set(t[1], t[2], "'") end end
      end
    end
  end

  function A.update_thrown(dt)
    local th = st.thrown
    for i = #th, 1, -1 do
      local t = th[i]
      t.life = t.life - dt
      local land = t.life <= 0
      local n = max(1, (max(abs(t.vx), abs(t.vy)) * dt // 1000 + 499) // 500)
      local sdt = dt // n
      for _ = 1, n do
        if land then break end
        local ox, oy = t.x, t.y
        t.x = t.x + t.vx * sdt // 1000 t.y = t.y + t.vy * sdt // 1000
        if st.map:solid(t.x // 1000, t.y // 1000) then t.x, t.y = ox, oy land = true
        else
          for _, e in ipairs(st.enemies) do
            if t.x >= e.x - 300 and t.x <= e.x + e.w + 300 and t.y >= e.y - 700 and t.y <= e.y + e.h + 700 then
              e.stun = 3000 e.alert = true C.spark(e.x + 1000, e.y, 15, 200, "!") land = true break
            end
          end
        end
      end
      if land then
        st.items[#st.items + 1] = {x=((t.x - 500) // 1000) * 1000, y=(t.y // 1000) * 1000, wp=t.wp, ammo=t.ammo}
        table.remove(th, i)
      end
    end
  end

  return A
end
