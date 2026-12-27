--lua
-- bf-sim - BLOCKFIRE combat, bullets, flow-field and enemy AI (module of blockfire)
return function(G, B, st, over)
  local S = {}
  local MW, MH = B.MW, B.MH
  local DUNIT, DGLYPH = B.DUNIT, B.DGLYPH
  local NX, NY = {1,-1,0,0}, {0,0,1,-1}
  local function abs(x) return x < 0 and -x or x end
  local function max(a, b) return a > b and a or b end
  local function rand(a, b) return math.random(a, b) end

  local function best_dir(dvx, dvy)
    local a = G.atan32(dvy, dvx)
    local oct = ((a + 2) & 31) // 4
    return (oct + 2) % 8 + 1
  end
  local function free(x, y) return not st.map:solid(x, y) and not st.map:solid(x + 1, y) end
  local function spark(x, y, c, t) st.particles[#st.particles + 1] = {x=x, y=y, t=t or 120, ch="*", c=c or 14} end
  S.free, S.spark = free, spark

  local function los(x0, y0, x1, y1)
    local dx, dy = x1 - x0, y1 - y0
    local n = max(1, (max(abs(dx), abs(dy)) + 499) // 500)
    for i = 1, n - 1 do
      if st.map:bullet((x0 + dx * i // n) // 1000, (y0 + dy * i // n) // 1000) then return false end
    end
    return true
  end

  function S.new_enemy(x, y, kind)
    local gun = kind == "gunner"
    return G.body({
      x=x*1000, y=y*1000, w=2000, h=1000, gravity=0, kind=kind,
      hp=gun and 3 or 2, cd=rand(1000, 2500), flash=0,
      spd=rand(85, 115) * (gun and 50 or 70), anim=rand(0, 3000)
    })
  end

  function S.compute_flow()
    local flow, pass = {}, st.pass
    local sx, sy = st.P.x // 1000, st.P.y // 1000
    local q, h, t = {sx + sy * MW}, 1, 1
    flow[q[1]] = 0
    while h <= t do
      local c = q[h] h = h + 1
      local cx, cy, d = c % MW, c // MW, flow[c] + 1
      if d <= 55 then
        for k = 1, 4 do
          local nx, ny = cx + NX[k], cy + NY[k]
          if nx >= 0 and nx < MW and ny >= 0 and ny < MH then
            local ni = nx + ny * MW
            if not flow[ni] and pass[ni] then flow[ni] = d t = t + 1 q[t] = ni end
          end
        end
      end
    end
    st.flow = flow
  end

  function S.fire(list, x, y, di, speed, dmg, color)
    local u = DUNIT[di]
    list[#list + 1] = {x=x, y=y, vx=u[1]*2*speed//1000, vy=u[2]*speed//1000, g=DGLYPH[di], c=color, life=1200, dmg=dmg}
  end

  function S.player_fire()
    local P = st.P
    local cx, cy = P.x + P.w // 2, P.y + 500
    S.fire(st.bullets, cx, cy, st.aim, 40000, 1, 14)
    if st.spread_t > 0 then
      S.fire(st.bullets, cx, cy, (st.aim - 2) % 8 + 1, 40000, 1, 11)
      S.fire(st.bullets, cx, cy, st.aim % 8 + 1, 40000, 1, 11)
      st.cd = 200
    else st.cd = 150 end
  end

  local function hurt(d)
    if st.hurt_t > 0 then return end
    st.hp = st.hp - d st.hurt_t = 500
    if st.hp <= 0 then G.switch(over, false) end
  end

  local function hit_enemy(j, d)
    local e = st.enemies[j]
    e.hp = e.hp - d e.flash = 100
    spark(e.x + 1000, e.y, 12)
    if e.hp <= 0 then
      table.remove(st.enemies, j)
      st.kills = st.kills + 1
      for k = 1, 4 do
        st.particles[#st.particles + 1] = {x=e.x + k*600 - 500, y=e.y + (k%2)*1000 - 500, t=300, ch=(k%2==0) and "%" or "*", c=12}
      end
    end
  end

  function S.update_bullets(list, dt, mine)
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
          for j = #st.enemies, 1, -1 do
            local e = st.enemies[j]
            if b.x >= e.x - 300 and b.x <= e.x + e.w + 300 and b.y >= e.y - 600 and b.y <= e.y + e.h + 600 then
              hit_enemy(j, b.dmg) dead = true break
            end
          end
        elseif b.x >= P.x - 300 and b.x <= P.x + P.w + 300 and b.y >= P.y - 600 and b.y <= P.y + P.h + 600 then
          hurt(b.dmg) dead = true
        end
      end
      if dead then table.remove(list, i) end
    end
  end

  function S.update_enemy(e, dt)
    local P = st.P
    e.anim = e.anim + dt
    if e.flash > 0 then e.flash = e.flash - dt end
    local dvx, dvy = (P.x - e.x) // 2, P.y - e.y
    local dist = G.isqrt(dvx * dvx + dvy * dvy)
    local seen = dist < 40000 and los(e.x + 1000, e.y + 500, P.x + 1000, P.y + 500)
    local gun = e.kind == "gunner"
    if gun and seen and dist < 30000 then
      e.cd = e.cd - dt
      if e.cd <= 0 then S.fire(st.ebullets, e.x + 1000, e.y + 500, best_dir(dvx, dvy), 16000, 10, 12) e.cd = rand(1400, 2000) end
    end
    local tvx, tvy = 0, 0
    if not (gun and seen and dist < 22000) then
      local function direct() if dist > 10 then tvx, tvy = dvx * 2 * e.spd // dist, dvy * e.spd // dist end end
      if seen and dist < 10000 then direct()
      else
        local ex, ey = (e.x + 500) // 1000, (e.y + 500) // 1000
        local best, bx, by = st.flow[ex + ey * MW] or 999999, ex, ey
        for k = 1, 4 do
          local nx, ny = ex + NX[k], ey + NY[k]
          local d = st.flow[nx + ny * MW]
          if d and d < best then best, bx, by = d, nx, ny end
        end
        if bx == ex and by == ey then direct()
        elseif bx ~= ex then tvx = (bx > ex and 1 or -1) * 2 * e.spd tvy = G.clamp((ey * 1000 - e.y) * 8, -e.spd, e.spd)
        else tvy = (by > ey and 1 or -1) * e.spd tvx = G.clamp((ex * 1000 - e.x) * 8, -2 * e.spd, 2 * e.spd) end
      end
    end
    e.vx, e.vy = tvx, tvy
    G.step_body(e, st.map, dt)
    if G.overlap(P, e) then hurt(8) end
  end

  function S.spawn_far(kind)
    for _ = 1, 50 do
      local x, y = rand(2, MW - 4), rand(1, MH - 3)
      if free(x, y) then
        local dvx, dvy = (x * 1000 - st.P.x) // 2, y * 1000 - st.P.y
        if G.isqrt(dvx * dvx + dvy * dvy) > 28000 then st.enemies[#st.enemies + 1] = S.new_enemy(x, y, kind) return end
      end
    end
  end

  return S
end
