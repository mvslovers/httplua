-- alloc-fail.py asks for this script; it allocates a little of its own
local t = {}
for i = 1, 20 do t[i] = "line " .. i end
if #t == 20 and http.vars then print("fine") end
