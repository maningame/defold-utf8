-- Общий набор проверок глобальной таблицы utf8. Гоняется и на хосте (test/host.sh), и в движке
-- (main/main.script). Байтовые escape-последовательности десятичные: Lua 5.1 не знает \x.

local M = {}

local SURROGATE = "\237\184\128" -- одиночный младший суррогат, так Android шлёт половину эмодзи
local FFFD = "\239\191\189"

local function pack(...)
	return { n = select("#", ...), ... }
end

local function show(t)
	local out = {}
	for i = 1, t.n do
		local v = t[i]
		out[i] = type(v) == "string" and string.format("%q", v) or tostring(v)
	end
	return table.concat(out, ", ")
end

local function collect(iter, state, init)
	local out = {}
	for a, b in iter, state, init do
		out[#out + 1] = b ~= nil and (tostring(a) .. ":" .. tostring(b)) or a
	end
	return out
end

function M.run(log)
	local passed, failed = 0, 0

	-- check(имя, функция, ожидаемые значения...) — сравнивает все возвращённые значения
	local function check(name, f, ...)
		local want = pack(...)
		local got = pack(pcall(f))
		local ok = got[1] and got.n - 1 == want.n
		if ok then
			for i = 1, want.n do
				if got[i + 1] ~= want[i] then
					ok = false
				end
			end
		end
		if ok then
			passed = passed + 1
		else
			failed = failed + 1
			table.remove(got, 1)
			got.n = got.n - 1
			log("FAIL " .. name .. ": got " .. show(got) .. ", want " .. show(want))
		end
	end

	-- raises(имя, функция, кусок текста ошибки) — ожидается Lua-ошибка, а не падение
	local function raises(name, f, text)
		local ok, err = pcall(f)
		if not ok and string.find(tostring(err), text, 1, true) then
			passed = passed + 1
		else
			failed = failed + 1
			log("FAIL " .. name .. ": want error '" .. text .. "', got " .. tostring(ok) .. " " .. tostring(err))
		end
	end

	local u = utf8

	-- len
	check("len empty", function() return u.len("") end, 0)
	check("len ascii", function() return u.len("abc") end, 3)
	check("len cyrillic", function() return u.len("Привет") end, 6)
	check("len emoji with tone", function() return u.len("👍🏽") end, 2)
	check("len stray continuation", function() return u.len("a\128b") end, 2)
	check("len leading continuation", function() return u.len("\128a") end, 2)
	check("len surrogate", function() return u.len(SURROGATE) end, 1)
	check("len truncated", function() return u.len("a\208") end, 2)
	check("len from byte", function() return u.len("Привет", 3) end, 5)
	check("len from middle", function() return u.len("Привет", 2) end, 5)
	check("len byte range", function() return u.len("Привет", 1, 4) end, 2)
	check("len end", function() return u.len("abc", 4) end, 0)
	check("len empty range", function() return u.len("\128a", 1, 0) end, 0)
	raises("len bad start", function() return u.len("abc", 5) end, "out of string")

	-- sub
	check("sub middle", function() return u.sub("Привет", 2, 4) end, "рив")
	check("sub tail", function() return u.sub("Привет", -3) end, "вет")
	check("sub zero", function() return u.sub("Привет", 0) end, "Привет")
	check("sub past end", function() return u.sub("Привет", 10) end, "")
	check("sub reversed", function() return u.sub("Привет", 3, 2) end, "")
	check("sub clamp start", function() return u.sub("Привет", -100, 2) end, "Пр")
	check("sub neg end", function() return u.sub("Привет", 2, -2) end, "риве")
	check("sub both neg", function() return u.sub("Привет", -2, -1) end, "ет")
	check("sub big end", function() return u.sub("abc", 2, 2 ^ 53) end, "bc")
	check("sub big neg start", function() return u.sub("abc", -2 ^ 53, 1) end, "a")
	check("sub stray continuation", function() return u.sub("a\128b", 1, 1) end, "a\128")
	check("sub empty", function() return u.sub("", 1, 1) end, "")

	-- offset
	check("offset 3", function() return u.offset("Привет", 3) end, 5)
	check("offset -1", function() return u.offset("Привет", -1) end, 11)
	check("offset len+1", function() return u.offset("Привет", 7) end, 13)
	check("offset beyond", function() return u.offset("Привет", 8) end, nil)
	check("offset 0", function() return u.offset("Привет", 0, 4) end, 3)
	check("offset huge", function() return u.offset("abc", 2 ^ 53) end, nil)
	raises("offset continuation", function() return u.offset("Привет", 1, 2) end, "continuation byte")

	-- char, codepoint, codes
	check("char", function() return u.char(72, 1046, 128077) end, "HЖ👍")
	check("char none", function() return u.char() end, "")
	raises("char negative", function() return u.char(-1) end, "out of range")
	raises("char surrogate", function() return u.char(0xD800) end, "out of range")
	raises("char too big", function() return u.char(0x110000) end, "out of range")
	check("codepoint all", function() return u.codepoint("Жук", 1, -1) end, 1046, 1091, 1082)
	check("codepoint first", function() return u.codepoint("Жук") end, 1046)
	check("codepoint stray", function() return u.codepoint("a\128b", 1, -1) end, 97, 98)
	check("codepoint surrogate", function() return u.codepoint(SURROGATE) end, 0xFFFD)
	raises("codepoint bounds", function() return u.codepoint("ab", 1, 10) end, "out of bounds")
	check("codes", function() return table.concat(collect(u.codes("Жa\208")), " ") end, "1:1046 3:97 4:65533")

	-- регистр
	check("upper cyrillic", function() return u.upper("ёлка Ёж") end, "ЁЛКА ЁЖ")
	check("lower cyrillic", function() return u.lower("ЁЛКА") end, "ёлка")
	check("upper sharp s", function() return u.upper("straße") end, "STRAßE")
	check("lower sigma", function() return u.lower("ΟΔΟΣ") end, "οδοσ")
	check("upper titlecase", function() return u.upper("ǅ") end, "Ǆ")
	check("lower titlecase", function() return u.lower("ǅ") end, "ǆ")
	check("lower unicode 16", function() return u.lower(u.char(0x1C89)) end, u.char(0x1C8A))
	check("upper broken bytes", function() return u.upper("a\128b" .. SURROGATE) end, "A\128B" .. SURROGATE)
	check("fold capital sharp s", function() return u.fold("ẞ") end, "ß")
	check("fold final sigma", function() return u.fold("ς") end, "σ")
	check("lower final sigma", function() return u.lower("ς") end, "ς")
	check("ncasecmp equal", function() return u.ncasecmp("ЁЖИК", "ёжик") end, 0)
	check("ncasecmp less", function() return u.ncasecmp("а", "Б") end, -1)
	check("ncasecmp greater", function() return u.ncasecmp("б", "А") end, 1)
	check("ncasecmp prefix", function() return u.ncasecmp("abc", "ab") end, 1)
	check("ncasecmp shorter", function() return u.ncasecmp("ab", "ABC") end, -1)

	-- проверка и очистка
	check("isvalid ok", function() return u.isvalid("Привет 👍") end, true)
	check("isvalid surrogate", function() return u.isvalid("a" .. SURROGATE) end, false, 2)
	check("isvalid overlong", function() return u.isvalid("\192\128") end, false, 1)
	check("isvalid truncated", function() return u.isvalid("a\208") end, false, 2)
	check("isvalid too big", function() return u.isvalid("\244\144\128\128") end, false, 1)
	check("clean surrogate", function() return u.clean("a" .. SURROGATE .. "b") end, "a" .. FFFD .. "b", false)
	check("clean valid", function() return u.clean("ok") end, "ok", true)
	check("clean run", function() return u.clean("a\255\255b", "?") end, "a?b", false)
	check("clean drop", function() return u.clean("a\255b", "") end, "ab", false)
	raises("clean bad repl", function() return u.clean("a", "\255") end, "not valid UTF-8")

	-- графемы
	check("graphemes tone", function() return u.grapheme_len("👍🏽") end, 1)
	check("graphemes flags", function() return u.grapheme_len("🇷🇺🇺🇸") end, 2)
	check("graphemes family", function() return u.grapheme_len("👨‍👩‍👧") end, 1)
	check("graphemes combining", function() return u.grapheme_len("e\204\129") end, 1)
	check("graphemes crlf", function() return u.grapheme_len("\r\n") end, 1)
	check("graphemes hangul", function() return u.grapheme_len("가각") end, 2)
	check("graphemes jamo", function() return u.grapheme_len("각") end, 1)
	check("graphemes conjunct", function() return u.grapheme_len("क्ष") end, 1)
	check("graphemes broken", function() return u.grapheme_len("a\255" .. SURROGATE) end, 3)
	check("grapheme_sub", function() return u.grapheme_sub("a👍🏽b🇷🇺c", 2, 4) end, "👍🏽b🇷🇺")
	check("grapheme_sub tail", function() return u.grapheme_sub("a👍🏽b🇷🇺c", -2) end, "🇷🇺c")
	check("grapheme_sub zero", function() return u.grapheme_sub("abc", 0) end, "abc")
	check("grapheme_sub past", function() return u.grapheme_sub("abc", 5) end, "")
	check("grapheme_indices", function() return table.concat(collect(u.grapheme_indices("a👍🏽")), " ") end, "1:1 2:9")

	-- классы символов
	check("isalpha cyrillic", function() return u.isalpha(1046) end, true)
	check("isalpha digit", function() return u.isalpha(48) end, false)
	check("isalpha cjk", function() return u.isalpha(0x4E00) end, true)
	check("isalpha emoji", function() return u.isalpha(0x1F600) end, false)
	check("isalpha out of range", function() return u.isalpha(-1), u.isalpha(0x110000) end, false, false)
	check("isdigit arabic", function() return u.isdigit(0x0663) end, true)
	check("isdigit letter", function() return u.isdigit(65) end, false)
	check("isdigit superscript", function() return u.isdigit(0xB2) end, false)
	check("isspace ideographic", function() return u.isspace(0x3000) end, true)
	check("isspace nbsp", function() return u.isspace(0xA0) end, true)
	check("isspace zwsp", function() return u.isspace(0x200B) end, false)

	-- совместимость с Druid и прочее
	check("gmatch dot", function() return table.concat(collect(u.gmatch("Жук👍", ".")), "|") end, "Ж|у|к|👍")
	check("gmatch bytes", function() return table.concat(collect(u.gmatch("a1b2", "%d")), "|") end, "1|2")
	check("match", function() return u.match("EF9C80", "EF9C8[0-3]") end, "EF9C80")
	check("charpattern", function()
		local n = 0
		for _ in string.gmatch("Привет", u.charpattern) do
			n = n + 1
		end
		return n
	end, 6)
	check("unicode_version", function() return u.unicode_version end, "17.0.0")

	-- согласованность на строках с битыми байтами
	local samples = { "", "abc", "Привет", "a\128b", "\128\128a", "👍🏽" .. SURROGATE .. "x", "a\208", "\255\254", "e\204\129ё" }
	for i, s in ipairs(samples) do
		check("consistency " .. i, function()
			local chars = collect(u.gmatch(s, "."))
			local codes = collect(u.codes(s))
			if #chars ~= u.len(s) or #codes ~= u.len(s) or table.concat(chars) ~= s then
				return "chars/codes/len disagree"
			end
			for k = 0, u.len(s) do
				if u.sub(s, 1, k) .. u.sub(s, k + 1) ~= s then
					return "sub split at " .. k
				end
			end
			local pieces = {}
			for a, b in u.grapheme_indices(s) do
				pieces[#pieces + 1] = string.sub(s, a, b)
			end
			if table.concat(pieces) ~= s or #pieces ~= u.grapheme_len(s) or #pieces > u.len(s) then
				return "graphemes disagree"
			end
			return true
		end, true)
	end

	return passed, failed
end

return M
