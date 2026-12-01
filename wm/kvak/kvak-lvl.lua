--lua
-- kvak-lvl - level data, constants and tile legend for kvak
local LW = 170
local K = {
  RUN = 16000, ACC = 140000, FRIC = 55000, JUMP = 28000, LW = LW,
  CPS = {3000, 70000, 108000},
  EX = {20, 30, 52, 56, 74, 78, 90, 95, 118, 130, 150},
  CLOUDS = {{6, 3}, {40, 6}, {75, 2}, {110, 5}, {150, 3}},
  FROG_IDLE = {"(o>", "/ \\"},
  FROG_RUN = {{"(o>", "/ \\"}, {"(o>", "\\ /"}},
  FROG_JUMP = {"(o>", "| |"},
  BUG = {{"<>"}, {"><"}},
  CLOUD = {" .--. ", "(    )", " '--' "},
  LEGEND = {
    ["#"] = {gb = 35, color = 6, solid = true}, ["g"] = {gb = 35, color = 2, solid = true},
    ["="] = {gb = 61, color = 12, solid = true}, ["?"] = {gb = 63, color = 14, solid = true},
    ["!"] = {gb = 33, color = 8, solid = true}, ["H"] = {gb = 72, color = 10, solid = true},
    ["S"] = {gb = 35, color = 7, solid = true}, ["*"] = {gb = 42, color = 14},
    ["|"] = {gb = 124, color = 15}, [">"] = {gb = 62, color = 12}
  }
}

function K.build_level()
  local g = {}
  local function set(x, y, c)
    if x >= 0 and x < LW and y >= 0 and y <= 24 then
      local r = g[y]
      if not r then r = {} g[y] = r end
      r[x + 1] = c
    end
  end
  local function ground(a, b) for x = a, b do set(x, 22, "g") set(x, 23, "#") set(x, 24, "#") end end
  local function blocks(x, y, s) for i = 1, #s do local c = s:sub(i, i) if c ~= " " then set(x + i - 1, y, c) end end end
  local function pipe(x, h) for y = 22 - h, 21 do set(x, y, "H") set(x + 1, y, "H") end end
  local function coins(x, y, n, gap) for i = 0, n - 1 do set(x + i * (gap or 2), y, "*") end end
  ground(0, 34) ground(38, 62) ground(67, 100) ground(105, LW - 1)
  blocks(12, 18, "=?=?=") coins(12, 16, 5) pipe(24, 2)
  coins(35, 18, 3, 1) pipe(44, 3)
  blocks(50, 18, "?==") blocks(54, 14, "=?=") pipe(58, 2)
  coins(63, 17, 4, 1)
  blocks(72, 18, "==?==") blocks(76, 14, "===") coins(72, 16, 5) pipe(85, 2)
  coins(101, 17, 4, 1) pipe(112, 3) blocks(115, 18, "?=?") coins(125, 19, 6)
  for i = 1, 7 do for y = 22 - i, 21 do set(138 + i, y, "S") end end
  for y = 10, 21 do set(160, y, "|") end
  set(161, 10, ">")
  local blank = string.rep(" ", LW)
  local rows, line = {}, {}
  for y = 0, 24 do
    local r = g[y]
    if not r then
      rows[y + 1] = blank
    else
      for x = 1, LW do line[x] = r[x] or " " end
      rows[y + 1] = table.concat(line)
      g[y] = nil
    end
  end
  return rows
end

return K
