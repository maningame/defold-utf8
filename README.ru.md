<p align="center">
  <img alt="UTF-8 для Defold" src=".github/media/banner.png" width="100%">
</p>

<p align="center">
  <a href="https://github.com/maningame/defold-utf8/releases"><img alt="Release" src="https://img.shields.io/github/v/release/maningame/defold-utf8?style=flat-square&label=release&color=FFD100"></a>
  <img alt="Defold 1.9.2+" src="https://img.shields.io/badge/Defold-1.9.2%2B-111314?style=flat-square">
  <img alt="Android, iOS, HTML5, macOS, Windows, Linux" src="https://img.shields.io/badge/platform-Android%20%7C%20iOS%20%7C%20HTML5%20%7C%20macOS%20%7C%20Windows%20%7C%20Linux-111314?style=flat-square">
  <img alt="MIT" src="https://img.shields.io/badge/license-MIT-111314?style=flat-square">
</p>

<p align="center"><a href="README.md">English</a> · <b>Русский</b></p>

Строки UTF-8 для Defold: глобальная таблица `utf8` для Lua 5.1 и LuaJIT с регистром, классами символов и графемами
по Unicode 17. Битый текст не роняет игру и не превращает `utf8.len` в `nil`: лишний байт — просто ещё один символ.

| | |
|---|---|
| Unicode | 17.0, таблицы собраны из Unicode Character Database |
| Defold | 1.9.2 и новее |
| Платформы | Android, iOS, HTML5, macOS, Windows, Linux |
| Зависимости | нет |

## Подключение

В `game.project` → **Project → Dependencies**, затем **Project → Fetch Libraries**:

```ini
https://github.com/maningame/defold-utf8/archive/refs/tags/1.0.0.zip
```

## Быстрый старт

```lua
local name = "Ёлка 🎄"
print(utf8.len(name))       --> 6
print(utf8.upper(name))     --> ЁЛКА 🎄
print(utf8.sub(name, 1, 4)) --> Ёлка

-- Текст с клавиатуры и из сети бывает битым: отбросить или почистить
if not utf8.isvalid(action.text) then return end
local nick = utf8.clean(response.nick) -- битые байты станут U+FFFD
```

## Настройка

Настраивать нечего: ни настроек `game.project`, ни манифестов, ни ресурсов. `utf8` — глобальная таблица, как в
Lua 5.3, `require` не нужен.

## API

| Функция | Что делает |
|---|---|
| `utf8.len(s [, i [, j]])` | Число символов, которые начинаются в байтах `i..j`. `nil` не бывает |
| `utf8.sub(s, i [, j])` | Подстрока как `string.sub`, позиции в символах |
| `utf8.offset(s, n [, i])` | Байтовая позиция n-го символа, как в Lua 5.3 |
| `utf8.char(...)`, `utf8.codepoint(s [, i [, j]])`, `utf8.codes(s)` | Кодпоинты, как в Lua 5.3. Битый символ даёт U+FFFD |
| `utf8.upper(s)`, `utf8.lower(s)` | Регистр по простому отображению Unicode |
| `utf8.fold(s)`, `utf8.ncasecmp(a, b)` | Сравнение без учёта регистра: свёрнутая строка или `-1`, `0`, `1` |
| `utf8.isvalid(s)` | Строгая проверка: `true` или `false` и позиция первого битого байта |
| `utf8.clean(s [, repl])` | Каждая серия битых байтов меняется на `repl`, по умолчанию U+FFFD, `""` вырезает. Второй результат — `true`, если строка была корректной |
| `utf8.grapheme_len(s)`, `utf8.grapheme_sub(s, i [, j])`, `utf8.grapheme_indices(s)` | Графемы по UAX #29: то, что игрок видит одним символом, например 👋🏽 или `e` с ударением |
| `utf8.isalpha(cp)`, `utf8.isdigit(cp)`, `utf8.isspace(cp)` | Классы символов любой письменности |
| `utf8.gmatch(s, p)`, `utf8.match(s, p [, init])` | Для Druid: шаблон `"."` перебирает символы, остальное — байтовые `string.*` |
| `utf8.charpattern`, `utf8.unicode_version` | Шаблон одного символа, версия Unicode в таблицах |

- Неверный тип аргумента — ошибка. Никакая строка не роняет функцию и не даёт `nil` там, где ждут значение.
- Подсказки редактора: `utf8/api/utf8.script_api`. Все вызовы на одном экране: `example/`.

## Битые строки

Символ начинается с любого байта, кроме байта продолжения (`10xxxxxx`), и забирает идущие за ним байты
продолжения. Поэтому `len`, `sub`, `upper` и остальные спокойно работают на битых строках: обрезок буквы считается
одним символом. Строго проверяют только `isvalid` и `clean`.

Битые строки приходят с ввода и из сети. Например, Android присылает половину эмодзи одиночным суррогатом. Чистить
их на входе:

```lua
if not utf8.isvalid(action.text) then return end -- событие ввода с обрезком отбросить
local name = utf8.clean(response.name)            -- битое из сети заменить на U+FFFD
```

## Чем отличается от Lua 5.3 `utf8` и luautf8

- `len` не возвращает `nil`, `codepoint` и `codes` не кидают ошибку на битых байтах.
- Шаблонов с Unicode-классами нет. `match` — обычный `string.match`; `gmatch` понимает символы только для `"."`.
- Регистр простой: `upper("ß")` остаётся `ß`, турецкой `i` с точкой нет.
- Нет `width`, NFC, `title`, `reverse`, `insert`, `remove`, `escape`, `charpos`, `next`.

## Тесты

- `test/host.sh` собирает расширение под Lua 5.1 и LuaJIT на Linux и прогоняет: 109 общих проверок
  (`test/cases.lua`) с JIT и без, регистр и классы символов по всем 1,1 млн кодпоинтов против Unicode Character
  Database, официальный `GraphemeBreakTest` (766 случаев) и фаззинг под ASan и UBSan.
- В движке: запустить этот проект с `--config=test.exit=1`, код выхода 0 значит, что всё прошло. Проверено на
  Defold 1.9.2 и 1.14.1 под Linux.

## Таблицы Unicode

`utf8/src/utf8_tables.h` генерирует `tools/gen_tables.py` из Unicode Character Database. Версия Unicode задана в
скрипте; после её смены перезапустить генератор и тесты.

## Лицензия

MIT © Maningame. Сделано в [Maningame](https://github.com/maningame).

Таблицы построены по Unicode Character Database, © Unicode, Inc., Unicode License v3.

<sub>Робот Android на шапке воспроизведён по работе Google, CC BY 3.0. Логотип HTML5 на шапке — W3C, CC BY 3.0.</sub>
