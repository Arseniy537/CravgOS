--lua
-- cw-nav - navigation, async stepped page loader, and link helpers for cravgweb
return function(W, c, UI, vrows, stitle)
  local U = W.u
  local N = {}
  local PHASE = {netconf = "Network...", dns = "DNS...", tcp = "Connecting...", tls = "TLS handshake...", http = "Downloading...", images = "Images..."}
  local function mk(t, col, lk) return {{t = t, c = col, lk = lk or 0}} end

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

  function N.free_imgs()
    if c.imgs then
      for _, im in ipairs(c.imgs) do
        if im.surf then pcall(gfx.free, im.surf) im.surf = nil end
      end
    end
    c.imgs = {}
  end

  local function show_err(err)
    c.want_top = nil
    N.free_imgs()
    c.pg_title, c.links = "Error", {}
    c.lines = {mk("Failed to open: " .. c.url, "hd"), mk(""), mk(tostring(err or "connection or parse error"), "fg")}
    c.msg = tostring(err or "failed")
    c.top = 0
    stitle()
  end

  local function apply_done(furl, title, nl, nlk)
    local ls = {}
    nl = nl or 0
    for i = 1, nl do ls[i] = web.line(i) or {} end
    c.lines, c.links = ls, {}
    c.url = (furl and furl ~= "") and furl or c.url
    c.pg_title = (title and title ~= "") and title or c.url
    c.imgs = (web.images and web.images()) or {}
    local ni = 0
    for _, im in ipairs(c.imgs) do if im.surf then ni = ni + 1 end end
    c.msg = nl .. "L  " .. (nlk or 0) .. " links" .. (ni > 0 and ("  " .. ni .. " img") or "")
    c.inp = UI.input(c.url)
    c.top = U.clamp(c.want_top or 0, 0, math.max(0, #c.lines - vrows(c.h)))
    c.want_top = nil
    stitle()
  end

  function N.stop()
    if not c.loading then return end
    if type(web) == "table" and web.stop then pcall(web.stop) end
    c.loading = false
    c.msg = "Stopped"
    stitle()
    if c.win then c.win.cdirty = true end
  end

  function N.step()
    if not c.loading or type(web) ~= "table" or not web.step then return false end
    local st, a1, a2, a3, a4 = web.step()
    if st == "done" then
      c.loading = false
      apply_done(a1, a2, a3, a4)
      return true
    elseif st == "error" then
      c.loading = false
      show_err(a1)
      return true
    elseif st == "idle" then
      c.loading = false
      return true
    else
      local msg = (PHASE[st] or (tostring(st) .. "...")) .. (a1 and a1 ~= "" and (" " .. a1) or "")
      if msg ~= c.msg then c.msg = msg return true end
      return false
    end
  end

  function N.dl_act(act)
    if type(web) ~= "table" then c.msg = "no web API" return end
    if act == "save" and web.dl_save then
      local ok, res = web.dl_save()
      c.msg = ok and ("Saved: " .. res) or ("Save err: " .. tostring(res))
    elseif act == "install" and web.dl_install then
      local ok, msg = web.dl_install()
      c.msg = tostring(msg or (ok and "Installed" or "Install error"))
    elseif act == "paint" and web.dl_save then
      local ok, res = web.dl_save()
      c.msg = ok and ("Paint: " .. res) or tostring(res)
      if ok then W.run("cravgpaint " .. res) end
    elseif act == "wall" and web.dl_save then
      local ok, res = web.dl_save()
      c.msg = ok and ("Wallpaper: " .. res) or tostring(res)
      if ok then W.run("cravgbg " .. res) end
    elseif act == "play" and web.dl_play then
      local ok, msg = web.dl_play()
      c.msg = tostring(msg or "play")
      if ok then W.run("cravgplay buf") end
    elseif act:sub(1, 7) == "saveimg" and web.dl_save_img then
      local idx = tonumber(act:sub(9)) or 1
      local ok, res = web.dl_save_img(idx)
      c.msg = ok and ("Image saved: " .. res) or tostring(res)
    end
    stitle()
    if c.win then c.win.cdirty = true end
  end

  function N.go(url, nohist, restore_top)
    url = U.trim(url or "")
    if url == "" then url = c.home end
    if url:sub(1, 5) == "dl://" then N.dl_act(url:sub(6)) return end
    if not url:find("://", 1, true) and url:sub(1, 6) ~= "about:" then
      url = (url:sub(1, 1) == "/" and "file://" or "http://") .. url
    end
    if c.loading and type(web) == "table" and web.stop then pcall(web.stop) end
    c.loading = false
    N.free_imgs()
    if not nohist and c.url ~= "" and #c.lines > 0 then
      c.hist[#c.hist + 1] = {url = c.url, top = c.top}
      if #c.hist > 30 then table.remove(c.hist, 1) end
    end
    c.url_focus, c.bmk_open, c.hlink, c.hurl = false, false, nil, nil
    c.url = url
    c.inp = UI.input(url)
    c.want_top = restore_top or 0
    if type(web) == "table" and web.start and web.step then
      local ok, err = web.start(url)
      if not ok then show_err(err)
      else c.loading = true c.msg = "Loading " .. url .. "..." stitle() N.step() end
    elseif type(web) == "table" and web.open then
      c.msg = "Loading " .. url .. "..."
      if c.win then c.win.cdirty = true W.render() end
      local ok, furl, title, nl, nlk, err = web.open(url)
      if ok then apply_done(furl, title, nl, nlk) else show_err(err) end
    else
      fallback(url)
      c.inp = UI.input(c.url)
      c.top = U.clamp(restore_top or 0, 0, math.max(0, #c.lines - vrows(c.h)))
      c.want_top = nil
      stitle()
    end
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

  return N
end
