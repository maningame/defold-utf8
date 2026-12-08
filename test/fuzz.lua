-- Random calls of every function with broken strings and edge-case arguments. Lua errors are
-- fine; a process crash or an ASan report is not. Run by test/host.sh.
--   lua fuzz.lua <seed> <iterations>

require "utf8"
local u = utf8
math.randomseed(tonumber(arg[1]) or 1)
local iterations = tonumber(arg[2]) or 100000
local R = math.random

local PIECES = {
	"a", "Z", " ", "\0", "%", ".", "ж", "Ё", "é", "漢", "😀", "👍🏽", "🇷🇺", "\226\128\141", "\204\129",
	"\224\164\149\224\165\141", "가", "\13\10", "\237\184\128", "\237\160\189", "\192\128", "\208", "\128",
	"\191", "\244\144\128\128", "\255", "\240\159\152", "\224\128\128", "\252\132\128\128\128\128",
}
local INTS = { 0, 1, -1, 2, -2, 3, 7, -7, 100, -100, 2 ^ 31, -2 ^ 31, 2 ^ 53, -2 ^ 53, 0x10FFFF, 0x110000, 0xD800, 0xFFFD }

local function rstr()
	local t = {}
	for i = 1, R(0, 12) do
		t[i] = PIECES[R(#PIECES)]
	end
	return table.concat(t)
end

local function rarg()
	local k = R(10)
	if k <= 4 then
		return INTS[R(#INTS)]
	elseif k <= 7 then
		return R(-20, 20)
	elseif k == 8 then
		return rstr()
	elseif k == 9 then
		return nil
	end
	return {}
end

local NAMES = {}
for name, v in pairs(u) do
	if type(v) == "function" then
		NAMES[#NAMES + 1] = name
	end
end
table.sort(NAMES)

for _ = 1, iterations do
	local name = NAMES[R(#NAMES)]
	local f = u[name]
	if name == "char" or name:match("^is[ads]") and name ~= "isvalid" then
		pcall(f, rarg(), rarg())
	else
		local ok, a, b, c = pcall(f, rstr(), rarg(), rarg())
		if ok and type(a) == "function" then
			-- iterators: codes, gmatch, grapheme_indices
			pcall(function()
				local n = 0
				for x in a, b, c do
					n = n + 1
					if n > 1000 then
						break
					end
				end
			end)
		end
	end
end
print("fuzz ok", arg[1], iterations)
