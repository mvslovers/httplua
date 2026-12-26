-- scripterr.lua: ends in the way the request asks for (#47)
--
--   scripterr.lua?case=error
--
-- Called by script-error.py, which lists what each case has to answer.  The
-- text BOOM-47 stands for everything that must not reach the client.

local case = http.vars.QUERY_case

local function on_close(f)
  -- a global, so that lua_close() runs the finaliser and not an earlier step
  keep = setmetatable({}, { __gc = f })
end

if case == "error" then
  error("BOOM-47")
elseif case == "nil" then
  error()
elseif case == "table" then
  error({})
elseif case == "require" then
  require("BOOM-47")
elseif case == "stderr" then
  io.stderr:write("BOOM-47 on stderr\n")
  error("BOOM-47")
elseif case == "print" then
  print("BOOM-47 printed")
  error("BOOM-47")
elseif case == "write" then
  io.write("BOOM-47 written\n")
  error("BOOM-47")
elseif case == "statusline" then
  print("HTTP/1.0 201 Created")
  print("Content-Type: text/plain")
  print("")
  print("BOOM-47 printed")
  error("BOOM-47")
elseif case == "publish" then
  http.publish("BOOM-47 published")
  error("BOOM-47")
elseif case == "gc" then
  on_close(function() http.print("BOOM-47 from __gc") end)
  error("BOOM-47")
elseif case == "gcprint" then
  on_close(function() print("BOOM-47 from __gc") end)
  error("BOOM-47")
elseif case == "sent" then
  http.print("sent")
  print("held back")
  error("BOOM-47")
elseif case == "sentstatus" then
  http.print("HTTP/1.0 201 Created\r\nContent-Type: text/plain\r\n\r\nsent")
  error("BOOM-47")
elseif case == "ok" then
  print("fine")
elseif case == "okstatus" then
  print("HTTP/1.0 201 Created")
  print("Content-Type: text/plain")
  print("")
  print("fine")
elseif case == "quiet" then
  return
else
  print("bad request")
end
