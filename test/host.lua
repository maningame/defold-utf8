-- Host checks: the shared cases, the tables against the Unicode Character Database for every
-- code point, and the official GraphemeBreakTest. Run by test/host.sh.
--   lua host.lua <UCD dir>

local ucd = assert(arg[1], "usage: host.lua <ucd dir>")
require "utf8"
local u = utf8

local failed = 0
local function fail(msg)
	failed = failed + 1
	if failed <= 20 then
		print("FAIL " .. msg)
	end
end

-- Records of a UCD file: first, last, fields after the range
local function records(name)
	local out = {}
	for line in io.lines(ucd .. "/" .. name) do
		line = line:gsub("#.*", "")
		if line:find("%S") then
			local fields = {}
			for f in (line .. ";"):gmatch("%s*(.-)%s*;") do
				fields[#fields + 1] = f
			end
			local a, b = fields[1]:match("^(%x+)%.%.(%x+)$")
			a = tonumber(a or fields[1], 16)
			b = b and tonumber(b, 16) or a
			table.remove(fields, 1)
			out[#out + 1] = { a, b, fields }
		end
	end
	return out
end

local function each(name, f)
	for _, r in ipairs(records(name)) do
		f(r[1], r[2], r[3])
	end
end

-- 1. Shared cases
local p, f = require("test.cases").run(print)
print(string.format("cases: %d passed, %d failed", p, f))
failed = failed + f

-- 2. Case and classes against the UCD
local upper, lower, fold, nd, alpha, space = {}, {}, {}, {}, {}, {}
each("UnicodeData.txt", function(a, _, fl)
	if fl[2] == "Nd" then nd[a] = true end
	if fl[12] ~= "" then upper[a] = tonumber(fl[12], 16) end
	if fl[13] ~= "" then lower[a] = tonumber(fl[13], 16) end
end)
each("CaseFolding.txt", function(a, _, fl)
	if fl[1] == "C" or fl[1] == "S" then fold[a] = tonumber(fl[2], 16) end
end)
each("DerivedCoreProperties.txt", function(a, b, fl)
	if fl[1] == "Alphabetic" then for cp = a, b do alpha[cp] = true end end
end)
each("PropList.txt", function(a, b, fl)
	if fl[1] == "White_Space" then for cp = a, b do space[cp] = true end end
end)

local checked = 0
for cp = 0, 0x10FFFF do
	if cp < 0xD800 or cp > 0xDFFF then
		local c = u.char(cp)
		if u.upper(c) ~= u.char(upper[cp] or cp) then fail(string.format("upper U+%04X", cp)) end
		if u.lower(c) ~= u.char(lower[cp] or cp) then fail(string.format("lower U+%04X", cp)) end
		if u.fold(c) ~= u.char(fold[cp] or cp) then fail(string.format("fold U+%04X", cp)) end
		if u.isalpha(cp) ~= (alpha[cp] == true) then fail(string.format("isalpha U+%04X", cp)) end
		if u.isdigit(cp) ~= (nd[cp] == true) then fail(string.format("isdigit U+%04X", cp)) end
		if u.isspace(cp) ~= (space[cp] == true) then fail(string.format("isspace U+%04X", cp)) end
		if u.codepoint(c) ~= cp or u.len(c) ~= 1 or not u.isvalid(c) then fail(string.format("roundtrip U+%04X", cp)) end
		checked = checked + 1
	end
end
print(string.format("ucd: %d codepoints checked", checked))

-- 3. GraphemeBreakTest: "÷ 0020 × 0308 ÷" marks cluster boundaries
local cases, skipped, bad = 0, 0, 0
for line in io.lines(ucd .. "/GraphemeBreakTest.txt") do
	line = line:gsub("#.*", "")
	if line:find("%S") then
		local parts, clusters, current, surrogate = {}, {}, {}, false
		for tok in line:gmatch("%S+") do
			if tok == "÷" then
				if #current > 0 then clusters[#clusters + 1] = table.concat(current) end
				current = {}
			elseif tok ~= "×" then
				local cp = tonumber(tok, 16)
				if cp >= 0xD800 and cp <= 0xDFFF then surrogate = true break end
				current[#current + 1] = u.char(cp)
				parts[#parts + 1] = current[#current]
			end
		end
		if surrogate then
			skipped = skipped + 1
		else
			cases = cases + 1
			local s, got = table.concat(parts), {}
			for a, b in u.grapheme_indices(s) do got[#got + 1] = s:sub(a, b) end
			local ok = #got == #clusters and u.grapheme_len(s) == #clusters
			for i = 1, #clusters do ok = ok and got[i] == clusters[i] end
			if not ok then
				bad = bad + 1
				fail("grapheme: " .. line)
			end
		end
	end
end
print(string.format("GraphemeBreakTest: %d cases, %d failed, %d skipped (surrogates)", cases, bad, skipped))

print(failed == 0 and "OK" or ("FAILED: " .. failed))
os.exit(failed == 0 and 0 or 1)
