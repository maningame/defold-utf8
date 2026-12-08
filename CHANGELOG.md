# Changelog

## 1.0.0 — 2026-12-08

First release. Written from scratch, no luautf8 code inside.

- Global `utf8` table for Lua 5.1 and LuaJIT: `len`, `sub`, `offset`, `char`, `codepoint`, `codes`, `charpattern`.
- Broken input is safe: a stray byte is one character, `len` never returns `nil`, nothing crashes the engine.
  Strict checks are `utf8.isvalid` and `utf8.clean`.
- Unicode 17 tables generated from the Unicode Character Database: `upper`, `lower`, `fold`, `ncasecmp`,
  `isalpha`, `isdigit`, `isspace`.
- Grapheme clusters per UAX #29: `grapheme_len`, `grapheme_sub`, `grapheme_indices`.
- `gmatch` and `match` for Druid input fields.
- Defold 1.9.2 and newer.
