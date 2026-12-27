--lua
--needs glyphe
-- blockfire - 8-way top-down city shooter on GLYPHE (native WM window or terminal)
local M = {}
local G = dofile("/apps/glyphe")
local B = dofile("/apps/bf-lvl")
local MW, MH, VS, GOAL = B.MW, B.MH, B.VS, B.GOAL
local DIRS, AIMCH = B.DIRS, B.AIMCH
local title, play, over = {}, {}, {}
local st = {hp=100, kills=0, ptime=0, aim=3, auto=false, cd=0, spread_t=0, hurt_t=0, arrow_hold=0, spawn_t=0, pick_t=0, flow_t=0}
local S = dofile("/apps/bf-sim")(G, B, st, over)

local function min(a, b) return a < b and a or b end
local function max(a, b) return a > b and a or b end
local function rand(a, b) return math.random(a, b) end
local function dir_index(dx, dy)
  for i = 1, 8 do if DIRS[i][1] == dx and DIRS[i][2] == dy then return i end end
  return 3
end

function play.load()
  collectgarbage()
  local rows, spawns = B.build_level()
  st.map = G.tilemap(rows, B.LEGEND)
  st.pass = {}
  for y = 0, MH - 1 do for x = 0, MW - 1 do st.pass[x + y * MW] = S.free(x, y) end end
  st.P = G.body({x=5000, y=3000, w=2000, h=1000, gravity=0})
  st.enemies, st.bullets, st.ebullets, st.pickups, st.particles = {},{},{},{},{}
  for _, s in ipairs(spawns) do
    if s[1] == "grunt" or s[1] == "gunner" then st.enemies[#st.enemies + 1] = S.new_enemy(s[2], s[3], s[1])
    else st.pickups[#st.pickups + 1] = {kind=s[1], x=s[2]*1000, y=s[3]*1000} end
  end
  for _ = 1, 6 do S.spawn_far("grunt") end
  st.hp, st.kills, st.ptime, st.aim, st.auto = 100, 0, 0, 3, false
  st.cd, st.spread_t, st.hurt_t, st.arrow_hold, st.spawn_t, st.pick_t, st.flow_t = 0, 0, 0, 0, 2000, 20000, 0
  S.compute_flow()
  G.cam.x, G.cam.y = 0, 0
  G.follow(st.P.x + 1000, st.P.y, MW * 1000, MH * 1000, 100)
end

function play.update(dt)
  if G.pressed("esc", "x") then G.switch(title) return end
  st.ptime = st.ptime + dt
  local P = st.P
  local mx = (G.down("d") and 1 or 0) - (G.down("a") and 1 or 0)
  local my = (G.down("s") and 1 or 0) - (G.down("w") and 1 or 0)
  local tvx, tvy = 0, 0
  if mx ~= 0 or my ~= 0 then
    local sc = (mx ~= 0 and my ~= 0) and 707 or 1000
    tvx, tvy = mx * sc * 2 * VS // 1000, my * sc * VS // 1000
  end
  P.vx = G.approach(P.vx, tvx, 70000 * dt // 1000)
  P.vy = G.approach(P.vy, tvy, 35000 * dt // 1000)
  G.step_body(P, st.map, dt)

  if G.pressed("q") then st.aim = (st.aim - 2) % 8 + 1 end
  if G.pressed("e") then st.aim = st.aim % 8 + 1 end
  if G.pressed("f") then st.auto = not st.auto end
  local ax = (G.down("right") and 1 or 0) - (G.down("left") and 1 or 0)
  local ay = (G.down("down") and 1 or 0) - (G.down("up") and 1 or 0)
  if ax ~= 0 or ay ~= 0 then st.aim = dir_index(ax, ay) st.arrow_hold = st.arrow_hold + dt else st.arrow_hold = 0 end
  st.cd = st.cd - dt
  if st.cd <= 0 and (G.down("space") or st.auto or st.arrow_hold > 70) then S.player_fire() end
  if st.spread_t > 0 then st.spread_t = st.spread_t - dt end
  if st.hurt_t > 0 then st.hurt_t = st.hurt_t - dt end

  for i = #st.pickups, 1, -1 do
    local k = st.pickups[i]
    if P.x < k.x + 1000 and k.x < P.x + P.w and P.y < k.y + 1000 and k.y < P.y + P.h then
      if k.kind == "+" then st.hp = min(100, st.hp + 35) else st.spread_t = 15000 end
      table.remove(st.pickups, i)
    end
  end
  st.pick_t = st.pick_t - dt
  if st.pick_t <= 0 and #st.pickups < 3 then
    for _ = 1, 40 do
      local x, y = rand(2, MW - 4), rand(1, MH - 3)
      if S.free(x, y) then st.pickups[#st.pickups + 1] = {kind=rand(0,1)==0 and "+" or "S", x=x*1000, y=y*1000} break end
    end
    st.pick_t = 25000
  end

  st.flow_t = st.flow_t - dt
  if st.flow_t <= 0 then S.compute_flow() st.flow_t = 350 end
  for _, e in ipairs(st.enemies) do S.update_enemy(e, dt) end
  S.update_bullets(st.bullets, dt, true)
  S.update_bullets(st.ebullets, dt, false)
  for i = #st.particles, 1, -1 do st.particles[i].t = st.particles[i].t - dt if st.particles[i].t <= 0 then table.remove(st.particles, i) end end
  st.spawn_t = st.spawn_t - dt
  if st.spawn_t <= 0 and #st.enemies < min(16, 8 + st.kills // 6) then
    S.spawn_far(rand(1, 100) <= (15 + st.kills) and "gunner" or "grunt")
    st.spawn_t = max(1000, 2200 - st.kills * 30)
  end
  if G.scene ~= play then return end
  if st.kills >= GOAL then G.switch(over, true) return end
  G.follow(P.x + 1000, P.y, MW * 1000, MH * 1000, 20)
end

function play.draw()
  st.map:draw()
  for _, k in ipairs(st.pickups) do G.wput(k.x, k.y, k.kind, k.kind == "+" and 10 or 11) end
  for _, e in ipairs(st.enemies) do
    local spr = e.kind == "gunner" and {"[]"} or {((e.anim * 6 // 1000) % 2 == 0) and "}{" or "{}"}
    G.sprite(e.x, e.y, spr, e.flash > 0 and 15 or (e.kind == "gunner" and 13 or 12), false, true)
  end
  for _, b in ipairs(st.ebullets) do G.wput(b.x, b.y, b.g, b.c) end
  for _, b in ipairs(st.bullets) do G.wput(b.x, b.y, b.g, b.c) end
  if not (st.hurt_t > 0 and (st.hurt_t * 12 // 1000) % 2 == 0) then G.sprite(st.P.x, st.P.y, {"@@"}, 10, false, true) end
  local d = DIRS[st.aim]
  G.wput(st.P.x + 1000 + d[1] * 4000, st.P.y + d[2] * 2000, AIMCH[st.aim], 11)
  for _, p in ipairs(st.particles) do G.wput(p.x, p.y, p.ch, p.c) end
  local filled = (st.hp * 12 + 50) // 100
  local bar = string.rep("#", filled) .. string.rep("-", 12 - filled)
  G.rect(0, 0, 80, 1, " ", 7)
  G.text(1, 0, string.format("HP [%s] %3d   KILLS %02d/%d", bar, st.hp, st.kills, GOAL), st.hp > 30 and 15 or 12)
  if st.spread_t > 0 then G.text(44, 0, "SPREAD " .. ((st.spread_t + 999) // 1000), 11) end
  if st.auto then G.text(54, 0, "AUTO", 14) end
  G.text(70, 0, "ESC:menu", 8)
  G.rect(0, 24, 80, 1, " ", 7)
  G.text(1, 24, "WASD move | ARROWS fire (2 = diagonal) | Q/E turn | SPACE fire | F auto", 8)
end

function title.update()
  if G.pressed("enter", "space") then G.switch(play) elseif G.pressed("q", "esc") then G.quit() end
end
function title.draw()
  for _, b in ipairs(B.SKY) do
    local x, w, h = b[1], b[2], b[3]
    G.rect(x, 24 - h, w, h, "#", 8)
    for j = 25 - h, 23, 2 do for i = 1, w - 2, 2 do G.put(x + i, j, ":", 14) end end
  end
  G.line(6, 22, 22, 14, "/", 14) G.line(76, 23, 60, 15, "\\", 12)
  G.sprite(8, 3, B.LOGO, 12)
  G.center(10, "8-way city shooter on the GLYPHE engine", 7)
  if (G.time // 500) % 2 == 0 then G.center(12, "PRESS SPACE / ENTER", 14) end
  G.center(14, "WASD move   ARROWS fire (two arrows = diagonal)", 11)
  G.center(15, "Q/E rotate aim   SPACE fire   F auto-fire", 11)
  G.center(16, "Clear 40 enemies. Grab + and S inside the buildings.", 7)
  G.text(1, 0, "Q - quit", 8)
end

function over.load(won) over.won, over.kills, over.time, over.hp = won, st.kills, st.ptime // 1000, st.hp end
function over.update()
  if G.pressed("enter", "space") then G.switch(title) elseif G.pressed("q", "esc") then G.quit() end
end
function over.draw()
  G.center(8, over.won and "CITY CLEARED!" or "YOU WERE OVERRUN", over.won and 14 or 12)
  G.center(11, string.format("KILLS %02d/%d    TIME %d s", over.kills, GOAL, over.time), 15)
  G.center(14, "ENTER - menu     Q - quit", 8)
end

function M.new(W, args)
  math.randomseed(os.time())
  return G.win(W, title, {title="BLOCKFIRE - City Shooter", class="blockfire", fps=30, hold_ms=230})
end
if CWM then return M end
math.randomseed(os.time())
G.run(title)
