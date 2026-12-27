-- outfull.lua: writes as much as the request asks for (#10)
--
--   outfull.lua?out=N        N lines on stdout
--            &err=N          N lines on stderr
--            &first=1        http.print() before them
--
-- Called by output-full.py.  A line is 99 characters, the same on both.

local function count(name)
  return tonumber(http.vars["QUERY_" .. name]) or 0
end

local function line(i)
  return string.format("%06d %s", i, string.rep("x", 92))
end

if count("first") == 1 then
  http.print("first")
end
for i = 1, count("err") do
  io.stderr:write(line(i), "\n")
end
for i = 1, count("out") do
  print(line(i))
end
