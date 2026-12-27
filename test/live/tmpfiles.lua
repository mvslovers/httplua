-- For test/live/tmpfiles.py (#58): write a temporary file that carries the ID
-- of this request, keep it open, read it back and send what was read.
--
-- how=tmpfile  io.tmpfile()
-- how=tmpname  io.open(os.tmpname(), "w+")
local id = http.vars.QUERY_ID or "none"
local lines = tonumber(http.vars.QUERY_LINES) or 40
local spin = tonumber(http.vars.QUERY_SPIN) or 0

local f, err
if http.vars.QUERY_HOW == "tmpname" then
  f, err = io.open(os.tmpname(), "w+")
else
  f, err = io.tmpfile()
end
if not f then
  print("OPENFAIL " .. tostring(err))
  return
end

for k = 1, lines do f:write("id=", id, " line=", k, "\n") end
f:flush()

-- stay between write and read for a while, so that requests overlap
local x = 0
for i = 1, spin do x = x + i % 7 end

local ok, serr = f:seek("set")
if not ok then
  print("SEEKFAIL " .. tostring(serr))
  return
end
local text = f:read("a")
f:close()
io.write(text or "READFAIL\n")
print("END " .. id)
