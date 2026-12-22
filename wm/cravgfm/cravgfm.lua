--lua
--needs cravgwm
-- cravgfm - file manager: browse, edit, create, wallpaper. Config: /etc/cravgwm/cravgfm.xml
local M = {}
function M.new(W, args)
 local U, UI, F, G, mn, mx = W.u, W.ui, fs, gfx, math.min, math.max
 local function norm(p) p = U.trim(p or "") while #p > 1 and p:sub(-1) == "/" do p = p:sub(1, -2) end return p == "" and "/" or p end
 local function join(p, n) return p == "/" and ("/" .. n) or (p .. "/" .. n) end
 local c = {title = "files", class = "cravgfm", minw = 320, minh = 200, w = 580, h = 400, bg = 0x1e1e2e, fg = 0xdddddd, sel = 0x2a5caa, dir = 0x66aaff, path = "/", ls = {}, i = 1, top = 0, pw = 200, msg = ""}
 local a, assoc, books = {}, {}, {}
 local function rcfg(init)
  local r = UI.config("cravgfm") or {a = {}, list = function() return {} end} a = r.a
  if init and not c.win then c.w, c.h = U.num(a.width, 580), U.num(a.height, 400) end
  c.bg, c.fg, c.sel, c.dir, c.pw = U.color(a.bg, 0x1e1e2e), U.color(a.fg, 0xdddddd), U.color(a.selbg, 0x2a5caa), U.color(a.dircolor, 0x66aaff), U.num(a.preview, 200)
  assoc = {bmp = "cravgpaint %f", wav = "cravgplay %f", cva = "cravgplay %f"}
  for _, e in ipairs(U.split("txt,md,log,cfg,ini,xml,lua,sh,csv,json", ",")) do assoc[e] = "cravgedit %f" end
  for _, e in ipairs(r:list("assoc")) do assoc[(e.a.ext or ""):lower()] = e.a.command end
  books = r:list("bookmark")
  if #books == 0 then for _, p in ipairs({"/home", "/lua", "/etc/cravgwm", "/docs"}) do books[#books + 1] = {a = {path = p}} end end
  if init then local p = norm(args ~= "" and args or (a.start or "/")) c.path = F.isdir(p) and p or "/" end
 end
 rcfg(true)
 local function is_txt(p) local d = F.read(p) if not d then return false end for i = 1, mn(#d, 256) do if d:byte(i) == 0 then return false end end return true end
 function c:load()
  c.path = norm(c.path) if not F.isdir(c.path) then c.path = "/" end
  local l, hid, d, f, it = F.list(c.path) or {}, U.bool(a.hidden, false), {}, {}, c.path ~= "/" and {{n = "..", dir = true}} or {}
  for _, n in ipairs(l) do if hid or n:sub(1, 1) ~= "." then local t = n:sub(-1) == "/" and d or f t[#t + 1] = n end end
  table.sort(d) table.sort(f)
  for _, n in ipairs(d) do it[#it + 1] = {n = n:sub(1, -2), dir = true} end
  for _, n in ipairs(f) do local t = F.read(join(c.path, n)) it[#it + 1] = {n = n, size = t and #t or 0} end
  c.ls, c.i, c.top = it, U.clamp(c.i, 1, mx(#it, 1)), U.clamp(c.top, 0, mx(0, #it - 1))
  c.title = "files: " .. c.path if c.win then c.win.title = c.title c.win.fdirty = true end
 end
 function c:reload() rcfg(false) c:load() end
 c:load()
 function c:open(it, fe)
  if it.dir then
   if it.n == ".." then local k = #c.path while k > 1 and c.path:sub(k, k) ~= "/" do k = k - 1 end local p = c.path:sub(1, k - 1) c.path = p == "" and "/" or p
   else c.path = join(c.path, it.n) end
   c.i, c.top = 1, 0 c:load() return
  end
  local p, ext = join(c.path, it.n), "" if fe then W.run("cravgedit " .. p) return end
  for k = #it.n, 1, -1 do if it.n:sub(k, k) == "." then ext = it.n:sub(k + 1):lower() break end end
  local cmd = assoc[ext]
  if cmd then local m = cmd:find("%f", 1, true) W.run(m and (cmd:sub(1, m - 1) .. p .. cmd:sub(m + 2)) or (cmd .. " " .. p))
  elseif is_txt(p) then W.run("cravgedit " .. p) else c.msg = "no assoc ." .. ext end
 end
 local function wall() local it = c.ls[c.i] if not it or it.dir or it.n:sub(-4):lower() ~= ".bmp" then c.msg = "select .bmp" return end W.run("cravgbg " .. join(c.path, it.n)) c.msg = "wall: " .. it.n end
 local function del() local it = c.ls[c.i] if not it or it.n == ".." then return end local ok, e = F.remove(join(c.path, it.n)) c.msg = ok and ("del " .. it.n) or tostring(e or "fail") c:load() end
 local function ask(k, lb, d) c.pr = {kind = k, label = lb, inp = UI.input(d)} end
 local BTNS = {{"New", function() ask("new", "New: ", "note.txt") end}, {"Edit", function() local it = c.ls[c.i] if it and not it.dir then c:open(it, true) end end}, {"Mkdir", function() ask("mkdir", "Dir: ", "dir1") end}, {"Del", del}, {"Wall", wall}, {"Reload", function() c:load() c.msg = "reloaded" end}}
 local function pw_(w) return mn(c.pw, mx(80, w // 2)) end
 function c:draw(s, w, h)
  G.fill(0, 0, w, h, c.bg) G.fill(0, 0, w, 24, c.fg, 20)
  local bx, bh, fg, ls = w - 4, {}, c.fg, c.ls c.bhits = bh
  for idx = #BTNS, 1, -1 do local b = BTNS[idx] local bw = #b[1] * 8 + 10 bx = bx - bw G.fill(bx, 3, bw, 18, 0x32324c) G.text(bx + 5, 4, b[1], fg) bh[#bh + 1] = {bx, bw, b[2]} bx = bx - 4 end
  G.text(6, 4, U.fit(c.path, mx(40, bx - 10)), fg)
  local pw, n = pw_(w), mx(1, (h - 52) // 18) local lw = w - pw
  if c.i <= c.top then c.top = c.i - 1 elseif c.i > c.top + n then c.top = c.i - n end
  c.top = mx(0, c.top)
  for r = 1, n do local it = ls[c.top + r] if it then
   local y = 26 + (r - 1) * 18 if c.top + r == c.i then G.fill(2, y, lw - 4, 18, c.sel) end
   G.text(8, y + 1, it.dir and "[" or " ", c.dir) G.text(16, y + 1, U.fit(it.n, mx(24, lw - 96)), it.dir and c.dir or fg)
   if not it.dir then local sz = tostring(it.size) G.text(lw - 8 - #sz * 8, y + 1, sz, fg) end
  end end
  G.fill(lw, 24, 1, h - 48, fg, 60)
  local it = ls[c.i]
  if it and not it.dir then
   local p, e = join(c.path, it.n), it.n:sub(-4):lower()
   if e == ".bmp" then
    local bs = G.bmp(p)
    if bs then local iw, ih = G.sizeof(bs) if iw > 0 and ih > 0 then local k = mn((pw - 12) * 100 // iw, (h - 60) * 100 // ih, 400) if k > 0 then G.scale(bs, lw + 6, 30, iw * k // 100, ih * k // 100) end end G.free(bs) end
   else
    local t, ln, y, pos = F.read(p) or "", 0, 30, 1
    while y < h - 30 and pos <= #t and ln < 40 do local q = t:find("\n", pos, true) or #t + 1 G.text(lw + 6, y, U.fit(t:sub(pos, q - 1), mx(16, pw - 10)), fg) pos, y, ln = q + 1, y + 16, ln + 1 end
   end
  end
  G.fill(0, h - 24, w, 24, fg, 20)
  if c.pr then G.text(6, h - 20, c.pr.label, 0x88ccff) local lx = 6 + #c.pr.label * 8 UI.draw_input(c.pr.inp, lx, h - 20, w - lx - 8, fg)
  else G.text(6, h - 20, U.fit(c.msg ~= "" and c.msg or "Enter open E edit N new W wall F7 mkdir Del rm Alt+1..4", w - 12), fg) end
 end
 function c:key(k, m, ev)
  if c.pr then
   if k == 27 then c.pr = nil return true end
   if k == 10 then
    local pr = c.pr c.pr = nil local nm = U.trim(pr.inp.t)
    if nm ~= "" then
     if #nm > 15 or nm:find("/", 1, true) or nm:find("..", 1, true) then c.msg = "bad or >15 char name" return true end
     local p = join(c.path, nm)
     if pr.kind == "new" then local ok, e = F.write(p, "") c.msg = ok and ("new " .. nm) or tostring(e or "fail") c:load() if ok then W.run("cravgedit " .. p) end
     else c.msg = F.mkdir(p) and ("mkdir " .. nm) or "fail" c:load() end
    end return true
   end return UI.edit(c.pr.inp, k, m, ev)
  end
  local it, b = c.ls[c.i], ev and ev.base or k if b >= 65 and b <= 90 then b = b + 32 end
  if k == term.UP then c.i = mx(1, c.i - 1) elseif k == term.DOWN then c.i = mn(#c.ls, c.i + 1)
  elseif k == 10 and it then c:open(it) elseif k == 8 then c:open({n = "..", dir = true})
  elseif k == term.F1 + 4 then c:load() c.msg = "reloaded" elseif k == term.DEL then del() elseif k == term.F1 + 6 then BTNS[3][2]()
  elseif (m & 14) == 0 and b == 101 and it and not it.dir then c:open(it, true)
  elseif (m & 14) == 0 and b == 110 then BTNS[1][2]() elseif (m & 14) == 0 and b == 119 then wall()
  elseif k >= 49 and k <= 57 and (m & 4) ~= 0 and books[k - 48] then local bp = norm(books[k - 48].a.path or "/") if F.isdir(bp) then c.path = bp c.i, c.top = 1, 0 c:load() else c.msg = "missing " .. bp end
  else return false end
  return true
 end
 function c:mouse(ev)
  if ev.t == "wheel" then c.i = U.clamp(c.i + (ev.wheel > 0 and -3 or 3), 1, mx(#c.ls, 1)) return true end
  if ev.t ~= "down" or ev.btn ~= 1 then return false end
  if ev.y < 24 then for _, h in ipairs(c.bhits or {}) do if ev.x >= h[1] and ev.x < h[1] + h[2] then h[3]() return true end end return true end
  local r = (ev.y - 26) // 18 + 1 local it = c.ls[c.top + r]
  if ev.y >= 26 and it and ev.x < c.w - pw_(c.w) then local now = os.ms() if c.i == c.top + r and c.lc and now - c.lc < 400 then c:open(it) c.lc = nil else c.i = c.top + r c.lc = now end return true end
  return false
 end
 return c
end
return M
