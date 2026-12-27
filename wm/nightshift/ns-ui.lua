--lua
-- ns-ui - NIGHTSHIFT drawing, HUD, title, clear and win scenes (module of nightshift)
return function(G, L, st, C, play, title, clear, win)
  local WEP = L.WEAPONS
  local function max(a, b) return a > b and a or b end

  function play.draw()
    st.map:draw()
    local cx0, cy0, P = (G.cam.x + 500) // 1000, (G.cam.y + 500) // 1000, st.P
    for _, d in ipairs(st.decals) do G.put(d.x - cx0, d.y - cy0, d.ch, d.c) end
    for _, it in ipairs(st.items) do local W = WEP[it.wp] G.wput(it.x, it.y, W.item, W.col) end
    if st.exit_on then
      local ex, ey = st.level.exit[1] * 1000, st.level.exit[2] * 1000
      local col = ((G.time // 333) % 2 == 0) and 10 or 2
      G.wput(ex, ey, "X", col) G.wput(ex + 1000, ey, "X", col)
      G.text(st.level.exit[1] - cx0 - 3, st.level.exit[2] - cy0 - 1, "EXIT", 10)
    end
    for _, e in ipairs(st.enemies) do
      local spr, col
      if e.stun > 0 then spr, col = "xx", 8
      else
        local o = C.oct(e.fa)
        spr = (o==7 or o==0 or o==1) and "E>" or ((o>=3 and o<=5) and "<E" or (o==6 and "E^" or "Ev"))
        col = e.alert and 12 or 4
      end
      G.sprite(e.x, e.y, {spr}, col, false, true)
    end
    for _, b in ipairs(st.ebullets) do G.wput(b.x, b.y, b.g, b.c) end
    for _, b in ipairs(st.bullets) do G.wput(b.x, b.y, b.g, b.c) end
    for _, t in ipairs(st.thrown) do G.wput(t.x, t.y, WEP[t.wp].item, 15) end
    if P.dead then G.sprite(P.x, P.y, {"xx"}, 12, false, true)
    else
      G.sprite(P.x, P.y, {"@@"}, 10, false, true)
      G.wput(P.x + 1000 + G.cos32(P.aim) * 5, P.y + G.sin32(P.aim) * 25 // 10, "+", 11)
    end
    for _, p in ipairs(st.particles) do G.wput(p.x, p.y, p.ch, p.c) end
    for _, p in ipairs(st.popups) do G.text((p.x + 500) // 1000 - cx0, (p.y + 500) // 1000 - cy0 - (900 - p.t) * 3 // 1000, p.txt, p.c) end
    local W = WEP[P.weapon]
    G.rect(0, 0, 80, 1, " ", 7)
    G.text(1, 0, string.format("SCORE %07d", st.score), 15)
    if st.combo > 1 then G.text(18, 0, "COMBO x" .. st.combo .. " " .. string.rep("#", (st.combo_t + 499) // 500), 13) end
    G.text(46, 0, string.format("LEFT %02d", #st.enemies), 12)
    G.text(56, 0, W.name .. (W.ammo and string.format(" %02d", P.ammo) or ""), W.col or 7)
    G.text(72, 0, "R:retry", 8)
    G.rect(0, 24, 80, 1, " ", 7)
    G.text(1, 24, st.exit_on and "FLOOR CLEAR - GET OUT!" or "WASD move  ARROWS aim  SPACE attack  E pick up  T throw  R retry", st.exit_on and 10 or 8)
    G.text(66, 24, st.level.name:sub(4), 8)
    if P.dead then
      G.box(26, 9, 28, 7, 12) G.rect(27, 10, 26, 5, " ", 7)
      G.center(11, "YOU DIED", 12) G.center(13, "R / ENTER - try again", 15)
    end
  end

  function title.update()
    if G.pressed("enter", "space") then st.base_score = 0 G.switch(play, 1)
    elseif G.pressed("q", "esc") then G.quit() end
  end
  function title.draw()
    G.sprite(5, 3, L.LOGO, ((G.time // 500) % 2 == 0) and 13 or 5)
    G.center(10, "one hit kills. everybody. including you.", 12)
    if (G.time // 500) % 2 == 0 then G.center(12, "PRESS SPACE / ENTER", 14) end
    G.center(15, "WASD move    ARROWS aim    SPACE attack", 11)
    G.center(16, "E pick up    T throw       R retry", 11)
    G.center(17, "Punch to stun, punch again to finish. Guns are loud.", 7)
    G.center(18, "Clear the floor, then run for the exit. Chain kills for combos.", 7)
    G.text(1, 0, "Q - quit", 8)
    G.line(2, 23, 30, 21, "-", 8)
    G.text(32, 21, "@@", 10) G.text(36, 21, "- - -", 14) G.text(44, 21, "E>", 4)
  end

  function clear.load(s)
    clear.st = s
    local pts = (s.time < st.level.par and 1 or 0) + (s.time < st.level.par * 6 // 10 and 1 or 0) + (s.combo >= 4 and 1 or 0) + (s.combo >= 7 and 1 or 0)
    clear.rank = ({[0]="C","B","A","S","S"})[pts]
    clear.bonus = max(0, (st.level.par - s.time) * 10)
    st.base_score = s.score + clear.bonus
  end
  function clear.update()
    if G.pressed("enter", "space") then if st.level_i < #L.LEVELS then G.switch(play, st.level_i + 1) else G.switch(win) end
    elseif G.pressed("esc") then G.switch(title) end
  end
  function clear.draw()
    local s = clear.st
    G.center(4, "FLOOR CLEARED", 10) G.center(6, st.level.name, 8)
    G.center(9,  string.format("TIME       %4d s   (par %d)", s.time, st.level.par), 15)
    G.center(10, string.format("KILLS      %4d", s.kills), 15)
    G.center(11, string.format("BEST COMBO   x%d", s.combo), 15)
    G.center(12, string.format("TIME BONUS %4d", clear.bonus), 15)
    G.center(14, string.format("TOTAL  %07d", st.base_score), 14)
    G.center(17, "RANK  " .. clear.rank, 13)
    if (G.time // 500) % 2 == 0 then G.center(21, st.level_i < #L.LEVELS and "ENTER - next floor" or "ENTER - finish", 7) end
  end

  function win.update()
    if G.pressed("enter", "space") then G.switch(title) elseif G.pressed("q", "esc") then G.quit() end
  end
  function win.draw()
    G.center(8, "THE BUILDING IS QUIET", 13)
    G.center(10, string.format("FINAL SCORE  %07d", st.base_score), 14)
    G.center(13, "thanks for playing NIGHTSHIFT", 8)
    G.center(15, "ENTER - menu     Q - quit", 7)
  end
end
