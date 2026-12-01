--lua
--needs glyphe
-- kvak - frog platformer on the GLYPHE engine (native WM window or terminal)
local M = {}
local G = dofile("/apps/glyphe")
local K = dofile("/apps/kvak-lvl")

local st = {score = 0, coins = 0, lives = 3, cp = 3000, invuln = 0, coyote = 0, jumpbuf = 0, won = false}
local title, play, over = {}, {}, {}

local function popup(x, y, txt)
  local pp = st.popups
  pp[#pp + 1] = {x = x, y = y, txt = txt, t = 700}
end

local function die()
  st.lives = st.lives - 1
  if st.lives <= 0 then G.switch(over, false) return end
  local P = st.P
  P.x, P.y, P.vx, P.vy = st.cp, 19000, 0, 0
  st.invuln = 1800
end

local function touch_tiles()
  local P, map = st.P, st.map
  local tx0, tx1 = P.x // 1000, (P.x + P.w - 1) // 1000
  local ty0, ty1 = P.y // 1000, (P.y + P.h - 1) // 1000
  for ty = ty0, ty1 do
    for tx = tx0, tx1 do
      local t = map:get(tx, ty)
      if t == "*" then map:set(tx, ty, " ") st.coins = st.coins + 1 st.score = st.score + 50
      elseif t == "|" or t == ">" then G.switch(over, true) return end
    end
  end
end

function play.load()
  collectgarbage()
  st.map = G.tilemap(K.build_level(), K.LEGEND)
  collectgarbage()
  st.P = G.body({x = 3000, y = 20000, w = 3000, h = 2000, face = 1})
  st.popups, st.enemies = {}, {}
  for i = 1, #K.EX do
    st.enemies[#st.enemies + 1] = G.body({x = K.EX[i] * 1000, y = 20000, w = 2000, h = 1000, dir = -1, anim = 0})
  end
  st.score, st.coins, st.lives, st.cp = 0, 0, 3, K.CPS[1]
  st.invuln, st.coyote, st.jumpbuf = 0, 0, 0
  G.cam.x, G.cam.y = 0, 0
end

function play.update(dt)
  if G.pressed("q", "esc") then G.switch(title) return end
  local P, map = st.P, st.map
  local move = 0
  if G.down("left", "a") then move = move - 1 end
  if G.down("right", "d") then move = move + 1 end
  if move ~= 0 then P.face = move P.vx = G.approach(P.vx, move * K.RUN, K.ACC * dt // 1000)
  else P.vx = G.approach(P.vx, 0, K.FRIC * dt // 1000) end
  if G.pressed("space", "up", "w") then st.jumpbuf = 120 else st.jumpbuf = st.jumpbuf - dt end
  st.coyote = P.on_ground and 100 or (st.coyote - dt)
  if st.jumpbuf > 0 and st.coyote > 0 then P.vy = -K.JUMP st.jumpbuf, st.coyote = 0, 0 end

  G.step_body(P, map, dt)
  if P.bonk then
    local tx, ty = P.bonk[1], P.bonk[2]
    local t = map:get(tx, ty)
    if t == "?" then map:set(tx, ty, "!") st.coins = st.coins + 1 st.score = st.score + 100 popup(tx * 1000, (ty - 1) * 1000, "+100")
    elseif t == "=" then map:set(tx, ty, " ") st.score = st.score + 10 end
  end
  if P.y > 27000 then die() if G.scene ~= play then return end end
  touch_tiles()
  if G.scene ~= play then return end
  for i = 1, #K.CPS do if P.x > K.CPS[i] then st.cp = K.CPS[i] end end
  if st.invuln > 0 then st.invuln = st.invuln - dt end

  local en = st.enemies
  for i = #en, 1, -1 do
    local e = en[i]
    local dx = e.x - P.x
    if dx < 55000 and dx > -55000 then
      e.vx = e.dir * 4000
      if e.on_ground then
        local ax = (e.dir < 0 and (e.x - 300) or (e.x + e.w + 300)) // 1000
        if not map:solid(ax, (e.y + e.h + 100) // 1000) then e.dir = -e.dir end
      end
      G.step_body(e, map, dt)
      if e.hit_x then e.dir = -e.dir end
      e.anim = e.anim + dt
      if e.y > 30000 then table.remove(en, i)
      elseif st.invuln <= 0 and G.overlap(P, e) then
        if P.vy > 0 and (P.y + P.h - e.y) < 1300 then
          table.remove(en, i) P.vy = -18000 st.score = st.score + 200 popup(e.x, e.y - 1000, "+200")
        else die() if G.scene ~= play then return end end
      end
    end
  end

  local pp = st.popups
  for i = #pp, 1, -1 do
    pp[i].t = pp[i].t - dt
    if pp[i].t <= 0 then table.remove(pp, i) end
  end
  G.follow(P.x + P.w // 2, P.y, map.w * 1000, map.h * 1000, 25)
end

function play.draw()
  local camx, camy = (G.cam.x + 500) // 1000, (G.cam.y + 500) // 1000
  local P = st.P
  for i = 1, #K.CLOUDS do
    local c = K.CLOUDS[i]
    local sx = (c[1] * 1000 - (G.cam.x * 400 // 1000)) % 200000 - 30000
    G.sprite((sx + 500) // 1000, c[2], K.CLOUD, 11)
  end
  st.map:draw()
  for i = 1, #st.enemies do
    local e = st.enemies[i]
    G.sprite(e.x, e.y, K.BUG[(e.anim * 6 // 1000) % 2 + 1], 12, false, true)
  end
  if not (st.invuln > 0 and (st.invuln // 100) % 2 == 0) then
    local spr = not P.on_ground and K.FROG_JUMP or ((P.vx > 1000 or P.vx < -1000) and K.FROG_RUN[(G.time // 100) % 2 + 1] or K.FROG_IDLE)
    G.sprite(P.x, P.y, spr, 10, P.face < 0, true)
  end
  for i = 1, #st.popups do
    local p = st.popups[i]
    G.text((p.x + 500) // 1000 - camx, (p.y + 500) // 1000 - camy - (700 - p.t) * 3 // 1000, p.txt, 14)
  end
  G.text(1, 0, string.format("KVAK  SCORE %06d  COINS %02d  LIVES %d", st.score, st.coins, st.lives), 15)
  G.text(71, 0, "Q: menu", 8)
end

local FONT = {
  K = {"#   #", "#  # ", "###  ", "#  # ", "#   #"},
  V = {"#   #", "#   #", "#   #", " # # ", "  #  "},
  A = {" ### ", "#   #", "#####", "#   #", "#   #"}
}
local function logo_rows(word)
  local rows = {"", "", "", "", ""}
  for i = 1, #word do
    local g = FONT[word:sub(i, i)]
    for r = 1, 5 do rows[r] = rows[r] .. g[r] .. "  " end
  end
  return rows
end
local LOGO = logo_rows("KVAK")

function title.update()
  if G.pressed("enter", "space") then G.switch(play)
  elseif G.pressed("q", "esc") then G.quit() end
end

function title.draw()
  G.sprite(26, 3, LOGO, 10)
  G.center(10, "a tiny platformer on the GLYPHE engine", 8)
  if (G.time // 500) % 2 == 0 then G.center(12, "PRESS SPACE / ENTER", 14) end
  G.center(15, "ARROWS or A/D - run     SPACE / UP / W - jump", 7)
  G.center(16, "Stomp bugs, bonk ? blocks, grab coins, reach the flag", 7)
  G.rect(0, 20, 80, 1, "#", 2)
  G.rect(0, 21, 80, 4, "#", 6)
  G.sprite(12, 18, K.FROG_IDLE, 10)
  G.sprite(58, 19, K.BUG[(G.time // 250) % 2 + 1], 12)
  G.text(1, 0, "Q - quit", 8)
end

function over.load(won) st.won = won end
function over.update()
  if G.pressed("enter", "space") then G.switch(title)
  elseif G.pressed("q", "esc") then G.quit() end
end
function over.draw()
  G.center(8, st.won and "YOU WIN!" or "GAME OVER", st.won and 14 or 12)
  G.center(11, string.format("SCORE %06d    COINS %02d", st.score, st.coins), 15)
  G.center(14, "ENTER - menu     Q - quit", 8)
end

function M.new(W, args)
  math.randomseed(os.time())
  return G.win(W, title, {title = "KVAK - Frog Platformer", class = "kvak", fps = 30, hold_ms = 210})
end
if CWM then return M end

math.randomseed(os.time())
G.run(title)
