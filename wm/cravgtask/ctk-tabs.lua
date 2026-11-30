--lua
-- ctk-tabs - Spikes and Windows views for cravgtask
local T = {}
local BH, RH, SB = 22, 20, 10

function T.spikes(c, W, w, h, H)
  local U, evs = W.u, c.evs or {}
  local n = #evs
  gfx.fill(0, 30, w, 22, c.card)
  gfx.text(8, 33, "Time    Dur    Tag             dLua   dGFX   Detail", c.dim)
  local rows = H.srows(h)
  c.stop = U.clamp(c.stop, 0, math.max(0, n - rows))
  local dw = math.max(40, w - SB - 386)
  if n == 0 then
    gfx.text(16, 70, "No freezes or memory spikes recorded yet.", c.dim)
  else
    c.ssel = U.clamp(c.ssel, 1, n)
    for r = 1, rows do
      local disp = c.stop + r
      if disp > n then break end
      local e = evs[n - disp + 1]
      local y = 54 + (r - 1) * RH
      if disp == c.ssel then gfx.fill(2, y, w - SB - 4, RH - 1, 0x262e42) end
      local dur = e.dur or 0
      local col = dur >= 40 and c.bad or (dur >= 20 and c.warn or c.cyan)
      gfx.text(8, y + 2, H.fmt_sec(e.t or 0) .. "s", c.dim)
      gfx.text(72, y + 2, string.format("%4dms", dur), col)
      gfx.text(128, y + 2, U.fit(e.tag or "-", 120), c.fg)
      gfx.text(256, y + 2, string.format("%6s", H.fmt_sk(e.dlua or 0)), (e.dlua or 0) >= 128 and c.warn or c.dim)
      gfx.text(312, y + 2, string.format("%6s", H.fmt_sk(e.dgfx or 0)), (e.dgfx or 0) >= 512 and c.warn or c.dim)
      gfx.text(372, y + 2, U.fit(e.detail or "", dw), c.fg)
      H.add_hit(c, 0, y, w - SB, RH, function() c.ssel = disp end)
    end
  end
  local eh = h - 54 - BH - 22
  gfx.fill(w - SB, 54, SB, eh, c.bar)
  if n > rows then
    local sh = math.max(14, eh * rows // n)
    local sy = 54 + (eh - sh) * c.stop // math.max(1, n - rows)
    gfx.fill(w - SB + 2, sy, SB - 4, sh, c.acc)
  end
  local sel_ev = n > 0 and evs[n - c.ssel + 1]
  gfx.fill(0, h - BH - 20, w, 20, c.card)
  gfx.text(8, h - BH - 18, U.fit(sel_ev and ("Detail: " .. (sel_ev.detail or "")) or "Detail: -", w - 16), c.cyan)
end

function T.wins(c, W, w, h, H)
  local U, wins = W.u, W.wins or {}
  local n = #wins
  gfx.fill(0, 28, w, 28, c.card)
  local x = H.btn(c, 8, 32, 64, 20, "Focus", c.acc, c.act.focus)
  H.btn(c, x, 32, 56, 20, "Kill", 0x8a2b2b, c.act.kill)
  local cnt_s = "Windows: " .. n
  gfx.text(w - #cnt_s * 8 - 12, 34, cnt_s, c.dim)

  gfx.fill(0, 56, w, 20, 0x181c28)
  gfx.text(8, 58, "ID    App         Desk  Size       State   Title", c.dim)
  local rows = H.wrows(h)
  c.wtop = U.clamp(c.wtop, 0, math.max(0, n - rows))
  local tw = math.max(40, w - SB - 356)
  c.wsel = U.clamp(c.wsel, 1, math.max(1, n))
  for r = 1, rows do
    local idx = c.wtop + r
    local win = wins[idx]
    if not win then break end
    local y = 78 + (r - 1) * RH
    if idx == c.wsel then gfx.fill(2, y, w - SB - 4, RH - 1, 0x262e42) end
    local st = win.kind or (win.icon and "icon" or (W.focus == win and "focus" or "vis"))
    local scol = st == "focus" and c.ok or (st == "icon" and c.warn or (win.kind and c.dim or c.fg))
    local app = (win.c and win.c.app) or win.class or "?"
    local dk = win.desk == 0 and "all" or tostring(win.desk or 1)
    gfx.text(8, y + 2, string.format("#%-3d", win.id or 0), c.cyan)
    gfx.text(56, y + 2, U.fit(app, 88), c.fg)
    gfx.text(152, y + 2, dk, c.dim)
    gfx.text(200, y + 2, string.format("%dx%d", win.cw or 0, win.ch or 0), c.dim)
    gfx.text(288, y + 2, U.fit(st, 56), scol)
    gfx.text(352, y + 2, U.fit(win.title or "?", tw), c.fg)
    H.add_hit(c, 0, y, w - SB, RH, function() c.wsel = idx end)
  end
  local eh = h - 78 - BH
  gfx.fill(w - SB, 78, SB, eh, c.bar)
  if n > rows then
    local sh = math.max(14, eh * rows // n)
    local sy = 78 + (eh - sh) * c.wtop // math.max(1, n - rows)
    gfx.fill(w - SB + 2, sy, SB - 4, sh, c.acc)
  end
end

return T
