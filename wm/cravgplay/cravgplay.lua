--lua
--needs cravgwm
-- cravgplay - Audio/Video Player (AC'97, SB16, PIT WAV & CVA1)
local M = {single = true}

local function fmt_ms(ms)
 ms = ms or 0 local s = ms // 1000
 return (s // 60) .. ":" .. string.format("%02d", s % 60) .. "." .. ((ms % 1000) // 100)
end

function M.new(W, args)
 local U, UI, A = W.u, W.ui, audio
 local c = {title = "cravgplay", class = "cravgplay", w = 480, h = 340, minw = 340, minh = 240,
  bg = 0x11151f, bar = 0x222a3d, acc = 0x38bdf8, fg = 0xe2e8f0, dim = 0x8091ab,
  loop = false, vs = nil, vframe = -1, cva = nil, hits = {}, inp = UI.input("/home/intro.cva"), ask = false, msg = "ready"}

 local function free_vs() if c.vs then pcall(gfx.free, c.vs) c.vs = nil end c.vframe = -1 end
 local function sync()
  if type(A) ~= "table" then return end
  c.cva = A.cva_info and A.cva_info() or nil
  if c.cva and c.cva.w and c.cva.h then
   local sw, sh = c.vs and gfx.sizeof(c.vs) or 0, 0
   if not c.vs or sw ~= c.cva.w or sh ~= c.cva.h then free_vs() c.vs = gfx.surface(c.cva.w, c.cva.h) end
  else free_vs() end
 end
 function c:play_path(p)
  p = U.trim(p or "") if p == "" or type(A) ~= "table" then return end
  free_vs()
  local ok, kind = A.play(p, c.loop)
  if ok then c.inp = UI.input(p) sync() c.msg = "playing (" .. tostring(kind) .. "): " .. p else c.msg = tostring(kind or "err") end
 end
 function c:demo(k)
  if type(A) ~= "table" then return end
  free_vs()
  local ok, tp = A.demo(k, c.loop)
  if ok then sync() c.msg = "demo (" .. tostring(tp) .. ")" else c.msg = tostring(tp or "err") end
 end
 function c:close() free_vs() if type(A) == "table" and A.stop then pcall(A.stop) end end
 function c:apply(a)
  a = U.trim(a or "")
  if self.win then if self.win.icon then W.restore(self.win) else W.raise(self.win) W.focus_win(self.win) end end
  if a == "demo" or a == "wav" then c:demo("wav") elseif a == "cva" or a == "video" then c:demo("cva") elseif a ~= "" then c:play_path(a) end
 end
 function c:resize(w, h) self.w, self.h = w, h end
 function c:tick()
  if type(A) ~= "table" then return false end
  local inf = A.info()
  if inf.playing and not inf.paused then if A.step then A.step() end return true end
  return false
 end
 local function btn(x, y, bw, bh, lbl, bg, fn)
  gfx.fill(x, y, bw, bh, bg)
  gfx.text(x + (bw - #lbl * 8) // 2, y + (bh - 16) // 2, lbl, 0xffffff)
  c.hits[#c.hits + 1] = {x, y, bw, bh, fn}
  return x + bw + 4
 end
 function c:draw(s, w, h)
  gfx.fill(0, 0, w, h, self.bg)
  local has = type(A) == "table" and A.info ~= nil
  local inf = has and A.info() or {name = "No audio", rate = 0, vol = 0, playing = false, paused = false, pos = 0, dur = 0, media = ""}
  self.hits = {}
  gfx.fill(0, 0, w, 26, self.bar)
  gfx.text(8, 5, U.fit("Audio: " .. tostring(inf.name) .. " (" .. tostring(inf.rate) .. "Hz)", w - 130), self.acc)
  local vs = (inf.muted and "MUTE " or "Vol:") .. tostring(inf.vol) .. "%"
  gfx.text(w - #vs * 8 - 8, 5, vs, inf.muted and 0xf87171 or self.fg)

  local bx = 6
  bx = btn(bx, 30, 76, 20, "Demo WAV", 0x254060, function() self:demo("wav") end)
  bx = btn(bx, 30, 82, 20, "Demo CVA", 0x2a4d5c, function() self:demo("cva") end)
  bx = btn(bx, 30, 78, 20, "chime.wav", 0x2d374e, function() self:play_path("/home/chime.wav") end)
  bx = btn(bx, 30, 78, 20, "intro.cva", 0x2d374e, function() self:play_path("/home/intro.cva") end)
  btn(w - 58, 30, 52, 20, self.ask and "Hide" or "Open", self.ask and 0x3b4d70 or 0x2d374e, function() self.ask = not self.ask end)

  local top_y = 54
  if self.ask then
   UI.box(6, top_y, w - 64, 20, 0x0b0e16, self.acc)
   UI.draw_input(self.inp, 10, top_y + 2, w - 72, self.fg, 1, self.acc)
   btn(w - 54, top_y, 48, 20, "Load", 0x2563eb, function() self.ask = false self:play_path(self.inp.t) end)
   top_y = top_y + 24
  end

  local ch, vx, vy, vw = 62, 8, top_y + 2, w - 16
  local vh = math.max(48, h - top_y - ch - 8)
  UI.box(vx, vy, vw, vh, 0x070a12, 0x28324a)
  if self.cva and self.vs then
   local fps, nf = math.max(1, self.cva.fps or 8), math.max(1, self.cva.nframes or 1)
   local fi = inf.playing and (((inf.pos or 0) * fps // 1000) % nf) or math.max(0, self.vframe)
   if fi ~= self.vframe and A.cva_frame(self.vs, fi) then self.vframe = fi end
   local cw, ch2 = self.cva.w, self.cva.h
   local sc = math.max(1, math.min((vw - 8) // cw, (vh - 20) // ch2))
   local dw, dh = cw * sc, ch2 * sc
   gfx.scale(self.vs, vx + (vw - dw) // 2, vy + (vh - dh - 14) // 2, dw, dh, 255)
   gfx.text(vx + 6, vy + vh - 16, U.fit("CVA1 " .. cw .. "x" .. ch2 .. " F:" .. (fi + 1) .. "/" .. nf .. " " .. fps .. "fps", vw - 12), self.dim)
  else
   local nb, bw, by, mb = 16, math.max(8, (vw - 32) // 16), vy + vh - 26, math.max(12, vh - 46)
   local t = (inf.playing and not inf.paused) and (os.ms() // 70) or 0
   for i = 0, nb - 1 do
    local a = 4
    if inf.playing and not inf.paused then local ph = (t + i * 5) % 16 a = 6 + ((ph < 8 and ph + 2 or 17 - ph) * (mb - 8)) // 10 end
    gfx.fill(vx + 16 + i * bw, by - a, math.max(2, bw - 3), a, i % 3 == 0 and 0x38bdf8 or (i % 3 == 1 and 0x4ade80 or 0xa78bfa))
   end
   gfx.text(vx + 10, vy + 8, U.fit(inf.media ~= "" and inf.media or "Select a preset or file", vw - 20), 0xffffff)
  end

  local sy, sx, sw = h - ch, 10, w - 20
  local dur, pos = math.max(1, inf.dur or 0), U.clamp(inf.pos or 0, 0, math.max(1, inf.dur or 0))
  gfx.fill(sx, sy + 2, sw, 8, 0x242c40)
  if inf.dur and inf.dur > 0 then gfx.fill(sx, sy + 2, math.max(2, (sw * pos) // dur), 8, self.acc) end
  self.hits[#self.hits + 1] = {sx, sy, sw, 14, function(mx) if has and inf.dur and inf.dur > 0 then A.seek(((mx - sx) * inf.dur) // sw) end end}
  gfx.text(sx, sy + 14, fmt_ms(pos) .. " / " .. fmt_ms(inf.dur or 0), self.dim)
  local st = inf.playing and (inf.paused and "PAUSED" or "PLAYING") or "STOPPED"
  gfx.text(w - #st * 8 - 10, sy + 14, st, inf.playing and (inf.paused and 0xfacc15 or 0x4ade80) or self.dim)

  local cy = h - 30
  bx = 8
  bx = btn(bx, cy, 54, 22, (inf.playing and not inf.paused) and "Pause" or "Play", inf.playing and 0x1d4ed8 or 0x2563eb, function()
   if not has then return end
   if inf.playing then A.pause() elseif inf.media ~= "" then A.pause(false) else self:demo("wav") end
  end)
  bx = btn(bx, cy, 46, 22, "Stop", 0x993333, function() if has then A.stop() end end)
  bx = btn(bx, cy, 46, 22, "Loop", self.loop and 0x15803d or 0x32394e, function() self.loop = not self.loop end)
  bx = btn(bx, cy, 46, 22, "Mute", inf.muted and 0xb91c1c or 0x32394e, function() if has then A.volume(inf.muted and 80 or 0) end end)
  bx = btn(bx, cy, 30, 22, "V-", 0x32394e, function() if has then A.volume(math.max(0, inf.vol - 15)) end end)
  bx = btn(bx, cy, 30, 22, "V+", 0x32394e, function() if has then A.volume(math.min(100, inf.vol + 15)) end end)
  btn(w - 54, cy, 46, 22, "Beep", 0x475569, function() if has then A.tone(660, 140) end end)
 end
 function c:key(k, m, ev)
  if self.ask then if k == 27 then self.ask = false return true elseif k == 10 then self.ask = false self:play_path(self.inp.t) return true end return UI.edit(self.inp, k, m, ev) end
  local b, has = ev and ev.base or k, type(A) == "table"
  if b >= 65 and b <= 90 then b = b + 32 end
  if k == 32 then if has then if A.info().playing then A.pause() else self:demo("wav") end end return true
  elseif b == 115 and has then A.stop() return true
  elseif b == 108 then self.loop = not self.loop return true
  elseif b == 109 and has then A.volume(A.info().vol > 0 and 0 or 80) return true
  elseif (k == 43 or k == 61) and has then A.volume(math.min(100, A.info().vol + 10)) return true
  elseif k == 45 and has then A.volume(math.max(0, A.info().vol - 10)) return true
  elseif k == term.LEFT and has then A.seek(math.max(0, A.info().pos - 500)) return true
  elseif k == term.RIGHT and has then A.seek(A.info().pos + 500) return true end
  return false
 end
 function c:mouse(ev)
  if ev.t ~= "down" or ev.btn ~= 1 then return false end
  for _, h in ipairs(self.hits or {}) do if U.inside(ev.x, ev.y, h[1], h[2], h[3], h[4]) then h[5](ev.x, ev.y) return true end end
  return true
 end
 args = U.trim(args or "") if args ~= "" then c:apply(args) else sync() end
 return c
end
return M
