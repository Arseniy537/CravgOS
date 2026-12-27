--lua
-- bf-lvl - BLOCKFIRE city builder, legend, directions and title art (module of blockfire)
local M = {}

M.MW, M.MH, M.VS, M.GOAL = 148, 55, 9000, 40
M.DIRS  = {{0,-1},{1,-1},{1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1}}
M.DUNIT = {{0,-1000},{707,-707},{1000,0},{707,707},{0,1000},{-707,707},{-1000,0},{-707,-707}}
M.AIMCH = {"^","/",">","\\","v","/","<","\\"}
M.DGLYPH = {"|","/","-","\\","|","/","-","\\"}

M.LEGEND = {
  ["#"] = {glyph="#", color=7,  solid=true, bullet=true},
  ["%"] = {glyph="%", color=8,  solid=true, bullet=true},
  [":"] = {glyph=":", color=11, solid=true},
  ["T"] = {glyph="Y", color=2,  solid=true, bullet=true},
  ["{"] = {glyph="[", color=9,  solid=true, bullet=true},
  ["}"] = {glyph="]", color=9,  solid=true, bullet=true},
  ["C"] = {glyph="=", color=9,  solid=true, bullet=true},
  ["."] = {glyph=".", color=8},
}

function M.build_level()
  local mw, mh, g, spawns = M.MW, M.MH, {}, {}
  for y = 0, mh - 1 do g[y] = {} for x = 0, mw - 1 do g[y][x] = " " end end
  local function set(x, y, c) if x >= 0 and x < mw and y >= 0 and y < mh then g[y][x] = c end end
  local function fill(x, y, w, h, c) for j = 0, h - 1 do for i = 0, w - 1 do set(x + i, y + j, c) end end end
  local function perim(x, y, w, h, c)
    fill(x, y, w, 1, c) fill(x, y + h - 1, w, 1, c) fill(x, y, 1, h, c) fill(x + w - 1, y, 1, h, c)
  end
  perim(0, 0, mw, mh, "#")
  local kinds = {"solid","hollow","park","hollow","hollow","solid","hollow","park","solid","hollow","hollow","solid"}
  local n = 0
  for r = 0, 2 do
    for c = 0, 3 do
      n = n + 1
      local bx, by = 11 + c * 34, 6 + r * 16
      fill(bx, by, 24, 11, ".")
      local x, y, w, h, kind = bx + 2, by + 1, 20, 9, kinds[n]
      if kind == "solid" then
        fill(x, y, w, h, "%") perim(x, y, w, h, "#")
      elseif kind == "hollow" then
        perim(x, y, w, h, "#")
        for i = 2, w - 3, 4 do set(x + i, y, ":") set(x + i, y + h - 1, ":") end
        for j = 2, h - 3, 3 do set(x, y + j, ":") set(x + w - 1, y + j, ":") end
        fill(x + 7, y + h - 1, 6, 1, ".")
        if n % 2 == 0 then fill(x, y + 3, 1, 3, ".") else fill(x + w - 1, y + 3, 1, 3, ".") end
        fill(x + 10, y + 1, 1, h - 2, "#") fill(x + 10, y + 3, 1, 3, ".")
        spawns[#spawns + 1] = {n % 2 == 0 and "S" or "+", x + 3, y + 2}
        spawns[#spawns + 1] = {"grunt", x + 14, y + 2}
        spawns[#spawns + 1] = {n % 3 == 0 and "gunner" or "grunt", x + 14, y + 6}
      else
        for i = 0, 7 do set(bx + 3 + (i * 7) % 18, by + 2 + (i * 5) % 7, "T") end
      end
    end
  end
  local cars = {{0,40},{0,100},{1,20},{1,60},{1,100},{2,30},{2,80},{2,120},{3,50},{3,110}}
  for _, cr in ipairs(cars) do
    local cy = 3 + cr[1] * 16
    set(cr[2], cy, "{") set(cr[2] + 1, cy, "C") set(cr[2] + 2, cy, "C") set(cr[2] + 3, cy, "}")
  end
  local rows = {}
  for y = 0, mh - 1 do rows[y + 1] = table.concat(g[y], "", 0, mw - 1) end
  return rows, spawns
end

local FONT = {
  B={"#### ","#   #","#### ","#   #","#### "}, L={"#    ","#    ","#    ","#    ","#####"},
  O={" ### ","#   #","#   #","#   #"," ### "}, C={" ####","#    ","#    ","#    "," ####"},
  K={"#   #","#  # ","###  ","#  # ","#   #"}, F={"#####","#    ","#### ","#    ","#    "},
  I={"#####","  #  ","  #  ","  #  ","#####"}, R={"#### ","#   #","#### ","#  # ","#   #"},
  E={"#####","#    ","#### ","#    ","#####"},
}
local function logo_rows(word)
  local rows = {"","","","",""}
  for i = 1, #word do
    local gl = FONT[word:sub(i, i)]
    for r = 1, 5 do rows[r] = rows[r] .. gl[r] .. "  " end
  end
  return rows
end
M.LOGO = logo_rows("BLOCKFIRE")
M.SKY = {{2,7,9},{10,5,6},{16,9,11},{26,6,8},{33,8,12},{42,7,7},{50,9,10},{60,6,13},{67,8,8},{76,4,6}}
return M
