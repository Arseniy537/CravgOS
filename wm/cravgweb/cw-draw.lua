--lua
-- cw-draw - viewport, toolbar, theme config, colors, hit-testing, and image rendering for cravgweb
return function(W, c, UI, N, vrows)
  local U, G = W.u, c.G
  local D = {}
  local PAL = {[0x07] = "fg", [0x08] = "dim", [0x0A] = "bul", [0x0B] = "lk", [0x0E] = "hd", [0x0F] = "bd"}
  local VMAP = {[0xCCCCCC] = "fg", [0xE0E6F0] = "fg", [0x888888] = "dim", [0x7A849E] = "dim", [0x55DD88] = "bul", [0x55FF55] = "bul", [0x66B3FF] = "lk", [0x55FFFF] = "lk", [0xFFD166] = "hd", [0xFFFF55] = "hd", [0xFFFFFF] = "bd"}

  function D.reload()
    local root = UI.config("cravgweb")
    local a = (root and root.a) or {}
    c.home = (a.homepage and a.homepage ~= "") and a.homepage or "about:start"
    c.sc = U.clamp(U.num(a.scale, 1), 1, 2)
    c.bg, c.barbg, c.fg = U.color(a.bg, 0x181b24), U.color(a.barbg, 0x232836), U.color(a.fg, 0xe0e6f0)
    c.c_lk, c.c_hd, c.c_bd = U.color(a.link, 0x66b3ff), U.color(a.head, 0xffd166), U.color(a.bold, 0xffffff)
    c.c_bul, c.c_dim, c.acc = U.color(a.bullet, 0x66dd88), U.color(a.dim, 0x7a849e), U.color(a.accent, 0x2a5caa)
    c.bmk = {}
    if root then
      for _, b in ipairs(root:list("bookmark")) do
        if b.a.url and b.a.url ~= "" then c.bmk[#c.bmk + 1] = {name = b.a.name or b.a.url, url = b.a.url} end
      end
    end
    if #c.bmk == 0 then
      c.bmk = {{name = "Start Page", url = "about:start"}, {name = "Example", url = "http://example.com"}, {name = "Commands Doc", url = "file:///docs/commands.txt"}}
    end
  end

  function D.color(r)
    if r.lk and r.lk > 0 then return c.c_lk or 0x66b3ff end
    local k = PAL[r.c] or VMAP[r.c] or r.c
    if k == "hd" then return c.c_hd or 0xffd166 elseif k == "bd" then return c.c_bd or 0xffffff
    elseif k == "bul" then return c.c_bul or 0x66dd88 elseif k == "dim" then return c.c_dim or 0x7a849e
    elseif k == "lk" then return c.c_lk or 0x66b3ff elseif type(k) == "number" and k > 15 then return k end
    return c.fg or 0xe0e6f0
  end

  function D.img_box(im, w)
    if not im.surf or not im.w or not im.h or im.w <= 0 or im.h <= 0 then return nil end
    local lh = 16 * c.sc
    local mw, mh = math.max(16, w - G.SB - G.PAD * 2), math.max(lh, (im.rows or 1) * lh)
    local dw, dh = im.w, im.h
    if dw > mw then dh = math.max(1, dh * mw // dw) dw = mw end
    if dh > mh then dw = math.max(1, dw * mh // dh) dh = mh end
    return G.PAD, G.TH + 4 + (im.line - 1 - c.top) * lh, dw, dh
  end

  function D.hit(x, y)
    if y < G.TH or y >= c.h - G.BH or x >= c.w - G.SB then return nil end
    for _, im in ipairs(c.imgs or {}) do
      if im.lk and im.lk > 0 then
        local px, py, dw, dh = D.img_box(im, c.w)
        if px and U.inside(x, y, px, py, dw, dh) then return im.lk end
      end
    end
    local ln = c.lines[c.top + (y - G.TH - 4) // (16 * c.sc) + 1]
    if not ln then return nil end
    local col, pos = (x - G.PAD) // (8 * c.sc), 0
    if col < 0 then return nil end
    for _, r in ipairs(ln) do
      local t = r.t or ""
      if col >= pos and col < pos + #t then return (r.lk and r.lk > 0) and r.lk or nil end
      pos = pos + #t
    end
  end

  function D.draw(s, w, h, LBTNS)
    local TH, BH, SB, PAD = G.TH, G.BH, G.SB, G.PAD
    gfx.fill(0, 0, w, h, c.bg)
    gfx.fill(0, 0, w, TH, c.barbg)
    local bx = 4 c.bhits = {}
    for _, b in ipairs(LBTNS) do
      local bw = #b[1] * 8 + 10
      gfx.fill(bx, 4, bw, 20, (b[1] == "Bmk" and c.bmk_open) and c.acc or 0x32394e)
      gfx.text(bx + 5, 6, b[1], c.fg)
      c.bhits[#c.bhits + 1] = {bx, bw, b[2]}
      if b[1] == "Bmk" then c.bmk_x = bx end
      bx = bx + bw + 4
    end
    local gw, gx = 30, w - 34
    gfx.fill(gx, 4, gw, 20, c.acc)
    gfx.text(gx + 7, 6, "Go", 0xffffff)
    c.bhits[#c.bhits + 1] = {gx, gw, function() N.go(c.inp.t) end}
    local rx = gx
    if c.loading then
      local sw = 42 rx = rx - sw - 4
      gfx.fill(rx, 4, sw, 20, 0x993333)
      gfx.text(rx + 5, 6, "Stop", 0xffffff)
      c.bhits[#c.bhits + 1] = {rx, sw, function() N.stop() end}
    end
    if #(c.imgs or {}) > 0 and type(web) == "table" and web.dl_save_img then
      local sw = 62 rx = rx - sw - 4
      gfx.fill(rx, 4, sw, 20, 0x2e5849)
      gfx.text(rx + 4, 6, "SaveImg", 0xffffff)
      c.bhits[#c.bhits + 1] = {rx, sw, function() N.dl_act("saveimg/1") end}
    end
    local ux, uw = bx, math.max(40, rx - bx - 4)
    c.uhit = {ux, uw}
    UI.box(ux, 4, uw, 20, 0x10131a, c.url_focus and c.acc or 0x3b4258)
    UI.draw_input(c.inp, ux + 4, 6, uw - 8, c.fg, 1, c.acc)

    local sc, lh, cw, rows = c.sc, 16 * c.sc, 8 * c.sc, vrows(h)
    gfx.clip(0, TH, w - SB, h - TH - BH)
    for r = 1, rows do
      local ln = c.lines[c.top + r]
      if ln then
        local px, py = PAD, TH + 4 + (r - 1) * lh
        for _, seg in ipairs(ln) do
          local txt = seg.t or ""
          if txt ~= "" then
            local tw = #txt * cw
            local hov = seg.lk and seg.lk > 0 and seg.lk == c.hlink
            if hov then gfx.fill(px, py, tw, lh, c.acc, 110) end
            gfx.text(px, py, txt, hov and 0xffffff or D.color(seg), sc)
            if seg.lk and seg.lk > 0 then gfx.fill(px, py + lh - sc, tw, sc, hov and 0xffffff or c.c_lk) end
            px = px + tw
          end
        end
      end
    end
    for _, im in ipairs(c.imgs or {}) do
      local px, py, dw, dh = D.img_box(im, w)
      if px and py + dh > TH and py < h - BH then
        gfx.fill(px, py, math.max(dw, w - SB - px), lh, c.bg)
        if im.lk and im.lk > 0 then
          if im.lk == c.hlink then gfx.fill(px - 2, py - 2, dw + 4, dh + 4, c.acc)
          else gfx.fill(px, py + dh, dw, 1, c.c_lk) end
        end
        if dw == im.w and dh == im.h then gfx.blit(im.surf, px, py, 255)
        else gfx.scale(im.surf, px, py, dw, dh, 255) end
      end
    end
    gfx.clip()

    local eh = h - TH - BH
    gfx.fill(w - SB, TH, SB, eh, c.barbg)
    if #c.lines > rows then
      local sh = math.max(16, eh * rows // #c.lines)
      gfx.fill(w - SB + 2, TH + (eh - sh) * c.top // math.max(1, #c.lines - rows), SB - 4, sh, c.acc)
    end
    if c.bmk_open then
      local bw, bh = math.min(280, w - 16), math.min(#c.bmk * 22 + 8, eh - 8)
      local bx0, by0 = U.clamp(c.bmk_x or 40, 4, w - bw - SB - 4), TH + 2
      UI.box(bx0, by0, bw, bh, c.barbg, c.acc)
      c.bmk_rect = {bx0, by0, bw, bh}
      for i, bm in ipairs(c.bmk) do
        local ry = by0 + 4 + (i - 1) * 22
        if ry + 20 > by0 + bh then break end
        if c.bmk_hov == i then gfx.fill(bx0 + 2, ry, bw - 4, 20, c.acc) end
        gfx.text(bx0 + 8, ry + 2, U.fit(bm.name, bw - 16), c.fg)
      end
    end
    gfx.fill(0, h - BH, w, BH, c.barbg)
    local st = c.hurl or (c.pg_title .. " [" .. (c.top + 1) .. "/" .. math.max(1, #c.lines) .. "] " .. c.msg)
    gfx.text(6, h - BH + 3, U.fit(st, w - 12), c.hurl and c.c_lk or c.fg)
  end

  N.reload, N.color, N.hit = D.reload, D.color, D.hit
  return D
end
