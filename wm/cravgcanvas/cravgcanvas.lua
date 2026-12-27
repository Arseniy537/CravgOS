--lua
--needs cravgwm
-- cravgcanvas - Infinite 2D Zoomable Canvas Window Manager for CravgOS 0.18.0
if CCV then return CCV end
local W = {}
CCV = W
CWM = W
local sw, sh = gfx.init()
if not sw then print("cravgcanvas: " .. tostring(sh)) return end
W.sw, W.sh = sw, sh
W.apps, W.logs = {}, {}
W.is_canvas = true
function W.log(m)
  W.logs[#W.logs + 1] = {tostring(m), os.ms()}
  if #W.logs > 4 then table.remove(W.logs, 1) end
  W.dirty = true
end
function W.damage() W.dirty = true end
function W.damage_all()
  W.dirty = true
  for _, w in ipairs(W.wins or {}) do w.fdirty = true w.cdirty = true end
end

local BASE = {"cwm-util", "cwm-xml", "cwm-xmlf", "cwm-conf", "cwm-win", "cwm-wops", "cwm-deco", "cwm-act", "cwm-ui"}
for _, m in ipairs(BASE) do dofile("/apps/" .. m)(W) end
dofile("/apps/ccv-cam")(W)
dofile("/apps/ccv-loop")(W)

function W.spawn(name, args)
  if os.perf then
    local p = os.perf()
    if p and p.lua_max and p.lua_used and p.lua_used * 10 > p.lua_max * 8 then collectgarbage() end
  end
  local mod = W.apps[name]
  if not mod then
    if not fs.exists("/apps/" .. name) then W.log("not installed: " .. name) return end
    local ok, m = pcall(dofile, "/apps/" .. name)
    if not ok or type(m) ~= "table" or not m.new then W.log(name .. ": " .. tostring(m)) collectgarbage() return end
    W.apps[name], mod = m, m
  end
  if mod.single then
    for _, w in ipairs(W.wins) do
      if w.c.app == name then W.raise(w) W.focus_win(w) W.cam.focus_win(w) return w end
    end
  end
  local ok, c = pcall(mod.new, W, args or "")
  if not ok or not c then W.log(name .. ": " .. tostring(c)) collectgarbage() return end
  c.app, c.class = name, c.class or name
  local ok2, w = pcall(W.add, c)
  if not ok2 or not w then W.log(name .. " add: " .. tostring(w)) collectgarbage() return end
  -- Позиционируем новое окно в центре текущего вида бесконечного холста (со смещением каскада)
  if not w.kind then
    local n = 0
    for _, v in ipairs(W.wins) do if not v.kind then n = n + 1 end end
    local fw, fh = W.fsize(w)
    local cx, cy = W.cam.s2w(W.sw // 2, (W.sh + 28) // 2)
    local off = ((n - 1) % 6) * 34
    w.x = cx - fw // 2 + off
    w.y = cy - fh // 2 + off
    W.dirty = true
  end
  return w
end

W.conf.load()
W.mkcursor()
W.mx, W.my = gfx.mouse()
W.dirty = true

-- Стартовое расположение на бесконечном холсте: Терминал и Файлы рядом для наглядности
W.spawn("cravgterm")
local w2 = W.spawn("cravgfm")
if w2 then w2.x = 690 w2.y = 80 end
W.cam.fit_all()

W.ccv_run()
W.quit = true
CCV = nil
CWM = nil
gfx.close()
