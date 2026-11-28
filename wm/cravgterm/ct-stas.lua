--lua
-- ct-stas - stas BASIC-like script runner inside cravgterm VGA TTY
return function(src, pump)
 local ls, p = {}, 1
 while p <= #src do
  local nl = src:find("\n", p, true)
  local s = src:sub(p, (nl or #src + 1) - 1)
  local a, b = 1, #s
  while a <= b and s:byte(a) <= 32 do a = a + 1 end
  while b >= a and s:byte(b) <= 32 do b = b - 1 end
  ls[#ls + 1] = s:sub(a, b)
  if not nl then break end
  p = nl + 1
 end
 local vars, lab = {}, {}
 for i = 0, 25 do vars[i] = 0 end
 for i, l in ipairs(ls) do if l:sub(1, 1) == ":" then lab[l:sub(2)] = i end end
 local function cl(v) return v > 1000000000 and 1000000000 or v < -1000000000 and -1000000000 or v end
 local function vi(s) if #s == 1 then local b = s:byte(1) if b >= 97 and b <= 122 then return b - 97 end end end
 local function val(s) local i = vi(s) if i then return vars[i] end local n = tonumber(s) return n and cl(n) or nil end
 local function say(s)
  local o, i = {}, 1
  while i <= #s do
   local c1 = s:sub(i, i)
   if c1 == "$" and i < #s then
    local c2 = s:sub(i + 1, i + 1)
    if c2 == "$" then o[#o + 1] = "$" i = i + 2
    elseif c2 == "_" then o[#o + 1] = " " i = i + 2
    elseif vi(c2) then o[#o + 1] = tostring(vars[vi(c2)]) i = i + 2
    else o[#o + 1] = c1 i = i + 1 end
   else o[#o + 1] = c1 i = i + 1 end
  end
  term.write(table.concat(o))
 end
 local function toks(s)
  local r, i = {}, 1
  while i <= #s do
   while i <= #s and s:byte(i) <= 32 do i = i + 1 end
   if i > #s then break end
   local j = i while j <= #s and s:byte(j) > 32 do j = j + 1 end
   r[#r + 1] = s:sub(i, j - 1) i = j
  end
  return r
 end
 local pc, steps = 1, 0
 while pc <= #ls do
  local ln = ls[pc] pc = pc + 1
  if ln ~= "" and ln:sub(1, 1) ~= "#" and ln:sub(1, 1) ~= ":" then
   steps = steps + 1
   if steps > 200000 then term.write("stas: step limit\n") return end
   if (steps & 255) == 0 and term.key() == 27 then term.write("stas: stopped (Esc)\n") return end
   local sp = ln:find(" ", 1, true)
   local cmd, arg = sp and ln:sub(1, sp - 1) or ln, sp and ln:sub(sp + 1) or ""
   local ai = 1 while ai <= #arg and arg:byte(ai) == 32 do ai = ai + 1 end arg = arg:sub(ai)
   if cmd == "say" then say(arg) term.write("\n")
   elseif cmd == "put" then say(arg)
   elseif cmd == "cls" then term.clear()
   elseif cmd == "end" then return
   elseif cmd == "pause" then os.sleep(math.min(5000, math.max(0, tonumber(arg) or 0)))
   elseif cmd == "goto" then local l = lab[toks(arg)[1] or ""] if not l then return end pc = l
   elseif cmd == "ask" then
    local v = vi(toks(arg)[1] or "") if not v then return end
    local inp, i, neg, d, n = term.readline(), 1, false, 0, 0
    while i <= #inp and inp:byte(i) == 32 do i = i + 1 end
    if inp:sub(i, i) == "-" then neg = true i = i + 1 end
    while i <= #inp do local b = inp:byte(i) if b < 48 or b > 57 then break end if n < 100000000 then n = n * 10 + (b - 48) end d = d + 1 i = i + 1 end
    vars[v] = d > 0 and cl(neg and -n or n) or -1
   elseif cmd == "let" then
    local t = toks(arg) local v = vi(t[1] or "") if not v or t[2] ~= "=" or not t[3] then return end
    if t[3] == "rnd" then local n = val(t[4] or "") if not n or n < 1 then return end vars[v] = math.random(n)
    else
     local a = val(t[3]) if not a then return end local r = a
     if t[4] then
      local b, op = val(t[5] or ""), t[4] if not b then return end
      if op == "+" then r = a + b elseif op == "-" then r = a - b elseif op == "*" then r = a * b
      elseif op == "/" then if b == 0 then return end r = a // b elseif op == "%" then if b == 0 then return end r = a % b else return end
     end
     vars[v] = cl(r)
    end
   elseif cmd == "if" then
    local t = toks(arg) local a, op, b = val(t[1] or ""), t[2], val(t[3] or "")
    if not a or not b or t[4] ~= "goto" then return end
    if (op == "=" or op == "==") and a == b or op == "!=" and a ~= b or op == "<" and a < b or op == ">" and a > b or op == "<=" and a <= b or op == ">=" and a >= b then
     local l = lab[t[5] or ""] if not l then return end pc = l
    end
   else return end
  end
  pump(false)
 end
end
