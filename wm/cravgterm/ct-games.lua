--lua
-- ct-games - interactive matrix, snake, guess, rps inside cravgterm
local G = {}
local MCHR = {}
for i = 33, 126 do MCHR[i] = string.char(i) end

local function quit_mode(c)
  c.mode, c.mdata = nil, nil
  collectgarbage()
end

function G.start(c, cmd)
  if cmd == "matrix" then
    collectgarbage()
    local sc = math.max(1, c.sc or 1)
    local cols, rows = math.max(16, (c.w or 640) // (8 * sc)), math.max(8, (c.h or 400) // (16 * sc))
    local hy, ln, g = {}, {}, {}
    for x = 1, cols do hy[x] = 0 ln[x] = 0 end
    for y = 1, rows do g[y] = {} end
    c.mode, c.mdata = "matrix", {cols = cols, rows = rows, hy = hy, ln = ln, g = g, last = os.ms()}
    return true
  elseif cmd == "snake" then
    local gw, gh = math.max(18, (c.w // (8 * c.sc) - 4) // 2), math.max(10, c.h // (16 * c.sc) - 3)
    local bx, by = {}, {}
    for i = 1, 4 do bx[i] = gw // 2 - i + 1 by[i] = gh // 2 end
    local function spawn_food()
      for _ = 1, 200 do
        local fx, fy, hit = math.random(1, gw), math.random(1, gh), false
        for i = 1, #bx do if bx[i] == fx and by[i] == fy then hit = true break end end
        if not hit then return fx, fy end
      end
      return 1, 1
    end
    local fx, fy = spawn_food()
    c.mode, c.mdata = "snake", {gw = gw, gh = gh, bx = bx, by = by, dx = 1, dy = 0, q = {}, score = 0, fx = fx, fy = fy, dead = false, last = os.ms(), spawn = spawn_food}
    return true
  elseif cmd == "guess" then
    c.mode, c.mdata = "guess", {n = math.random(100), tries = 0, op = c.prompt}
    c.prompt = "guess> "
    c:print("Guess the number 1-100. 7 tries, 'q' to quit.")
    return true
  elseif cmd == "rps" then
    c.mode, c.mdata = "rps", {w = 0, l = 0, d = 0, op = c.prompt}
    c.prompt = "rps> "
    c:print("Rock-paper-scissors: press r / p / s, q to quit.")
    return true
  end
  return false
end

function G.resize(c, w, h)
  local m = c.mdata
  if not m or c.mode ~= "matrix" or not w or not h or w <= 0 or h <= 0 then return end
  local sc = math.max(1, c.sc or 1)
  local cols, rows = math.max(16, w // (8 * sc)), math.max(8, h // (16 * sc))
  for x = m.cols + 1, cols do m.hy[x], m.ln[x] = 0, 0 end
  for y = m.rows + 1, rows do m.g[y] = {} end
  for y = rows + 1, m.rows do m.g[y] = nil end
  for x = cols + 1, m.cols do
    m.hy[x], m.ln[x] = nil, nil
    for y = 1, math.min(rows, m.rows) do m.g[y][x] = nil end
  end
  m.cols, m.rows = cols, rows
end

function G.tick(c)
  local m = c.mdata
  if not m then return false end
  local now = os.ms()
  if c.mode == "matrix" then
    if now - m.last < 55 then return false end
    m.last = now
    for x = 1, m.cols do
      if m.hy[x] == 0 then
        if math.random(24) == 1 then m.hy[x] = 1 m.ln[x] = math.random(4, 14) end
      else
        if m.hy[x] <= m.rows then m.g[m.hy[x]][x] = MCHR[32 + math.random(94)] end
        local ty = m.hy[x] - m.ln[x]
        if ty >= 1 and ty <= m.rows then m.g[ty][x] = nil end
        m.hy[x] = m.hy[x] + 1
        if ty > m.rows then m.hy[x] = 0 end
      end
    end
    return true
  elseif c.mode == "snake" then
    if m.dead or now - m.last < 95 then return false end
    m.last = now
    if #m.q > 0 then local d = table.remove(m.q, 1) m.dx, m.dy = d[1], d[2] end
    local nx, ny = m.bx[1] + m.dx, m.by[1] + m.dy
    if nx < 1 or nx > m.gw or ny < 1 or ny > m.gh then m.dead = true return true end
    for i = 1, #m.bx - 1 do if m.bx[i] == nx and m.by[i] == ny then m.dead = true return true end end
    local ate = (nx == m.fx and ny == m.fy)
    if not ate then table.remove(m.bx) table.remove(m.by) end
    table.insert(m.bx, 1, nx) table.insert(m.by, 1, ny)
    if ate then m.score = m.score + 1 m.fx, m.fy = m.spawn() end
    return true
  end
  return false
end

function G.draw(c, w, h)
  local m, sc = c.mdata, math.max(1, c.sc or 1)
  if c.mode == "matrix" then
    if not m or not m.g or w <= 0 or h <= 0 then return true end
    gfx.fill(0, 0, w, h, 0x050805)
    local cw, ch = 8 * sc, 16 * sc
    local mc, mr = math.min(m.cols, math.max(1, w // cw)), math.min(m.rows, math.max(1, h // ch))
    for x = 1, mc do
      local hy = m.hy[x]
      if hy > 0 then
        for y = math.max(1, hy - m.ln[x] + 1), math.min(mr, hy) do
          local row = m.g[y]
          local s = row and row[x]
          if s then
            local col = y == hy and 0xDDFFDD or y >= hy - 2 and 0x55FF55 or y >= hy - 6 and 0x00BB00 or 0x006600
            gfx.text((x - 1) * cw, (y - 1) * ch, s, col, sc)
          end
        end
      end
    end
    return true
  elseif c.mode == "snake" then
    gfx.fill(0, 0, w, h, 0x0A0E14)
    local cw, ch = 16 * sc, 16 * sc
    local ox, oy = (w - m.gw * cw) // 2, 24 * sc
    gfx.text(8, 4, "SNAKE  score: " .. m.score, 0x55FF55, sc)
    gfx.text(w - 248 * sc, 4, "arrows/WASD move  Q/Esc quit", 0x778899, sc)
    gfx.fill(ox - 2, oy - 2, m.gw * cw + 4, m.gh * ch + 4, 0x334455)
    gfx.fill(ox, oy, m.gw * cw, m.gh * ch, 0x10141C)
    gfx.fill(ox + (m.fx - 1) * cw + 2, oy + (m.fy - 1) * ch + 2, cw - 4, ch - 4, 0xFF4444)
    for i = #m.bx, 1, -1 do
      gfx.fill(ox + (m.bx[i] - 1) * cw + 1, oy + (m.by[i] - 1) * ch + 1, cw - 2, ch - 2, i == 1 and 0x55FF55 or 0x00AA44)
    end
    if m.dead then
      local bx, by = w // 2 - 120, h // 2 - 28
      gfx.fill(bx, by, 240, 56, 0x881111)
      gfx.text(bx + 24, by + 10, "GAME OVER  score: " .. m.score, 0xFFFFFF)
      gfx.text(bx + 18, by + 32, "Enter: retry   Q/Esc: quit", 0xFFDDDD)
    end
    return true
  end
  return false
end

function G.key(c, k, m, ev)
  local md = c.mdata
  if c.mode == "matrix" then
    quit_mode(c)
    return true
  elseif c.mode == "snake" then
    local b = ev and ev.base or k
    if b >= 65 and b <= 90 then b = b + 32 end
    if k == 27 or b == 113 then c:print("Snake score: " .. md.score) quit_mode(c) return true end
    if md.dead then
      if k == 10 or k == 32 then G.start(c, "snake") else c:print("Snake score: " .. md.score) quit_mode(c) end
      return true
    end
    local ld = #md.q > 0 and md.q[#md.q] or {md.dx, md.dy}
    local nx, ny
    if k == term.UP or b == 119 then nx, ny = 0, -1 elseif k == term.DOWN or b == 115 then nx, ny = 0, 1
    elseif k == term.LEFT or b == 97 then nx, ny = -1, 0 elseif k == term.RIGHT or b == 100 then nx, ny = 1, 0 end
    if nx and (nx ~= -ld[1] or ny ~= -ld[2]) and #md.q < 2 then md.q[#md.q + 1] = {nx, ny} end
    return true
  elseif c.mode == "guess" then
    if k == 27 then c.prompt = md.op quit_mode(c) c.inp = c._ui.input("") c:print("Quit guess.") return true end
    if k == 10 then
      local s = c._u.trim(c.inp.t) c.inp = c._ui.input("") c:print(c.prompt .. s)
      if s == "q" or s == "Q" then c.prompt = md.op quit_mode(c) return true end
      local g = tonumber(s)
      if not g then c:print("Enter a number 1-100 (or 'q')") return true end
      md.tries = md.tries + 1
      if g == md.n then c:print("Correct! Tries: " .. md.tries) c.prompt = md.op quit_mode(c)
      elseif md.tries >= 7 then c:print("You lose. The number was " .. md.n) c.prompt = md.op quit_mode(c)
      else c:print(g < md.n and "higher" or "lower") end
      return true
    end
    return c._ui.edit(c.inp, k, m, ev)
  elseif c.mode == "rps" then
    local b = ev and ev.base or k
    if b >= 65 and b <= 90 then b = b + 32 end
    if k == 27 or b == 113 then c:print("Win/Lose/Draw: " .. md.w .. "/" .. md.l .. "/" .. md.d) c.prompt = md.op quit_mode(c) return true end
    local me = b == 114 and 1 or b == 112 and 2 or b == 115 and 3 or nil
    if me then
      local nm, cp = {"rock", "paper", "scissors"}, math.random(3)
      local res = me == cp and "draw" or (me % 3 + 1 == cp and "you lose" or "you win")
      if res == "draw" then md.d = md.d + 1 elseif res == "you lose" then md.l = md.l + 1 else md.w = md.w + 1 end
      c:print("You: " .. nm[me] .. ", CPU: " .. nm[cp] .. " - " .. res)
    end
    return true
  end
  return false
end
return G
