--lua
-- glyphe - lightweight 2D ASCII game engine for CravgOS (fixed-point 1000=1 tile, byte cells)
local G = {version = "0.1-cravgos", S = 1000, gravity = 70000, maxfall = 40000, fps = 30, time = 0, dt = 0}
G.cam = {x = 0, y = 0}

local CHR = {}
for i = 0, 255 do CHR[i] = (i >= 32 and i < 127) and string.char(i) or " " end
local FLIP = {[40]=41, [41]=40, [60]=62, [62]=60, [91]=93, [93]=91, [123]=125, [125]=123, [47]=92, [92]=47}

local S = {W = 80, H = 25, ch = {}, co = {}, held = {}, pressed = {}, now_ms = 0, hold_ms = 210, running = false, B = nil, CHR = CHR}
local ch, co = S.ch, S.co

local function floor(x) return x // 1 end
local function abs(x) return x < 0 and -x or x end
local function min(a, b) return a < b and a or b end
local function max(a, b) return a > b and a or b end

function G.clamp(v, a, b) return v < a and a or (v > b and b or v) end
function G.approach(v, t, d) if v < t then return min(v + d, t) end return max(v - d, t) end
function G.rand(a, b) return math.random(a, b) end

-- 64-bit integer math helpers for top-down games (32-step angle circle 0..31, scale 1000)
local COS32 = {[0]=1000,981,924,831,707,556,383,195,0,-195,-383,-556,-707,-831,-924,-981,
               -1000,-981,-924,-831,-707,-556,-383,-195,0,195,383,556,707,831,924,981}
function G.cos32(a) return COS32[a & 31] end
function G.sin32(a) return COS32[(a - 8) & 31] end
function G.isqrt(n)
  if n <= 0 then return 0 end
  local x = n
  local y = (x + 1) // 2
  while y < x do x = y y = (x + n // x) // 2 end
  return x
end
function G.atan32(dy, dx)
  if dx == 0 and dy == 0 then return 0 end
  local ax, ay = abs(dx), abs(dy)
  local q
  if ax >= ay then
    local r = ay * 1000 // max(1, ax)
    q = r < 98 and 0 or (r < 303 and 1 or (r < 535 and 2 or (r < 821 and 3 or 4)))
  else
    local r = ax * 1000 // max(1, ay)
    q = r < 98 and 8 or (r < 303 and 7 or (r < 535 and 6 or (r < 821 and 5 or 4)))
  end
  if dx < 0 and dy >= 0 then return (16 - q) & 31
  elseif dx < 0 and dy < 0 then return (16 + q) & 31
  elseif dx >= 0 and dy < 0 then return (32 - q) & 31 end
  return q & 31
end
function G.angdiff32(a, b)
  local d = (a - b) & 31
  return d >= 16 and d - 32 or d
end

function G.init(o)
  o = o or {}
  S.W, S.H = o.w or 80, o.h or 25
  G.W, G.H = S.W, S.H
  G.fps = o.fps or G.fps
  S.hold_ms = o.hold_ms or S.hold_ms
  S.B = o.backend
  G.clear()
end

function G.clear(c, color)
  local b = type(c) == "number" and c or (type(c) == "string" and #c > 0 and c:byte(1)) or 32
  color = color or 7
  for i = 0, S.W * S.H - 1 do ch[i] = b co[i] = color end
end

function G.put(x, y, c, color)
  x, y = floor(x), floor(y)
  if x >= 0 and x < S.W and y >= 0 and y < S.H then
    local i = y * S.W + x
    ch[i] = type(c) == "number" and c or (type(c) == "string" and #c > 0 and c:byte(1)) or 32
    co[i] = color or 7
  end
end

function G.wput(x, y, c, color)
  G.put((x + 500) // 1000 - (G.cam.x + 500) // 1000, (y + 500) // 1000 - (G.cam.y + 500) // 1000, c, color)
end

function G.text(x, y, s, color)
  x, y, color = floor(x), floor(y), color or 7
  if y < 0 or y >= S.H then return end
  local base, w = y * S.W, S.W
  for i = 1, #s do
    local px = x + i - 1
    if px >= 0 and px < w then ch[base + px] = s:byte(i) co[base + px] = color end
  end
end

function G.center(y, s, color) G.text((S.W - #s) // 2, y, s, color) end

function G.rect(x, y, w, h, c, color)
  local b = type(c) == "number" and c or (type(c) == "string" and #c > 0 and c:byte(1)) or 32
  color = color or 7
  local sw, sh = S.W, S.H
  for j = 0, h - 1 do
    local py = y + j
    if py >= 0 and py < sh then
      local base = py * sw
      for i = 0, w - 1 do
        local px = x + i
        if px >= 0 and px < sw then ch[base + px] = b co[base + px] = color end
      end
    end
  end
end

function G.box(x, y, w, h, color)
  color = color or 7
  for i = 1, w - 2 do G.put(x + i, y, 45, color) G.put(x + i, y + h - 1, 45, color) end
  for j = 1, h - 2 do G.put(x, y + j, 124, color) G.put(x + w - 1, y + j, 124, color) end
  G.put(x, y, 43, color) G.put(x + w - 1, y, 43, color)
  G.put(x, y + h - 1, 43, color) G.put(x + w - 1, y + h - 1, 43, color)
end

function G.line(x0, y0, x1, y1, c, color)
  x0, y0, x1, y1 = floor(x0), floor(y0), floor(x1), floor(y1)
  local dx, dy = abs(x1 - x0), -abs(y1 - y0)
  local sx, sy = x0 < x1 and 1 or -1, y0 < y1 and 1 or -1
  local err = dx + dy
  while true do
    G.put(x0, y0, c, color)
    if x0 == x1 and y0 == y1 then break end
    local e2 = 2 * err
    if e2 >= dy then err = err + dy x0 = x0 + sx end
    if e2 <= dx then err = err + dx y0 = y0 + sy end
  end
end

function G.sprite(x, y, lines, color, flip, world)
  if world then
    x = (x + 500) // 1000 - (G.cam.x + 500) // 1000
    y = (y + 500) // 1000 - (G.cam.y + 500) // 1000
  end
  color = color or 7
  local sw, sh = S.W, S.H
  for j = 1, #lines do
    local s = lines[j]
    local n, py = #s, y + j - 1
    if py >= 0 and py < sh then
      local base = py * sw
      for i = 1, n do
        local b = s:byte(flip and (n - i + 1) or i)
        if b ~= 32 then
          if flip then b = FLIP[b] or b end
          local px = x + i - 1
          if px >= 0 and px < sw then ch[base + px] = b co[base + px] = color end
        end
      end
    end
  end
end

function G.follow(x, y, mw, mh, lerp_pct)
  local tx = G.clamp(x - S.W * 500, 0, max(0, mw - S.W * 1000))
  local ty = G.clamp(y - S.H * 500, 0, max(0, mh - S.H * 1000))
  local k = lerp_pct or 100
  G.cam.x = G.cam.x + (tx - G.cam.x) * k // 100
  G.cam.y = G.cam.y + (ty - G.cam.y) * k // 100
end

function G.down(k1, k2, k3, k4)
  local now, lim, h = S.now_ms, S.hold_ms, S.held
  if k1 and now - (h[k1] or -1000000000) < lim then return true end
  if k2 and now - (h[k2] or -1000000000) < lim then return true end
  if k3 and now - (h[k3] or -1000000000) < lim then return true end
  if k4 and now - (h[k4] or -1000000000) < lim then return true end
  return false
end

function G.pressed(k1, k2, k3, k4)
  local p = S.pressed
  return (k1 and p[k1]) or (k2 and p[k2]) or (k3 and p[k3]) or (k4 and p[k4]) or false
end

function G.switch(scene, arg)
  collectgarbage()
  G.scene = scene
  if scene.load then scene.load(arg) end
end

function G.quit() S.running = false end

if fs.exists("/apps/gly-phys") then dofile("/apps/gly-phys")(G, S) end
if fs.exists("/apps/gly-be") then dofile("/apps/gly-be")(G, S) end
return G
