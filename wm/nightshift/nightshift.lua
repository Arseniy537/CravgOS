--lua
--needs glyphe
-- nightshift - top-down one-hit-kill ASCII action (Hotline Miami style) on GLYPHE
local M = {}
local G = dofile("/apps/glyphe")
local L = dofile("/apps/ns-lvl")
local st = {level_i=1, base_score=0, score=0, combo=0, combo_t=0, max_combo=0, ltime=0, kills=0, exit_on=false, cd=0, aim_lock=0, flow_t=0}
local C = dofile("/apps/ns-cmb")(G, L, st)
local A = dofile("/apps/ns-ai")(G, L, st, C)
local WEP, KIND = L.WEAPONS, L.KIND
local title, play, clear, win = {}, {}, {}, {}
dofile("/apps/ns-ui")(G, L, st, C, play, title, clear, win)

local function abs(x) return x < 0 and -x or x end
local function rand(a, b) return math.random(a, b) end

local function new_enemy(c, x, y)
  local wp = KIND[c:lower()]
  return G.body({
    x=x*1000, y=y*1000, w=2000, h=1000, gravity=0, wp=wp, patrol=(c ~= c:lower()),
    hp=1, stun=0, alert=false, react=0, wind=0, burst=0, bt=0, baim=0,
    fa=rand(0, 7)*4, turn=rand(1000, 4000), anim=rand(0, 3000),
    spd=(wp == "bat" or wp == "knife") and 8000 or 6000
  })
end

function play.load(idx, keep_base)
  collectgarbage()
  st.level_i = idx or st.level_i or 1
  if not keep_base then st.base_score = st.base_score or 0 end
  local lv = L.LEVELS[st.level_i]
  st.level, st.mw, st.mh = lv, lv.w, lv.h
  local rows, groups = L.build(lv)
  st.map = G.tilemap(rows, L.LEGEND)
  st.doors, st.pass = groups, {}
  local function pt(x, y) local c = st.map:get(x, y) return c == "D" or not st.map:solid(x, y) end
  for y = 0, st.mh - 1 do for x = 0, st.mw - 1 do st.pass[x + y * st.mw] = pt(x, y) and pt(x + 1, y) end end
  st.P = G.body({
    x=lv.start[1]*1000, y=lv.start[2]*1000, w=2000, h=1000, gravity=0,
    weapon=(st.level_i == 3) and "pistol" or "fists", ammo=(st.level_i == 3) and 9 or 0,
    aim=0, dead=false, burst=0, bt=0
  })
  st.enemies, st.bullets, st.ebullets, st.items, st.thrown, st.particles, st.popups, st.decals = {},{},{},{},{},{},{},{}
  for _, e in ipairs(lv.ents) do st.enemies[#st.enemies + 1] = new_enemy(e[1], e[2], e[3]) end
  for _, it in ipairs(lv.items) do st.items[#st.items + 1] = {wp=it[1], x=it[2]*1000, y=it[3]*1000, ammo=WEP[it[1]].ammo or 0} end
  st.score, st.combo, st.combo_t, st.max_combo, st.ltime, st.kills = st.base_score, 0, 0, 0, 0, 0
  st.cd, st.aim_lock, st.exit_on, st.flow_t = 0, 0, false, 0
  A.compute_flow()
  G.cam.x, G.cam.y = 0, 0
  G.follow(st.P.x + 1000, st.P.y, st.mw * 1000, st.mh * 1000, 100)
end

local function pick_up()
  local P, best, bd = st.P, nil, 999999
  for i, it in ipairs(st.items) do
    local dx, dy = abs((it.x + 500) - (P.x + 1000)), abs(it.y - P.y)
    if dx <= 3500 and dy <= 1600 and dx + dy * 2 < bd then best, bd = i, dx + dy * 2 end
  end
  if not best then return end
  local it = table.remove(st.items, best)
  C.drop_item(P.x, P.y, P.weapon, P.ammo)
  P.weapon, P.ammo = it.wp, it.ammo
end

local function throw_weapon()
  local P = st.P
  if P.weapon == "fists" then return end
  local ang = C.assisted_angle()
  st.thrown[#st.thrown + 1] = {
    x=P.x+1000, y=P.y+500, ang=ang, wp=P.weapon, ammo=P.ammo, life=700,
    vx=G.cos32(ang)*64, vy=G.sin32(ang)*32
  }
  P.weapon, P.ammo, st.cd = "fists", 0, 300
end

function play.update(dt)
  if G.pressed("esc") then G.switch(title) return end
  local P = st.P
  if G.pressed("r") or (P.dead and G.pressed("enter", "space")) then play.load(st.level_i, true) return end
  for i = #st.particles, 1, -1 do st.particles[i].t = st.particles[i].t - dt if st.particles[i].t <= 0 then table.remove(st.particles, i) end end
  for i = #st.popups, 1, -1 do st.popups[i].t = st.popups[i].t - dt if st.popups[i].t <= 0 then table.remove(st.popups, i) end end
  if P.dead then return end
  st.ltime = st.ltime + dt
  if st.combo_t > 0 then st.combo_t = st.combo_t - dt if st.combo_t <= 0 then st.combo = 0 end end
  st.cd = st.cd - dt

  local mx = (G.down("d") and 1 or 0) - (G.down("a") and 1 or 0)
  local my = (G.down("s") and 1 or 0) - (G.down("w") and 1 or 0)
  local tvx, tvy = 0, 0
  if mx ~= 0 or my ~= 0 then
    local sc = (mx ~= 0 and my ~= 0) and 707 or 1000
    tvx, tvy = mx * sc * 20, my * sc * 10
  end
  P.vx = G.approach(P.vx, tvx, 90000 * dt // 1000)
  P.vy = G.approach(P.vy, tvy, 45000 * dt // 1000)
  G.step_body(P, st.map, dt)

  local ax = (G.down("right") and 1 or 0) - (G.down("left") and 1 or 0)
  local ay = (G.down("down") and 1 or 0) - (G.down("up") and 1 or 0)
  if ax ~= 0 or ay ~= 0 then P.aim = G.atan32(ay, ax) st.aim_lock = 1500
  elseif st.aim_lock > 0 then st.aim_lock = st.aim_lock - dt
  elseif mx ~= 0 or my ~= 0 then P.aim = G.atan32(my, mx) end

  if G.pressed("space") then C.player_attack() end
  if G.pressed("e") then pick_up() end
  if G.pressed("t") then throw_weapon() end
  if P.burst > 0 then
    P.bt = P.bt - dt
    if P.bt <= 0 and P.ammo > 0 then C.player_shot(C.assisted_angle()) P.burst = P.burst - 1 P.bt = 70
    elseif P.ammo <= 0 then P.burst = 0 end
  end

  A.update_doors()
  st.flow_t = st.flow_t - dt
  if st.flow_t <= 0 then A.compute_flow() st.flow_t = 300 end
  for _, e in ipairs(st.enemies) do A.update_enemy(e, dt) end
  C.update_bullets(st.bullets, dt, true)
  C.update_bullets(st.ebullets, dt, false)
  A.update_thrown(dt)

  if #st.enemies == 0 then st.exit_on = true end
  if st.exit_on then
    local ex, ey = st.level.exit[1] * 1000, st.level.exit[2] * 1000
    if P.x < ex + 2000 and ex < P.x + P.w and P.y < ey + 1000 and ey < P.y + P.h then
      G.switch(clear, {score=st.score, base=st.base_score, time=st.ltime // 1000, kills=st.kills, combo=st.max_combo})
      return
    end
  end
  G.follow(P.x + 1000, P.y, st.mw * 1000, st.mh * 1000, 25)
end

function M.new(W, args)
  math.randomseed(os.time())
  return G.win(W, title, {title="NIGHTSHIFT - ASCII Action", class="nightshift", fps=30, hold_ms=230})
end
if CWM then return M end
math.randomseed(os.time())
G.run(title)
