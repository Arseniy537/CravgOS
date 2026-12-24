--lua
--needs cravgwm
-- cravgnative - WM host wrapper for native C/C++ ELF64 apps (CravgOS 0.11.0 ABI v1)
local M = {}

function M.new(W, args)
 local U = W.u
 if type(native) ~= "table" or not native.open then return nil, "native ELF64 API unavailable" end
 args = U.trim(args or "")
 local sp = args:find(" ", 1, true)
 local path = sp and args:sub(1, sp - 1) or args
 local rest = sp and U.trim(args:sub(sp + 1)) or ""
 if path == "" then path = "/bin/demo.elf" end
 if path:sub(1, 1) ~= "/" then path = "/bin/" .. path end
 local h, err = native.open(path, rest)
 if not h then return nil, tostring(err or "cannot open ELF64") end
 local id = h.id
 local c = {
  title = h.title or path, class = h.class or "cravgnative",
  w = h.w or 480, h = h.h or 320, minw = h.minw or 200, minh = h.minh or 120,
  nid = id
 }
 function c:draw(s, w, h2) native.draw(self.nid, s, w, h2) end
 function c:tick(dt) return native.tick(self.nid, dt or 16) end
 function c:key(k, m, ev) return native.key(self.nid, k, m or 0, ev and ev.base or k) end
 function c:mouse(ev)
  return native.mouse(self.nid, ev.t or "move", ev.x or 0, ev.y or 0, ev.btn or 0, ev.wheel or 0, ev.mods or 0)
 end
 function c:resize(w, h2) self.w, self.h = w, h2 native.resize(self.nid, w, h2) end
 function c:close() if self.nid then native.close(self.nid) self.nid = nil end end
 return c
end

return M
