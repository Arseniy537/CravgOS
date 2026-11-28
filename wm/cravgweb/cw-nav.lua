--lua
-- cw-nav - navigation, config, page loader and link helpers for cravgweb
return function(W, c, UI, vrows, stitle)
  local U, G = W.u, c.G
  local N = {}
  local PAL = {[0x07] = "fg", [0x08] = "dim", [0x0A] = "bul", [0x0B] = "lk", [0x0E] = "hd", [0x0F] = "bd"}
  local VMAP = {[0xCCCCCC] = "fg", [0xE0E6F0] = "fg", [0x888888] = "dim", [0x7A849E] = "dim", [0x55DD88] = "bul", [0x55FF55] = "bul", [0x66B3FF] = "lk", [0x55FFFF] = "lk", [0xFFD166] = "hd", [0xFFFF55] = "hd", [0xFFFFFF] = "bd"}
  local function mk(t, col, lk) return {{t = t, c = col, lk = lk or 0}} end

  function N.reload()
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

  function N.resolve(base, href)
    href = U.trim(href or "")
    if href == "" or href:sub(1, 1) == "#" then return base end
    if href:find("://", 1, true) or href:sub(1, 6) == "about:" then return href end
    if href:sub(1, 2) == "//" then return (base:match("^(https?:)") or "http:") .. href end
    if href:sub(1, 1) == "/" then
      local root = base:match("^(https?://[^/]+)")
      if root then return root .. href end
      return base:sub(1, 7) == "file://" and ("file://" .. href) or href
    end
    return (base:match("^(.*)/[^/]*$") or base) .. "/" .. href
  end

  local function fallback(url)
    c.links = {}
    if url == "about:start" then
      local ls = {mk("Cravgos Web", "hd"), mk("GUI browser for HTTP, HTTPS, and local files.", "fg"), mk(""), mk("Bookmarks:", "bd")}
      for i, b in ipairs(c.bmk) do
        c.links[i] = b.url
        ls[#ls + 1] = {{t = "  * ", c = "bul", lk = 0}, {t = b.name .. " (" .. b.url .. ")", c = "lk", lk = i}}
      end
      local n = #c.bmk + 1
      c.links[n] = "file:///etc/cravgwm/cravgweb.xml"
      ls[#ls + 1] = {{t = "  * ", c = "bul", lk = 0}, {t = "Browser config (/etc/cravgwm/cravgweb.xml)", c = "lk", lk = n}}
      c.lines, c.pg_title, c.msg = ls, "Cravgos Web", "local start"
    elseif url:sub(1, 7) == "file://" then
      local fp = url:sub(8)
      local data = fs.read(fp)
      if not data then c.lines, c.pg_title, c.msg = {mk("File not found: " .. fp, "hd")}, "Not found", "cannot read " .. fp return end
      local ls = {mk(fp, "hd"), mk("")}
      for _, ln in ipairs(U.split(data, "\n")) do
        if ln:sub(-1) == "\r" then ln = ln:sub(1, -2) end
        ls[#ls + 1] = mk(ln, "fg")
      end
      c.lines, c.pg_title, c.msg = ls, fp, #ls .. "L"
    else
      c.lines, c.pg_title, c.msg = {mk("Cannot open: " .. url, "hd"), mk("web C API is unavailable in this host build.", "dim")}, "Offline", "no web API"
    end
  end

  function N.go(url, nohist, restore_top)
    url = U.trim(url or "")
    if url == "" then url = c.home end
    if not url:find("://", 1, true) and url:sub(1, 6) ~= "about:" then
      url = (url:sub(1, 1) == "/" and "file://" or "http://") .. url
    end
    if not nohist and c.url ~= "" and #c.lines > 0 then
      c.hist[#c.hist + 1] = {url = c.url, top = c.top}
      if #c.hist > 30 then table.remove(c.hist, 1) end
    end
    c.url_focus, c.bmk_open, c.hlink, c.hurl = false, false, nil, nil
    c.msg = "Loading " .. url .. "..."
    if c.win then c.win.cdirty = true W.render() end
    if type(web) == "table" and web.open then
      local ok, furl, title, nl, nlk, err = web.open(url)
      if ok then
        local ls = {}
        nl = nl or 0
        for i = 1, nl do ls[i] = web.line(i) or {} end
        c.lines, c.links = ls, {}
        c.url = (furl and furl ~= "") and furl or url
        c.pg_title = (title and title ~= "") and title or c.url
        c.msg = nl .. "L  " .. (nlk or 0) .. " links"
      else
        c.url, c.pg_title, c.links = url, "Error", {}
        c.lines = {mk("Failed to open: " .. url, "hd"), mk(""), mk(tostring(err or "connection or parse error"), "fg")}
        c.msg = tostring(err or "failed")
      end
    else
      c.url = url
      fallback(url)
    end
    c.inp = UI.input(c.url)
    c.top = U.clamp(restore_top or 0, 0, math.max(0, #c.lines - vrows(c.h)))
    stitle()
    if c.win then c.win.cdirty = true end
  end

  function N.back()
    local prev = table.remove(c.hist)
    if prev then N.go(prev.url, true, prev.top) else c.msg = "no history" end
  end

  function N.link_url(id)
    if not id or id <= 0 then return nil end
    if c.links[id] then return c.links[id] end
    if type(web) == "table" and web.link then c.links[id] = web.link(id) return c.links[id] end
  end

  function N.color(r)
    if r.lk and r.lk > 0 then return c.c_lk or 0x66b3ff end
    local k = PAL[r.c] or VMAP[r.c] or r.c
    if k == "hd" then return c.c_hd or 0xffd166 elseif k == "bd" then return c.c_bd or 0xffffff
    elseif k == "bul" then return c.c_bul or 0x66dd88 elseif k == "dim" then return c.c_dim or 0x7a849e
    elseif k == "lk" then return c.c_lk or 0x66b3ff elseif type(k) == "number" and k > 15 then return k end
    return c.fg or 0xe0e6f0
  end

  function N.hit(x, y)
    if y < G.TH or y >= c.h - G.BH or x >= c.w - G.SB then return nil end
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

  return N
end
