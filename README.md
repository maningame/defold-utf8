<p align="center">
  <img alt="UTF-8 for Defold" src=".github/media/banner.png" width="100%">
</p>

<p align="center">
  <a href="https://github.com/maningame/defold-utf8/releases"><img alt="Release" src="https://img.shields.io/github/v/release/maningame/defold-utf8?style=flat-square&label=release&color=FFD100"></a>
  <img alt="Defold 1.9.2+" src="https://img.shields.io/badge/Defold-1.9.2%2B-111314?style=flat-square">
  <img alt="Android, iOS, HTML5, macOS, Windows, Linux" src="https://img.shields.io/badge/platform-Android%20%7C%20iOS%20%7C%20HTML5%20%7C%20macOS%20%7C%20Windows%20%7C%20Linux-111314?style=flat-square">
  <img alt="MIT" src="https://img.shields.io/badge/license-MIT-111314?style=flat-square">
</p>

<p align="center"><b>English</b> · <a href="README.ru.md">Русский</a></p>

UTF-8 strings for Defold: the global `utf8` table for Lua 5.1 and LuaJIT with Unicode 17 case mapping, character
classes and grapheme clusters. Broken input never crashes the game and never turns `utf8.len` into `nil`: a stray
byte is just one more character.

| | |
|---|---|
| Unicode | 17.0, tables generated from the Unicode Character Database |
| Defold | 1.9.2 and newer |
| Platforms | Android, iOS, HTML5, macOS, Windows, Linux |
| Requires | nothing |

## Install

Add to `game.project` → **Project → Dependencies**, then **Project → Fetch Libraries**:

```ini
https://github.com/maningame/defold-utf8/archive/refs/tags/1.0.0.zip
```

## Quick start

```lua
local name = "Ёлка 🎄"
print(utf8.len(name))       --> 6
print(utf8.upper(name))     --> ЁЛКА 🎄
print(utf8.sub(name, 1, 4)) --> Ёлка

-- Text from the keyboard and the network can be broken: drop it or clean it
if not utf8.isvalid(action.text) then return end
local nick = utf8.clean(response.nick) -- bad bytes become U+FFFD
```

## Setup

Nothing to set up: no `game.project` settings, manifests or resources. `utf8` is a global table, as in Lua 5.3,
no `require` needed.

## API

| Function | What it does |
|---|---|
| `utf8.len(s [, i [, j]])` | Number of characters that start in bytes `i..j`. Never `nil` |
| `utf8.sub(s, i [, j])` | Substring like `string.sub`, positions in characters |
| `utf8.offset(s, n [, i])` | Byte position of the n-th character, as in Lua 5.3 |
| `utf8.char(...)`, `utf8.codepoint(s [, i [, j]])`, `utf8.codes(s)` | Code points, as in Lua 5.3. A broken character gives U+FFFD |
| `utf8.upper(s)`, `utf8.lower(s)` | Case by the simple Unicode mapping |
| `utf8.fold(s)`, `utf8.ncasecmp(a, b)` | Case-insensitive comparison: folded string, or `-1`, `0`, `1` |
| `utf8.isvalid(s)` | Strict check: `true`, or `false` and the position of the first bad byte |
| `utf8.clean(s [, repl])` | Every run of bad bytes replaced with `repl`, U+FFFD by default, `""` cuts it out. Second result is `true` if the string was valid |
| `utf8.grapheme_len(s)`, `utf8.grapheme_sub(s, i [, j])`, `utf8.grapheme_indices(s)` | Grapheme clusters per UAX #29: what the user sees as one character, such as 👋🏽 or `e` with an accent |
| `utf8.isalpha(cp)`, `utf8.isdigit(cp)`, `utf8.isspace(cp)` | Character classes for any script |
| `utf8.gmatch(s, p)`, `utf8.match(s, p [, init])` | For Druid: pattern `"."` walks characters, anything else is byte-wise `string.*` |
| `utf8.charpattern`, `utf8.unicode_version` | Pattern for one character, Unicode version of the tables |

- A wrong argument type raises an error. No string makes a function crash or return `nil` where a value is
  expected.
- Editor hints: `utf8/api/utf8.script_api`. Every call on one screen: `example/`.

## Broken strings

A character starts at any byte that is not a continuation byte (`10xxxxxx`) and takes the continuation bytes that
follow it. So `len`, `sub`, `upper` and the rest work on broken strings too: a piece of a character counts as one
character. Only `isvalid` and `clean` are strict.

Broken strings come from input and from the network. Android, for example, sends half of an emoji as a lone
surrogate. Clean them where they come in:

```lua
if not utf8.isvalid(action.text) then return end -- drop an input event with a broken piece
local name = utf8.clean(response.name)            -- replace broken bytes from the network with U+FFFD
```

## Differences from Lua 5.3 `utf8` and luautf8

- `len` never returns `nil`, `codepoint` and `codes` don't raise on broken bytes.
- No patterns with Unicode classes. `match` is plain `string.match`; `gmatch` knows characters only for `"."`.
- Simple case mapping: `upper("ß")` stays `ß`, no Turkish dotted `i`.
- No `width`, NFC, `title`, `reverse`, `insert`, `remove`, `escape`, `charpos`, `next`.

## Tests

- `test/host.sh` builds the extension for Lua 5.1 and LuaJIT on Linux and runs: 109 shared cases
  (`test/cases.lua`) with and without JIT, case mapping and character classes for all 1.1 million code points
  against the Unicode Character Database, the official `GraphemeBreakTest` (766 cases), and fuzzing under ASan and
  UBSan.
- In the engine: run this project with `--config=test.exit=1`, exit code 0 means everything passed. Checked on
  Defold 1.9.2 and 1.14.1 on Linux.

## Unicode tables

`utf8/src/utf8_tables.h` is generated by `tools/gen_tables.py` from the Unicode Character Database. The Unicode
version is set in the script; after changing it, rerun the generator and the tests.

## License

MIT © Maningame. Made by [Maningame](https://github.com/maningame).

Tables are built from the Unicode Character Database, © Unicode, Inc., Unicode License v3.

<sub>Android robot in the banner is reproduced from work created and shared by Google, CC BY 3.0. HTML5 logo in the banner by W3C, CC BY 3.0.</sub>
