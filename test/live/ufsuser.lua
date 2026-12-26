-- ufsuser.lua: reads or writes one test file as the user of the request (#43)
--
--   ufsuser.lua?op=read&file=priv
--   ufsuser.lua?op=write&file=open&token=abc123
--
-- Called by ufs-user.py.  The two paths are fixed and the token is letters and
-- digits only, because the public copy of this script answers anybody.
-- No square brackets and no circumflex in here: ufsd-utils cp -t writes them
-- as other characters than Lua on MVS expects (#42).

local op, file, token = http.vars.QUERY_op, http.vars.QUERY_file, http.vars.QUERY_token
local path

if file == "priv" then path = "/luatest/priv.lua" end
if file == "open" then path = "/luatest/open.lua" end

local function show(what, ok, text)
  print(what .. (ok and " ok " or " refused ") .. tostring(text))
end

if path and op == "read" then
  local f, err = loadfile(path)
  if f then
    show("loadfile", true, f())
  else
    show("loadfile", false, err)
  end

  f, err = io.open(path)
  if f then
    show("open", true, f:read("a"))
    f:close()
  else
    show("open", false, err)
  end
elseif path and op == "write" and token and token ~= "" and not token:find("%W") then
  local f, err = io.open(path, "w")
  local ok = f
  if f then
    ok, err = f:write("return \"" .. token .. "\"\n")
    if ok then ok, err = f:close() end
  end
  show("write", ok, ok and token or err)
else
  print("bad request")
end
print("end")
