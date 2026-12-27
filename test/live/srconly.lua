-- srconly.lua: loads a precompiled chunk, or the source of it, in the way the
-- request asks for (#85)
--
--   srconly.lua?case=load&kind=bin
--
-- Called by source-only.py, which lists what each case has to answer.
-- srcbin.lua is the precompiled form of srctext.lua; case=dump delivers its
-- bytes.

local case = http.vars.QUERY_case
local bin = http.vars.QUERY_kind == "bin"

local src = 'return "value"'
local chunk = bin and string.dump(assert(load(src))) or src
local module = bin and "srcbin" or "srctext"
local path = "/www/" .. module .. ".lua"

-- what load() and loadfile() return
local function say(f, err)
  if f then
    print("loaded " .. tostring(f()))
  else
    print("refused: " .. tostring(err))
  end
end

-- what pcall() of dofile() and require() returns
local function said(ok, v)
  print((ok and "loaded " or "refused: ") .. tostring(v))
end

if case == "dump" then
  local file = assert(load('print("ran") return "value"'))
  -- short lines: STDOUT cuts long ones
  local bytes = string.dump(file)
  for i = 1, #bytes, 32 do
    print((bytes:sub(i, i + 31):gsub(".", function(c)
      return string.format("%02x", c:byte())
    end)))
  end
  return
elseif case == "load" then
  say(load(chunk))
elseif case == "loadb" then
  say(load(chunk, "=mode-b", "b"))
elseif case == "loadbt" then
  say(load(chunk, "=mode-bt", "bt"))
elseif case == "loadt" then
  say(load(chunk, "=mode-t", "t"))
elseif case == "reader" then
  local sent = false
  say(load(function()
    if sent then return nil end
    sent = true
    return chunk
  end))
elseif case == "xpcall" then
  local handled = 0
  local ok, f, err = xpcall(load, function(m)
    handled = handled + 1
    return m
  end, chunk, "=xpcall")
  assert(ok)
  print("handler " .. handled)
  say(f, err)
elseif case == "loadfile" then
  say(loadfile(path))
elseif case == "loadfileb" then
  say(loadfile(path, "b"))
elseif case == "loadfilebt" then
  say(loadfile(path, "bt"))
elseif case == "dofile" then
  said(pcall(dofile, path))
elseif case == "require" then
  package.path = "/www/?.lua"
  said(pcall(require, module))
else
  print("unknown case")
end
print("went on")
