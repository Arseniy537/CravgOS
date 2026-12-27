--lua
-- ns-lvl - NIGHTSHIFT weapons, levels, legend and logo (module of nightshift)
local M = {}

M.WEAPONS = {
  fists   = {name="FISTS",   melee=true, reach=2000, cd=350},
  bat     = {name="BAT",     melee=true, reach=3000, cd=500, item="B", col=14},
  knife   = {name="KNIFE",   melee=true, reach=2400, cd=300, item="K", col=15},
  pistol  = {name="PISTOL",  cd=250, speed=45000, ammo=9,  item="P", col=11, ewind=550, ecd=800},
  shotgun = {name="SHOTGUN", cd=800, speed=40000, ammo=6,  item="S", col=13, ewind=750, ecd=1200, pellets=5},
  smg     = {name="SMG",     cd=500, speed=48000, ammo=30, item="M", col=12, ewind=500, ecd=1000},
}
M.KIND = {b="bat", k="knife", p="pistol", s="shotgun", m="smg"}
M.OCT_GLYPH = {[0]="-", "\\", "|", "/", "-", "\\", "|", "/"}

M.LEGEND = {
  [" "] = {solid=true, bullet=true},
  ["#"] = {glyph="#", color=13, solid=true, bullet=true},
  ["D"] = {glyph="+", color=6,  solid=true, bullet=true},
  ["'"] = {glyph="/", color=6},
  ["T"] = {glyph="=", color=6,  solid=true},
  ["V"] = {glyph="&", color=9,  solid=true},
  ["."] = {glyph=".", color=8},
  [","] = {glyph=",", color=5},
}

M.LEVELS = {
  {name="1. LOBBY JOB", w=78, h=22, par=150,
    rooms={
      {2,2,20,9,","},{21,2,20,9,"."},{40,2,20,9,","},
      {2,10,58,5,"."},
      {2,14,20,7,"."},{21,14,20,7,","},{40,14,20,7,"."},
      {59,2,18,19,","},
    },
    doors={
      {10,10,3,"h"},{29,10,3,"h"},{48,10,3,"h"},
      {10,14,3,"h"},{29,14,3,"h"},{48,14,3,"h"},
      {59,11,3,"v"},{59,5,2,"v"},{21,5,2,"v"},{40,5,2,"v"},
      {21,17,2,"v"},{40,17,2,"v"},
    },
    props={
      {"T",8,5,6,2},{"V",4,8,6,1},{"T",27,5,6,2},{"V",23,3,1,5},
      {"T",46,4,8,2},{"V",56,7,2,2},{"V",4,15,1,3},{"T",12,16,4,1},
      {"T",28,16,6,2},{"T",46,16,5,1},{"V",61,3,1,6},
      {"T",66,8,5,2},{"T",66,13,5,2},
    },
    start={6,17}, exit={74,11},
    ents={
      {"b",15,4},{"K",33,7},{"p",36,4},{"p",44,7},{"p",53,6},
      {"K",20,12},{"m",31,18},{"s",50,18},{"k",55,16},
      {"p",63,5},{"P",72,14},{"m",64,17},{"p",73,6},
    },
    items={{"bat",15,18},{"knife",24,16},{"pistol",44,18},{"shotgun",62,10}},
  },
  {name="2. WAREHOUSE", w=78, h=22, par=170,
    rooms={
      {2,2,50,19,"."},
      {51,2,26,7,","},{51,8,26,6,"."},{51,13,26,8,","},
    },
    doors={{51,4,2,"v"},{51,10,2,"v"},{51,16,2,"v"},{62,8,3,"h"},{62,13,3,"h"}},
    props={
      {"T",9,5,4,2},{"T",9,15,4,2},{"T",18,9,6,3},{"T",18,16,6,2},
      {"T",28,4,4,3},{"T",28,12,6,2},{"T",36,16,5,3},{"T",38,7,4,2},
      {"T",45,12,3,3},{"T",54,6,6,1},{"T",60,10,6,1},{"T",60,18,8,1},
    },
    start={4,10}, exit={74,17},
    ents={
      {"b",15,3},{"k",14,12},{"p",26,6},{"P",24,13},{"m",34,14},
      {"s",42,4},{"K",44,10},{"p",60,4},{"m",70,5},{"s",58,10},
      {"p",68,10},{"p",56,16},{"m",66,17},
    },
    items={{"knife",6,5},{"pistol",7,17},{"shotgun",70,11}},
  },
  {name="3. PENTHOUSE", w=100, h=28, par=220,
    rooms={
      {2,2,96,24,"."},
      {14,8,22,13,","},{42,8,22,13,"."},{70,8,22,13,","},
    },
    doors={
      {23,8,3,"h"},{23,20,3,"h"},{51,8,3,"h"},{51,20,3,"h"},
      {79,8,3,"h"},{79,20,3,"h"},
    },
    props={
      {"T",20,12,8,2},{"T",48,12,8,2},{"T",76,12,8,2},
      {"V",5,5,6,1},{"T",38,4,3,2},{"T",66,22,3,2},{"T",8,12,3,4},
    },
    start={4,15}, exit={95,14},
    ents={
      {"p",20,4},{"P",30,5},{"K",38,7},{"p",55,4},{"P",60,23},
      {"m",80,5},{"s",94,10},{"b",10,22},{"p",17,10},{"m",30,16},
      {"m",45,16},{"p",58,10},{"p",60,17},{"s",73,17},{"m",86,10},{"p",85,17},
    },
    items={{"knife",6,20},{"pistol",4,10},{"shotgun",45,10},{"smg",73,10}},
  },
}

function M.build(L)
  local mw, mh, g = L.w, L.h, {}
  for y = 0, mh - 1 do g[y] = {} for x = 0, mw - 1 do g[y][x] = " " end end
  local function set(x, y, c) if x >= 0 and x < mw and y >= 0 and y < mh then g[y][x] = c end end
  local function fill(x, y, w, h, c) for j = 0, h - 1 do for i = 0, w - 1 do set(x + i, y + j, c) end end end
  for _, r in ipairs(L.rooms) do
    local x, y, w, h = r[1], r[2], r[3], r[4]
    fill(x, y, w, 1, "#") fill(x, y + h - 1, w, 1, "#")
    fill(x, y, 1, h, "#") fill(x + w - 1, y, 1, h, "#")
    fill(x + 1, y + 1, w - 2, h - 2, r[5])
  end
  for _, p in ipairs(L.props) do fill(p[2], p[3], p[4], p[5], p[1]) end
  local groups = {}
  for _, d in ipairs(L.doors) do
    local tiles = {}
    for i = 0, d[3] - 1 do
      local tx = d[1] + (d[4] == "h" and i or 0)
      local ty = d[2] + (d[4] == "v" and i or 0)
      set(tx, ty, "D") tiles[#tiles + 1] = {tx, ty}
    end
    groups[#groups + 1] = {tiles = tiles, open = false}
  end
  local rows = {}
  for y = 0, mh - 1 do rows[y + 1] = table.concat(g[y], "", 0, mw - 1) end
  return rows, groups
end

local FONT = {
  N={"#   #","##  #","# # #","#  ##","#   #"}, I={"#####","  #  ","  #  ","  #  ","#####"},
  G={" ####","#    ","# ###","#   #"," ### "}, H={"#   #","#   #","#####","#   #","#   #"},
  T={"#####","  #  ","  #  ","  #  ","  #  "}, S={" ####","#    "," ### ","    #","#### "},
  F={"#####","#    ","#### ","#    ","#    "},
}
local function logo_rows(word)
  local rows = {"","","","",""}
  for i = 1, #word do
    local gl = FONT[word:sub(i, i)]
    for r = 1, 5 do rows[r] = rows[r] .. gl[r] .. "  " end
  end
  return rows
end
M.LOGO = logo_rows("NIGHTSHIFT")
return M
