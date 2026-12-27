-- Script of test/live/os-exit.py (httplua#62): ends by os.exit() in the way
-- the parameter "case" names.
local case = http.vars.QUERY_case

local cases = {}

-- ends the script as if it had reached its end here
function cases.none()
  print("kept")
  os.exit()
  print("not sent")
end
cases["true"] = function()
  print("kept")
  os.exit(true)
  print("not sent")
end
function cases.zero()
  io.write("kept\n")
  os.exit(0)
  print("not sent")
end
function cases.close()
  print("kept")
  os.exit(true, true)
  print("not sent")
end
function cases.statusline()
  print("HTTP/1.0 201 Created")
  print("Content-Type: text/plain")
  print("")
  print("kept")
  os.exit()
end
function cases.sent()
  http.print("sent")
  print("held back")
  os.exit()
end
function cases.quiet()
  os.exit()
end

-- from inside a protected call or a coroutine
function cases.pcall()
  print("kept")
  pcall(os.exit)
  print("not sent")
end
function cases.coroutine()
  print("kept")
  coroutine.wrap(function() os.exit() end)()
  print("not sent")
end
function cases.nested()
  print("kept")
  coroutine.resume(coroutine.create(function()
    pcall(coroutine.wrap(function()
      xpcall(os.exit, print, 0)
    end))
  end))
  print("not sent")
end

-- a to-be-closed variable is closed, what it prints is sent
function cases.tbc()
  local _ <close> = setmetatable({}, {__close = function()
    print("closed")
  end})
  print("kept")
  os.exit()
end

-- one inside a coroutine that is left is not closed
function cases.tbcco()
  print("kept")
  coroutine.wrap(function()
    local _ <close> = setmetatable({}, {__close = function()
      print("closed")
    end})
    os.exit()
  end)()
  print("not sent")
end

-- finalizers: one collected while the script runs, one only when the Lua
-- state is closed, which is after the answer
function cases.gcrun()
  print("kept")
  setmetatable({}, {__gc = function() os.exit() end})
  collectgarbage()
  print("not sent")
end
function cases.gcclose()
  _G.keep = setmetatable({}, {__gc = function() os.exit(1) end})
  print("kept")
  os.exit()
end

-- a failing script: its to-be-closed variables are closed while the error
-- unwinds, and os.exit() there ends the script as it does anywhere else
local function closer(f)
  return setmetatable({}, {__close = f})
end
local function failing(f)
  local _ <close> = closer(f)
  error("boom")
end

function cases.unwind()
  print("kept")
  failing(function() os.exit() end)
end
function cases.unwinddeep()
  local function down(n)
    if n == 0 then os.exit() end
    string.gsub("x", "x", function() down(n - 1) end)
  end
  print("kept")
  failing(function() down(10) end)
end
function cases.unwindgc()
  print("kept")
  failing(function()
    setmetatable({}, {__gc = function() os.exit() end})
    collectgarbage()
  end)
end
-- the variable outside the one that exits is still closed
function cases.unwindtwo()
  local _ <close> = closer(function() print("closed") end)
  print("kept")
  failing(function() os.exit() end)
end
function cases.unwindpcall()
  print("kept")
  pcall(failing, function() os.exit() end)
  print("not sent")
end
function cases.unwindfalse()
  print("not sent")
  failing(function() os.exit(false) end)
end
-- without os.exit() the script fails as before
function cases.unwindprint()
  failing(function() print("not sent") end)
end

-- the script failed
cases["false"] = function()
  print("not sent")
  os.exit(false)
end
function cases.one()
  print("not sent")
  os.exit(1)
end
function cases.minus()
  print("not sent")
  os.exit(-1)
end
function cases.falsepcall()
  print("not sent")
  pcall(os.exit, false)
  print("not sent either")
end
function cases.falseco()
  coroutine.wrap(function() os.exit(3) end)()
  print("not sent")
end
function cases.falsesent()
  http.print("sent")
  print("held back")
  os.exit(false)
end
function cases.badarg()
  print("not sent")
  os.exit("x")
end

-- a script without os.exit()
function cases.ok()
  print("fine")
end

cases[case]()
