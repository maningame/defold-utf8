#!/usr/bin/env python3
"""Генерирует utf8/src/utf8_tables.h из базы символов Unicode (UCD).

    python3 tools/gen_tables.py [--ucd <папка>]

Без --ucd файлы скачиваются с unicode.org в /var/tmp/utf8-ucd-<версия>.
Версия Unicode — константа VERSION ниже; после смены перезапустить генератор и тесты.
"""
import argparse
import os
import urllib.request

VERSION = "17.0.0"
FILES = {
    "UnicodeData.txt": "UnicodeData.txt",
    "CaseFolding.txt": "CaseFolding.txt",
    "DerivedCoreProperties.txt": "DerivedCoreProperties.txt",
    "PropList.txt": "PropList.txt",
    "GraphemeBreakProperty.txt": "auxiliary/GraphemeBreakProperty.txt",
    "emoji-data.txt": "emoji/emoji-data.txt",
}
OUT = os.path.join(os.path.dirname(__file__), "..", "utf8", "src", "utf8_tables.h")
MAX_CP = 0x110000

# Значения свойства разбиения на графемы, порядок совпадает с enum в utf8.cpp
GCB = ["Other", "CR", "LF", "Control", "Extend", "ZWJ", "Regional_Indicator", "Prepend",
       "SpacingMark", "L", "V", "T", "LV", "LVT"]
INCB = {"Linker": 1, "Consonant": 2, "Extend": 3}
HANGUL_FIRST, HANGUL_LAST = 0xAC00, 0xD7A3  # слоги LV/LVT считаются формулой, в таблицу не идут


def fetch(ucd):
    os.makedirs(ucd, exist_ok=True)
    for name, path in FILES.items():
        dst = os.path.join(ucd, name)
        if not os.path.exists(dst):
            url = "https://www.unicode.org/Public/%s/ucd/%s" % (VERSION, path)
            urllib.request.urlretrieve(url, dst)


def records(path):
    """Строки файла UCD: (first, last, [поля после диапазона])."""
    for line in open(path, encoding="utf-8"):
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        fields = [f.strip() for f in line.split(";")]
        a, _, b = fields[0].partition("..")
        yield int(a, 16), int(b or a, 16), fields[1:]


def case_ranges(mapping):
    """Отображение кодпоинт → кодпоинт в диапазоны (first, len, step, delta) с шагом 1 или 2."""
    out = []
    for cp in sorted(mapping):
        delta = mapping[cp] - cp
        if out:
            first, n, step, d = out[-1]
            last = first + (n - 1) * step
            gap = cp - last
            if d == delta and gap in (1, 2) and (n == 1 or gap == step) and n < 1024:
                out[-1] = [first, n + 1, gap, d]
                continue
        out.append([cp, 1, 1, delta])
    return out


def runs(values, keep=lambda v: v != 0, limit=2048):
    """Массив значений по кодпоинтам в серии (first, len, value) не длиннее limit."""
    out = []
    cp = 0
    while cp < MAX_CP:
        v = values[cp]
        if not keep(v):
            cp += 1
            continue
        start = cp
        while cp < MAX_CP and values[cp] == v and cp - start < limit:
            cp += 1
        out.append((start, cp - start, v))
    return out


def c_array(ctype, name, items, per_line=8):
    lines = []
    for i in range(0, len(items), per_line):
        lines.append("  " + ", ".join(items[i:i + per_line]) + ",")
    return "static const %s %s[%d] = {\n%s\n};\n" % (ctype, name, len(items), "\n".join(lines))


def packed(first, n):
    assert first < (1 << 21) and 1 <= n <= 2048
    return "0x%08X" % (first | ((n - 1) << 21))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--ucd", default="/var/tmp/utf8-ucd-" + VERSION)
    ucd = parser.parse_args().ucd
    fetch(ucd)
    path = lambda name: os.path.join(ucd, name)

    upper, lower, digit = {}, {}, [0] * MAX_CP
    for first, last, f in records(path("UnicodeData.txt")):
        if f[1] == "Nd":
            digit[first] = 1
        if f[11]:
            upper[first] = int(f[11], 16)
        if f[12]:
            lower[first] = int(f[12], 16)

    fold = {}
    for first, last, f in records(path("CaseFolding.txt")):
        if f[0] in ("C", "S"):
            fold[first] = int(f[1], 16)

    alpha, space = [0] * MAX_CP, [0] * MAX_CP
    graph = [0] * MAX_CP
    for first, last, f in records(path("DerivedCoreProperties.txt")):
        if f[0] == "Alphabetic":
            for cp in range(first, last + 1):
                alpha[cp] = 1
        elif f[0] == "InCB":
            for cp in range(first, last + 1):
                graph[cp] |= INCB[f[1]] << 5
    for first, last, f in records(path("PropList.txt")):
        if f[0] == "White_Space":
            for cp in range(first, last + 1):
                space[cp] = 1
    for first, last, f in records(path("GraphemeBreakProperty.txt")):
        value = GCB.index(f[0])
        for cp in range(first, last + 1):
            graph[cp] |= value
    for first, last, f in records(path("emoji-data.txt")):
        if f[0] == "Extended_Pictographic":
            for cp in range(first, last + 1):
                graph[cp] |= 1 << 4
    for cp in range(HANGUL_FIRST, HANGUL_LAST + 1):
        assert graph[cp] & 0x0F in (GCB.index("LV"), GCB.index("LVT")) and graph[cp] >> 4 == 0
        graph[cp] = 0

    out = ["/* Сгенерировано tools/gen_tables.py из Unicode %s. Не править руками. */" % VERSION,
           "/* Unicode Character Database (c) Unicode, Inc., Unicode License v3. */",
           "#pragma once", "",
           '#define U8_UNICODE_VERSION "%s"' % VERSION, ""]

    for name, mapping in (("upper", upper), ("lower", lower), ("fold", fold)):
        rs = case_ranges(mapping)
        # range: first | (len - 1) << 21 | (step == 2) << 31; delta отдельно
        keys = ["0x%08X" % (a | ((n - 1) << 21) | ((1 if s == 2 else 0) << 31)) for a, n, s, d in rs]
        out.append(c_array("uint32_t", "u8_%s_range" % name, keys))
        out.append(c_array("int32_t", "u8_%s_delta" % name, [str(d) for a, n, s, d in rs], 12))

    for name, values in (("alpha", alpha), ("digit", digit), ("space", space)):
        out.append(c_array("uint32_t", "u8_%s" % name, [packed(a, n) for a, n, v in runs(values)]))

    rs = runs(graph)
    out.append(c_array("uint32_t", "u8_grapheme_range", [packed(a, n) for a, n, v in rs]))
    out.append(c_array("uint8_t", "u8_grapheme_value", [str(v) for a, n, v in rs], 24))

    with open(OUT, "w", encoding="utf-8") as fh:
        fh.write("\n".join(out))
    print("utf8_tables.h: upper %d, lower %d, fold %d, alpha %d, digit %d, space %d, grapheme %d" % (
        len(case_ranges(upper)), len(case_ranges(lower)), len(case_ranges(fold)),
        len(runs(alpha)), len(runs(digit)), len(runs(space)), len(rs)))


if __name__ == "__main__":
    main()
