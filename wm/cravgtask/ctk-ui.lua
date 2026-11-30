--lua
-- ctk-ui - UI renderer for cravgtask (header, Overview, delegates Spikes & Windows to ctk-tabs)
local D = {}
local TABS = dofile("/apps/ctk-tabs")
local TH, BH, RH = 28, 22, 20

function D.srows(h) return math.max(1, (h - 54 - BH - 22) // RH) end
function D.wrows(h) return math.max(1, (h - 78 - BH) // RH) end

local function add_hit(c, x, y, w, h, fn)
  local n = (c.nhits or 0) + 1
  c.nhits = n
  local r = c.hits[n]
  if r then r[1], r[2], r[3], r[4], r[5] = x, y, w, h, fn
  else c.hits[n] = {x, y, w, h, fn} end
end

local function btn(c, x, y, bw, bh, lbl, bg, fn)
  gfx.fill(x, y, bw, bh, bg)
  gfx.text(x + (bw - #lbl * 8) // 2, y + (bh - 16) // 2, lbl, 0xffffff)
  add_hit(c, x, y, bw, bh, fn)
  return x + bw + 4
end

local function bar(c, x, y, bw, bh, num, den, col)
  gfx.fill(x, y, bw, bh, c.bd)
  gfx.fill(x + 1, y + 1, bw - 2, bh - 2, 0x0f1219)
  if den > 0 and num > 0 then
    local fw = math.min(bw - 2, math.max(2, (bw - 2) * num // den))
    gfx.fill(x + 1, y + 1, fw, bh - 2, col)
  end
end

local function pct_col(c, num, den, base)
  if den <= 0 then return base end
  local p = num * 100 // den
  if p >= 85 then return c.bad elseif p >= 65 then return c.warn end
  return base
end

local function fmt_mib(kib)
  return string.format("%d.%d", kib // 1024, (kib % 1024) * 10 // 1024)
end

local function fmt_sec(ms)
  return string.format("%4d.%d", ms // 1000, (ms % 1000) // 100)
end

local function fmt_sk(v)
  return (v > 0 and "+" or "") .. tostring(v) .. "K"
end

local function draw_over(c, W, w, h)
  local U, p, maxy = W.u, c.perf or {}, h - BH - 4
  local fps, fms = p.fps or 0, p.frame_ms or 0
  local fcol = fms >= 40 and c.bad or (fms >= 20 and c.warn or c.ok)
  gfx.text(8, 34, U.fit(string.format("FPS:%3d  Frame:%3dms (peak %3dms)  Spikes:%2d  Web:%s",
    fps, fms, p.peak_frame_ms or fms, p.spike_count or #c.evs, tostring(p.web_state or "idle")), w - 16), fcol)
  gfx.text(8, 52, U.fit(string.format("Poll:%2dms  Tick:%2dms  Render:%2dms  Flip:%2dms  GC:%2dms",
    p.poll_ms or 0, p.tick_ms or 0, p.render_ms or 0, p.flip_ms or 0, p.gc_ms or 0), w - 16), c.fg)

  local gx, gy, gw, gh = 8, 72, w - 16, 74
  gfx.fill(gx, gy, gw, gh, c.bd)
  gfx.fill(gx + 1, gy + 1, gw - 2, gh - 2, 0x0f1219)
  local smax = 60
  for i = 1, 50 do if (c.fhist[i] or 0) > smax then smax = c.fhist[i] end end
  local y20 = gy + gh - 2 - (20 * (gh - 4) // smax)
  local y40 = gy + gh - 2 - (40 * (gh - 4) // smax)
  gfx.fill(gx + 1, y20, gw - 2, 1, 0x3b3518)
  gfx.fill(gx + 1, y40, gw - 2, 1, 0x451c1c)
  local cw = math.max(2, (gw - 6) // 50)
  local bw = cw > 2 and cw - 1 or cw
  for i = 0, 49 do
    local idx = ((c.fidx + i) % 50) + 1
    local v = c.fhist[idx] or 0
    local bh = v > 0 and math.min(gh - 4, math.max(2, v * (gh - 4) // smax)) or 1
    local col = v >= 40 and c.bad or (v >= 20 and c.warn or (v > 0 and c.ok or 0x252b3b))
    gfx.fill(gx + 3 + i * cw, gy + gh - 2 - bh, bw, bh, col)
  end
  gfx.text(gx + 6, gy + 3, U.fit("50 frames (ms)  <20 ok  20-39 warn  >=40 bad  top=" .. smax .. "ms", gw - 12), c.dim)

  local y = 154
  if y + 36 > maxy then return end
  local lu, lm = p.lua_used or 0, p.lua_max or 2560
  gfx.text(8, y, U.fit(string.format("Lua Heap: %d / %d KiB  FreeList:%dK  GC:%d (%dms, max %dms)",
    lu, lm, p.lua_freelist or p.lua_free or 0, p.gc_count or 0, p.gc_total_ms or 0, p.gc_max_ms or 0), w - 16), c.fg)
  bar(c, 8, y + 18, w - 16, 12, lu, lm, pct_col(c, lu, lm, 0x4c8bf5))
  y = y + 34

  if y + 26 <= maxy then
    gfx.fill(8, y, w - 16, 24, 0x0f1219)
    for i = 0, 49 do
      local idx = ((c.fidx + i) % 50) + 1
      local v = c.lhist[idx] or 0
      local bh = v > 0 and math.min(20, math.max(2, v * 20 // math.max(1, lm))) or 1
      gfx.fill(10 + i * cw, y + 22 - bh, bw, bh, v > 0 and 0x4c8bf5 or 0x252b3b)
    end
    gfx.text(12, y + 2, "Lua KiB trend", c.dim)
    y = y + 28
  end

  if y + 34 > maxy then return end
  local gu, gt = p.gfx_used or 0, p.gfx_total or 0
  gfx.text(8, y, U.fit(string.format("GFX Surf: %s / %s MiB (%d/%d KiB)  Slots: %d / %d",
    fmt_mib(gu), fmt_mib(gt), gu, gt, p.gfx_slots or 0, p.gfx_maxs or 192), w - 16), c.fg)
  bar(c, 8, y + 18, w - 16, 12, gu, math.max(1, gt), pct_col(c, gu, math.max(1, gt), 0x38b2ac))
  y = y + 34

  if y + 34 > maxy then return end
  local ru, rt = p.ram_used_kib or 0, p.ram_kib or ((p.ram_total_mib or 0) * 1024)
  gfx.text(8, y, U.fit(string.format("RAM: %d / %d KiB (%d MiB, kern %dK)  RAMFS: %d/%d files (%d B)",
    ru, rt, p.ram_total_mib or 0, p.kernel_kib or 0, p.fs_files or 0, p.fs_max_files or 128, p.fs_bytes or 0), w - 16), c.fg)
  bar(c, 8, y + 18, (w - 24) // 2, 12, ru, math.max(1, rt), pct_col(c, ru, math.max(1, rt), 0x805ad5))
  bar(c, 16 + (w - 24) // 2, y + 18, (w - 24) // 2, 12, p.fs_files or 0, p.fs_max_files or 128,
    pct_col(c, p.fs_files or 0, p.fs_max_files or 128, 0xd69e2e))
  y = y + 34

  if y + 18 <= maxy then
    gfx.text(8, y, "Recent Freezes & Spikes:", c.cyan)
    y = y + 18
    local evs = c.evs or {}
    if #evs == 0 then
      if y + 16 <= maxy then gfx.text(14, y, "none recorded", c.dim) end
    else
      for i = #evs, math.max(1, #evs - 2), -1 do
        if y + 16 > maxy then break end
        local e = evs[i]
        local line = string.format("%ss %4dms %-14s dL:%s dG:%s %s",
          fmt_sec(e.t or 0), e.dur or 0, e.tag or "?", fmt_sk(e.dlua or 0), fmt_sk(e.dgfx or 0), e.detail or "")
        gfx.text(12, y, U.fit(line, w - 20), (e.dur or 0) >= 40 and c.bad or c.warn)
        y = y + 16
      end
    end
  end
end

local H = {add_hit = add_hit, btn = btn, srows = D.srows, wrows = D.wrows, fmt_sec = fmt_sec, fmt_sk = fmt_sk}

function D.draw(c, W, w, h)
  c.nhits = 0
  gfx.fill(0, 0, w, h, c.bg)
  gfx.fill(0, 0, w, TH, c.bar)
  gfx.fill(0, TH - 1, w, 1, c.bd)

  local x = 6
  x = btn(c, x, 4, 72, 20, "Overview", c.tab == "over" and c.acc or 0x32394e, function() c.tab = "over" end)
  x = btn(c, x, 4, 56, 20, "Spikes", c.tab == "spikes" and c.acc or 0x32394e, function() c.tab = "spikes" c.act.sample() end)
  btn(c, x, 4, 64, 20, "Windows", c.tab == "wins" and c.acc or 0x32394e, function() c.tab = "wins" end)

  local rx = w - 54
  btn(c, rx, 4, 48, 20, "Clear", 0x5c2b2b, c.act.clear)
  rx = rx - 100
  btn(c, rx, 4, 96, 20, "Dump AI Log", 0x2e5849, c.act.dump)
  rx = rx - 60
  btn(c, rx, 4, 56, 20, "GC Now", 0x3a324c, c.act.gc)

  if c.tab == "over" then draw_over(c, W, w, h)
  elseif c.tab == "spikes" then TABS.spikes(c, W, w, h, H)
  else TABS.wins(c, W, w, h, H) end

  gfx.fill(0, h - BH, w, BH, c.bar)
  gfx.fill(0, h - BH, w, 1, c.bd)
  local hint = c.tab == "wins" and "Enter:Focus Del:Kill" or "1-3:Tab G:GC D:Dump"
  gfx.text(8, h - BH + 3, W.u.fit(c.msg, w - #hint * 8 - 20), c.fg)
  gfx.text(w - #hint * 8 - 8, h - BH + 3, hint, c.dim)
end

return D
