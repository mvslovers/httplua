-- test/live/sysfunc.py asks for this script.  It calls os.cmd, os.herc,
-- os.storage, os.execute and os.wtor and prints what each call gave back.
-- Only harmless calls: they really run where the functions are enabled.

local names = { "cmd", "herc", "storage", "execute", "wtor" }

local args = {
  cmd = { "D T" },
  herc = { "" },              -- no command: none is issued
  storage = { "10", 4 },        -- the CVT pointer in low storage
  execute = { "IEFBR14" },
  wtor = { "SYSFUNC TEST" },    -- only where it is refused, see show()
}

local function shape(...)
  local first, second = ...
  if first == nil and type(second) == "string" then
    return "nil," .. second
  end
  return type(first)
end

local function show(how, lib)
  for _, name in ipairs(names) do
    -- os.wtor with a text waits for the operator: make that call only after
    -- the one without an argument was refused
    if name == "wtor" and shape(lib[name]()) == "nil" then
      print(how, name, "args", "skipped")
    else
      print(how, name, "args", shape(lib[name](table.unpack(args[name]))))
    end
    -- with no argument cmd, herc, storage and wtor do nothing when enabled
    print(how, name, "none", shape(lib[name]()))
  end
end

show("os", os)
show("require", require("os"))
show("registry", debug.getregistry()._LOADED.os)

local co = coroutine.wrap(function() show("coroutine", os) end)
co()

-- a script that drops the library and asks for it again gets no second copy
package.loaded.os = nil
local ok, lib = pcall(require, "os")
if ok then
  show("reload", lib)
else
  print("reload", "refused")
end

print("end")
