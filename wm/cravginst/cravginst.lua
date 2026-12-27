--lua
--needs cravgwm
-- cravginst - Arch/Void-style graphical OS installer (CravgFS v2, /etc/fstab, /mnt, stas)
local M = {single = true}
local PROFS = {"Desktop", "Full", "Minimal"}
local THEMES = {"dark", "norton", "retro", "amber", "light", "tokyo", "colorblind", "solarized"}

function M.new(W, args)
 local U, UI = W.u, W.ui
 local c = {
  title = "CravgOS Installer - cravginst", class = "cravginst",
  w = 600, h = 440, minw = 480, minh = 320,
  bg = 0x0f141d, pan = 0x161d29, bar = 0x1c2536, acc = 0x1793d1, grn = 0x478061, fg = 0xdbe6f2, dim = 0x7b8ea8,
  user_i = UI.input("user"), host_i = UI.input("cravgos"), foc = 0,
  ru = 1, fmt = true, prof_i = 1, boot_wm = true, wm_i = 1, th_i = 1,
  step = 0, prog = 0, done = false, status = "Arch/Void style setup: configure targets and click Install", hits = {}
 }
 function c:start_install()
  if self.step > 0 then return end
  self.step, self.prog, self.done = 1, 10, false
  self.status = "[1/4] Checking /dev/ata0 disk & filesystem..."
 end
 function c:tick()
  if self.step == 0 then return false end
  if self.step == 1 then
   local dk = os.disks and os.disks() or {}
   if self.fmt and dk.ata and os.mkfs then
    local ok = os.mkfs("/dev/ata0")
    self.status = ok and "[1/4] Formatted /dev/ata0 (CravgFS v2)" or "[1/4] Format skipped (using RAMFS)"
   else self.status = "[1/4] Using existing storage layout" end
   self.prog, self.step = 30, 2
  elseif self.step == 2 then
   if os.mount then os.mount() end
   self.status = "[2/4] Generated /etc/fstab and mounted /mnt"
   self.prog, self.step = 55, 3
  elseif self.step == 3 then
   local p = PROFS[self.prof_i]
   if os.install_pkg then
    if p ~= "Minimal" then os.install_pkg("cravgwm") os.install_pkg("cravgplay") if self.wm_i == 2 then os.install_pkg("cravgcanvas") end end
    if p == "Full" then os.install_pkg("luaide") os.install_pkg("tetris") os.install_pkg("calendar") end
   end
   if not fs.exists("/etc") then fs.mkdir("/etc") end
   fs.write("/etc/wm.conf", self.wm_i == 2 and "cravgcanvas\n" or "cravgwm\n")
   self.status = "[3/4] Installed " .. p .. " profile packages"
   self.prog, self.step = 82, 4
  elseif self.step == 4 then
   local usr, hst = U.trim(self.user_i.t), U.trim(self.host_i.t)
   if usr == "" then usr = "user" end if hst == "" then hst = "cravgos" end
   if os.apply_install then os.apply_install(usr, hst, self.ru, self.th_i, self.boot_wm and "wmboot" or "textboot") end
   self.status, self.prog, self.step, self.done = "[4/4] Install complete! Saved to /mnt & ATA.", 100, 0, true
  end
  return true
 end
 function c:resize(w, h) self.w, self.h = w, h end
 local function btn(x, y, bw, bh, lbl, bg, fn)
  gfx.fill(x, y, bw, bh, bg)
  gfx.text(x + (bw - #lbl * 8) // 2, y + (bh - 16) // 2, lbl, 0xffffff)
  c.hits[#c.hits + 1] = {x, y, bw, bh, fn}
  return x + bw + 4
 end
 function c:draw(s, w, h)
  gfx.fill(0, 0, w, h, self.bg)
  gfx.fill(0, 0, w, 28, self.bar)
  gfx.text(10, 6, "CravgOS " .. (CRAVGOS_VERSION or "0.10.0") .. " Installer  [Arch / Void Linux Model]", self.acc)
  self.hits = {}
  local dk = os.disks and os.disks() or {}
  local mnts = os.mounts and os.mounts() or {}
  local dtxt = dk.ata and ("ATA: /dev/ata0 (" .. dk.size_mib .. " MiB) fmt:" .. (dk.formatted and "yes" or "no") .. " mnt:" .. (dk.mounted and "yes" or "no"))
   or ("ATA: no disk (RAMFS + virtual /mnt, RAM " .. tostring(dk.ram_mib or 0) .. " MiB)")
  gfx.text(10, 34, U.fit(dtxt, w - 20), dk.ata and 0x4ade80 or 0xfacc15)

  local lx, lw, ly = 10, (w * 54) // 100 - 14, 56
  UI.box(lx, ly, lw, h - ly - 64, self.pan, 0x263246)
  local rx, rw = lx + lw + 8, w - (lx + lw + 18)
  UI.box(rx, ly, rw, h - ly - 64, self.pan, 0x263246)

  local y = ly + 8
  gfx.text(lx + 8, y, "1. Identity & Locale", self.acc) y = y + 22
  gfx.text(lx + 10, y + 2, "User:", self.fg)
  UI.box(lx + 62, y, lw - 72, 20, 0x0b0f17, self.foc == 1 and self.acc or 0x334155)
  UI.draw_input(self.user_i, lx + 66, y + 2, lw - 80, self.fg, 1, self.acc)
  self.hits[#self.hits + 1] = {lx + 62, y, lw - 72, 20, function() self.foc = 1 end}
  y = y + 24

  gfx.text(lx + 10, y + 2, "Host:", self.fg)
  UI.box(lx + 62, y, lw - 72, 20, 0x0b0f17, self.foc == 2 and self.acc or 0x334155)
  UI.draw_input(self.host_i, lx + 66, y + 2, lw - 80, self.fg, 1, self.acc)
  self.hits[#self.hits + 1] = {lx + 62, y, lw - 72, 20, function() self.foc = 2 end}
  y = y + 26

  gfx.text(lx + 10, y + 2, "Keymap:", self.fg)
  btn(lx + 74, y, 120, 20, self.ru == 1 and "RU + EN (F12)" or "US English", 0x293548, function() self.ru = 1 - self.ru end)
  y = y + 28

  gfx.text(lx + 8, y, "2. Storage (/dev/ata0 -> /mnt)", self.acc) y = y + 22
  btn(lx + 10, y, lw - 20, 20, "Format CravgFS v2: " .. (self.fmt and "[YES]" or "[NO]"), self.fmt and self.grn or 0x334155, function() self.fmt = not self.fmt end)
  y = y + 24
  local bx = lx + 10
  bx = btn(bx, y, 50, 20, "mkfs", 0x7c2d12, function() self.status = (os.mkfs and os.mkfs("/dev/ata0")) and "mkfs /dev/ata0 ok" or "mkfs failed (no ATA)" end)
  bx = btn(bx, y, 88, 20, "Mount /mnt", 0x1e3a5f, function() self.status = (os.mount and os.mount("/dev/ata0", "/mnt")) and "mounted /mnt" or "mount failed" end)
  bx = btn(bx, y, 72, 20, "Mount -a", 0x1e3a5f, function() if os.mount then os.mount() end self.status = "fstab mount -a done" end)
  btn(bx, y, 60, 20, "Umount", 0x475569, function() if os.umount then os.umount("/mnt") end self.status = "unmounted /mnt" end)
  y = y + 28

  gfx.text(lx + 8, y, "3. Software, Theme & Boot", self.acc) y = y + 22
  btn(lx + 10, y, lw - 20, 20, "Profile: " .. PROFS[self.prof_i], 0x293548, function() self.prof_i = (self.prof_i % #PROFS) + 1 end)
  y = y + 24
  local bx2 = lx + 10
  bx2 = btn(bx2, y, 114, 20, "Boot:" .. (self.boot_wm and "wm" or "text"), self.boot_wm and 0x1d4ed8 or 0x334155, function() self.boot_wm = not self.boot_wm end)
  bx2 = btn(bx2, y, 108, 20, "WM:" .. (self.wm_i == 2 and "Canvas" or "Classic"), self.wm_i == 2 and 0x0f766e or 0x293548, function() self.wm_i = 3 - self.wm_i end)
  btn(bx2, y, math.max(66, lw - 246), 20, THEMES[self.th_i], 0x293548, function() self.th_i = (self.th_i % #THEMES) + 1 end)

  local ry = ly + 8
  gfx.text(rx + 8, ry, "/etc/fstab", self.acc) ry = ry + 18
  local fstab = fs.read("/etc/fstab") or "# /etc/fstab not created yet\n# click Mount -a or Install"
  for _, ln in ipairs(U.split(fstab, "\n")) do
   if ln ~= "" and ry < h - 180 then gfx.text(rx + 8, ry, U.fit(ln, rw - 16), self.fg) ry = ry + 15 end
  end
  ry = ry + 8
  gfx.text(rx + 8, ry, "Active Mounts (lsblk/mount)", self.grn) ry = ry + 18
  for _, m in ipairs(mnts) do
   if ry < h - 76 then gfx.text(rx + 8, ry, U.fit(m.dev .. " -> " .. m.target .. " (" .. m.fstype .. ")", rw - 16), self.dim) ry = ry + 15 end
  end

  local py = h - 56
  gfx.fill(10, py, w - 20, 8, 0x1e293b)
  if self.prog > 0 then gfx.fill(10, py, ((w - 20) * self.prog) // 100, 8, self.done and 0x22c55e or self.acc) end
  gfx.text(10, py + 12, U.fit(self.status, w - 240), self.done and 0x4ade80 or self.fg)

  if self.done and os.reboot then btn(w - 216, h - 32, 96, 24, "Reboot", 0x15803d, function() os.reboot() end) end
  btn(w - 114, h - 32, 104, 24, self.step > 0 and "Working..." or "Install", self.step > 0 and 0x475569 or self.acc, function() self:start_install() end)
 end
 function c:key(k, m, ev)
  if k == 9 then self.foc = (self.foc % 2) + 1 return true end
  if self.foc == 1 then if k == 10 then self.foc = 2 return true end return UI.edit(self.user_i, k, m, ev)
  elseif self.foc == 2 then if k == 10 then self.foc = 0 return true end return UI.edit(self.host_i, k, m, ev) end
  return false
 end
 function c:mouse(ev)
  if ev.t ~= "down" or ev.btn ~= 1 then return false end
  self.foc = 0
  for _, h in ipairs(self.hits or {}) do if U.inside(ev.x, ev.y, h[1], h[2], h[3], h[4]) then h[5]() return true end end
  return true
 end
 return c
end
return M
