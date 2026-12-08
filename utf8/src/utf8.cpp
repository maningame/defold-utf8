// UTF-8 for Lua 5.1 and LuaJIT in Defold: the global utf8 table.
//
// The character model is lenient. A character starts at any byte except a continuation byte
// (10xxxxxx) and takes the continuation bytes that follow it; the first byte of a string always
// starts a character. So len, sub, upper and the rest never fail and never return nil on broken
// strings: a broken sequence counts as one character, U+FFFD. Strict checks are only in isvalid
// and clean, use them to sanitize input and server responses.
//
// Bad arguments raise ordinary Lua errors; there are no asserts and no reads past the end of a string.

#include <stdint.h>
#include <string.h>

#if defined(U8_HOST)
#include <lua.hpp>
#else
#include <dmsdk/sdk.h>
#endif

#include "utf8_tables.h"

typedef unsigned char uc;

#define U8_ISCONT(c) (((c) & 0xC0) == 0x80)
#define U8_REPLACEMENT 0xFFFDu
#define U8_COUNT(t) ((int)(sizeof(t) / sizeof((t)[0])))

// Decoding

// Length (1..4) of the valid sequence at s, or 0 if the bytes there are broken.
static int u8_decode(const uc* s, const uc* e, uint32_t* cp)
{
    uint32_t c = s[0];
    if (c < 0x80)
    {
        *cp = c;
        return 1;
    }
    if (c < 0xC2 || c > 0xF4)
        return 0;
    if (c < 0xE0)
    {
        if (e - s < 2 || !U8_ISCONT(s[1]))
            return 0;
        *cp = ((c & 0x1F) << 6) | (s[1] & 0x3F);
        return 2;
    }
    if (c < 0xF0)
    {
        if (e - s < 3 || !U8_ISCONT(s[1]) || !U8_ISCONT(s[2]))
            return 0;
        if ((c == 0xE0 && s[1] < 0xA0) || (c == 0xED && s[1] > 0x9F)) // overlong, surrogate
            return 0;
        *cp = ((c & 0x0F) << 12) | ((uint32_t)(s[1] & 0x3F) << 6) | (s[2] & 0x3F);
        return 3;
    }
    if (e - s < 4 || !U8_ISCONT(s[1]) || !U8_ISCONT(s[2]) || !U8_ISCONT(s[3]))
        return 0;
    if ((c == 0xF0 && s[1] < 0x90) || (c == 0xF4 && s[1] > 0x8F)) // overlong, > U+10FFFF
        return 0;
    *cp = ((c & 0x07) << 18) | ((uint32_t)(s[1] & 0x3F) << 12) | ((uint32_t)(s[2] & 0x3F) << 6) | (s[3] & 0x3F);
    return 4;
}

static int u8_encode(char* b, uint32_t x)
{
    if (x < 0x80)
    {
        b[0] = (char)x;
        return 1;
    }
    if (x < 0x800)
    {
        b[0] = (char)(0xC0 | (x >> 6));
        b[1] = (char)(0x80 | (x & 0x3F));
        return 2;
    }
    if (x < 0x10000)
    {
        b[0] = (char)(0xE0 | (x >> 12));
        b[1] = (char)(0x80 | ((x >> 6) & 0x3F));
        b[2] = (char)(0x80 | (x & 0x3F));
        return 3;
    }
    b[0] = (char)(0xF0 | (x >> 18));
    b[1] = (char)(0x80 | ((x >> 12) & 0x3F));
    b[2] = (char)(0x80 | ((x >> 6) & 0x3F));
    b[3] = (char)(0x80 | (x & 0x3F));
    return 4;
}

// Start of the next character after the one at p (p < e).
static const uc* u8_skip(const uc* p, const uc* e)
{
    ++p;
    while (p < e && U8_ISCONT(*p))
        ++p;
    return p;
}

// Character at p (p < e): its code point, or U+FFFD for broken bytes; returns the start of the next one.
static const uc* u8_take(const uc* p, const uc* e, uint32_t* cp)
{
    if (*p < 0x80)
    {
        *cp = *p;
        return u8_skip(p, e);
    }
    if (!u8_decode(p, e, cp))
        *cp = U8_REPLACEMENT;
    return u8_skip(p, e);
}

// Positions

// Converts a negative string.sub-style position to a positive one; |pos| > len gives 0 or len + 1.
static lua_Integer u8_posrelat(lua_Integer pos, size_t len)
{
    if (pos >= 0)
        return pos;
    if (pos < -(lua_Integer)len)
        return 0;
    return (lua_Integer)len + pos + 1;
}

// Character indices beyond the byte length of the string all behave the same, so clamp them to
// keep the arithmetic below from overflowing.
static lua_Integer u8_clampidx(lua_Integer i, size_t len)
{
    lua_Integer lim = (lua_Integer)len + 1;
    return i > lim ? lim : (i < -lim ? -lim : i);
}

// Offset of the start of character k (k >= 1) from the start of the string, or n if there are fewer characters.
static size_t u8_fwd(const uc* s, size_t n, lua_Integer k)
{
    size_t p = 0;
    while (k > 1 && p < n)
    {
        ++p;
        while (p < n && U8_ISCONT(s[p]))
            ++p;
        --k;
    }
    return p;
}

// Offset of the start of character k (k >= 1) counting from the end of the string, or 0 if there are fewer characters.
static size_t u8_bwd(const uc* s, size_t n, lua_Integer k)
{
    size_t p = n;
    while (k > 0 && p > 0)
    {
        --p;
        while (p > 0 && U8_ISCONT(s[p]))
            --p;
        --k;
    }
    return p;
}

// Offset right after character j (j >= 1), or n.
static size_t u8_after(const uc* s, size_t n, lua_Integer j)
{
    size_t p = u8_fwd(s, n, j);
    if (p < n)
        p = (size_t)(u8_skip(s + p, s + n) - s);
    return p;
}

// Unicode tables

// Packed range: first in the low 21 bits, (len - 1) in the next 11.
static int u8_inrange(const uint32_t* t, int count, uint32_t cp)
{
    int lo = 0, hi = count - 1;
    while (lo <= hi)
    {
        int m = (lo + hi) >> 1;
        uint32_t first = t[m] & 0x1FFFFF;
        if (cp < first)
            hi = m - 1;
        else if (cp > first + (t[m] >> 21))
            lo = m + 1;
        else
            return m;
    }
    return -1;
}

// Case: first | (len - 1) << 21 | (step 2) << 31, with a separate array of deltas.
static uint32_t u8_mapcase(const uint32_t* range, const int32_t* delta, int count, uint32_t cp)
{
    int lo = 0, hi = count - 1;
    while (lo <= hi)
    {
        int m = (lo + hi) >> 1;
        uint32_t first = range[m] & 0x1FFFFF;
        uint32_t step = (range[m] >> 31) + 1;
        uint32_t last = first + ((range[m] >> 21) & 0x3FF) * step;
        if (cp < first)
            hi = m - 1;
        else if (cp > last)
            lo = m + 1;
        else
            return (cp - first) % step == 0 ? (uint32_t)((int32_t)cp + delta[m]) : cp;
    }
    return cp;
}

#define U8_UPPER(cp) u8_mapcase(u8_upper_range, u8_upper_delta, U8_COUNT(u8_upper_range), cp)
#define U8_LOWER(cp) u8_mapcase(u8_lower_range, u8_lower_delta, U8_COUNT(u8_lower_range), cp)
#define U8_FOLD(cp) u8_mapcase(u8_fold_range, u8_fold_delta, U8_COUNT(u8_fold_range), cp)

// Length

// utf8.len(s [, i [, j]]) — number of characters that start in bytes i..j. Never nil.
static int u8_len(lua_State* L)
{
    size_t n;
    const uc* s = (const uc*)luaL_checklstring(L, 1, &n);
    lua_Integer i = u8_posrelat(luaL_optinteger(L, 2, 1), n);
    lua_Integer j = u8_posrelat(luaL_optinteger(L, 3, -1), n);
    luaL_argcheck(L, 1 <= i && i <= (lua_Integer)n + 1, 2, "initial position out of string");
    luaL_argcheck(L, j <= (lua_Integer)n, 3, "final position out of string");
    lua_Integer count = i == 1 && j >= 1 && U8_ISCONT(s[0]); // the first byte of a string always starts a character
    for (lua_Integer p = i - 1; p < j; ++p)
        count += !U8_ISCONT(s[p]);
    lua_pushinteger(L, count);
    return 1;
}

// utf8.sub(s, i [, j]) — like string.sub, but in characters.
static int u8_sub(lua_State* L)
{
    size_t n;
    const uc* s = (const uc*)luaL_checklstring(L, 1, &n);
    lua_Integer i = u8_clampidx(luaL_optinteger(L, 2, 1), n);
    lua_Integer j = u8_clampidx(luaL_optinteger(L, 3, -1), n);
    size_t b, e;
    if (i > 0)
        b = u8_fwd(s, n, i);
    else if (i == 0)
        b = 0;
    else
        b = u8_bwd(s, n, -i);
    if (j > 0 && i > 0)
    {
        // the end is searched from the start of the substring, not from the start of the string
        e = b;
        for (lua_Integer k = i; k <= j && e < n; ++k)
            e = (size_t)(u8_skip(s + e, s + n) - s);
    }
    else if (j > 0)
        e = u8_after(s, n, j);
    else if (j == 0)
        e = 0;
    else if (j == -1)
        e = n;
    else
        e = u8_bwd(s, n, -j - 1);
    if (e > b)
        lua_pushlstring(L, (const char*)s + b, e - b);
    else
        lua_pushliteral(L, "");
    return 1;
}

// utf8.offset(s, n [, i]) — byte position where the n-th character starts, counting from byte i (Lua 5.3).
static int u8_offset(lua_State* L)
{
    size_t len;
    const uc* s = (const uc*)luaL_checklstring(L, 1, &len);
    lua_Integer k = u8_clampidx(luaL_checkinteger(L, 2), len + 1); // past character len + 1 — nil
    lua_Integer posi = u8_posrelat(luaL_optinteger(L, 3, k >= 0 ? 1 : (lua_Integer)len + 1), len);
    luaL_argcheck(L, 1 <= posi && posi <= (lua_Integer)len + 1, 3, "position out of string");
    --posi;
    if (k == 0)
    {
        while (posi > 0 && posi < (lua_Integer)len && U8_ISCONT(s[posi]))
            --posi;
        lua_pushinteger(L, posi + 1);
        return 1;
    }
    if (posi > 0 && posi < (lua_Integer)len && U8_ISCONT(s[posi]))
        return luaL_error(L, "initial position is a continuation byte");
    if (k < 0)
    {
        while (k < 0 && posi > 0)
        {
            do
                --posi;
            while (posi > 0 && U8_ISCONT(s[posi]));
            ++k;
        }
    }
    else
    {
        --k;
        while (k > 0 && posi < (lua_Integer)len)
        {
            do
                ++posi;
            while (posi < (lua_Integer)len && U8_ISCONT(s[posi]));
            --k;
        }
    }
    if (k != 0)
        lua_pushnil(L);
    else
        lua_pushinteger(L, posi + 1);
    return 1;
}

// Code points

// utf8.char(...) — string from code points; surrogates and values outside Unicode are argument errors.
static int u8_char(lua_State* L)
{
    int top = lua_gettop(L);
    luaL_Buffer b;
    luaL_buffinit(L, &b);
    for (int i = 1; i <= top; ++i)
    {
        lua_Integer c = luaL_checkinteger(L, i);
        luaL_argcheck(L, c >= 0 && c <= 0x10FFFF && !(c >= 0xD800 && c <= 0xDFFF), i, "value out of range");
        char tmp[4];
        luaL_addlstring(&b, tmp, (size_t)u8_encode(tmp, (uint32_t)c));
    }
    luaL_pushresult(&b);
    return 1;
}

// utf8.codepoint(s [, i [, j]]) — code points of the characters that start in bytes i..j (Lua 5.3).
static int u8_codepoint(lua_State* L)
{
    size_t len;
    const uc* s = (const uc*)luaL_checklstring(L, 1, &len);
    lua_Integer posi = u8_posrelat(luaL_optinteger(L, 2, 1), len);
    lua_Integer pose = u8_posrelat(luaL_optinteger(L, 3, posi), len);
    luaL_argcheck(L, posi >= 1, 2, "out of bounds");
    luaL_argcheck(L, pose <= (lua_Integer)len, 3, "out of bounds");
    if (posi > pose)
        return 0;
    const uc* p = s + posi - 1;
    const uc* e = s + len;
    int count = 0;
    while (p < s + pose)
    {
        uint32_t cp;
        if (count % 64 == 0)
            luaL_checkstack(L, 64, "string slice too long");
        p = u8_take(p, e, &cp);
        lua_pushinteger(L, (lua_Integer)cp);
        ++count;
    }
    return count;
}

static int u8_codes_aux(lua_State* L)
{
    size_t len;
    const uc* s = (const uc*)luaL_checklstring(L, 1, &len);
    lua_Integer i = lua_tointeger(L, 2);
    size_t p = 0;
    if (i > 0)
    {
        if ((size_t)i > len)
            return 0;
        p = (size_t)(u8_skip(s + i - 1, s + len) - s);
    }
    if (p >= len)
        return 0;
    uint32_t cp;
    u8_take(s + p, s + len, &cp);
    lua_pushinteger(L, (lua_Integer)p + 1);
    lua_pushinteger(L, (lua_Integer)cp);
    return 2;
}

// utf8.codes(s) — for p, cp in utf8.codes(s); broken bytes give U+FFFD.
static int u8_codes(lua_State* L)
{
    luaL_checkstring(L, 1);
    lua_pushcfunction(L, u8_codes_aux);
    lua_pushvalue(L, 1);
    lua_pushinteger(L, 0);
    return 3;
}

// Case

static int u8_convert(lua_State* L, int mode)
{
    size_t n;
    const uc* s = (const uc*)luaL_checklstring(L, 1, &n);
    const uc* e = s + n;
    luaL_Buffer b;
    luaL_buffinit(L, &b);
    for (const uc* p = s; p < e;)
    {
        uint32_t c = *p;
        if (c < 0x80)
        {
            if (mode == 0 ? (c >= 'a' && c <= 'z') : (c >= 'A' && c <= 'Z'))
                c ^= 0x20;
            luaL_addchar(&b, (char)c);
            ++p;
            continue;
        }
        uint32_t cp;
        int k = u8_decode(p, e, &cp);
        if (k == 0) // broken byte — copied as is
        {
            luaL_addchar(&b, (char)c);
            ++p;
            continue;
        }
        uint32_t m = mode == 0 ? U8_UPPER(cp) : mode == 1 ? U8_LOWER(cp) : U8_FOLD(cp);
        if (m == cp)
            luaL_addlstring(&b, (const char*)p, (size_t)k);
        else
        {
            char tmp[4];
            luaL_addlstring(&b, tmp, (size_t)u8_encode(tmp, m));
        }
        p += k;
    }
    luaL_pushresult(&b);
    return 1;
}

static int u8_upper(lua_State* L) { return u8_convert(L, 0); }
static int u8_lower(lua_State* L) { return u8_convert(L, 1); }
static int u8_fold(lua_State* L) { return u8_convert(L, 2); }

// Code point for comparison: case-folded; a broken byte sorts above Unicode, by its byte value.
static const uc* u8_foldnext(const uc* p, const uc* e, uint32_t* out)
{
    uint32_t cp;
    int k = u8_decode(p, e, &cp);
    if (k == 0)
    {
        *out = 0x110000u + *p;
        return p + 1;
    }
    *out = cp < 0x80 ? (cp >= 'A' && cp <= 'Z' ? cp | 0x20 : cp) : U8_FOLD(cp);
    return p + k;
}

// utf8.ncasecmp(a, b) — -1, 0 or 1, ignoring case (simple folding, ß ≠ ss).
static int u8_ncasecmp(lua_State* L)
{
    size_t na, nb;
    const uc* a = (const uc*)luaL_checklstring(L, 1, &na);
    const uc* b = (const uc*)luaL_checklstring(L, 2, &nb);
    const uc *ea = a + na, *eb = b + nb;
    while (a < ea && b < eb)
    {
        uint32_t ca, cb;
        a = u8_foldnext(a, ea, &ca);
        b = u8_foldnext(b, eb, &cb);
        if (ca != cb)
        {
            lua_pushinteger(L, ca < cb ? -1 : 1);
            return 1;
        }
    }
    lua_pushinteger(L, a < ea ? 1 : (b < eb ? -1 : 0));
    return 1;
}

// Validation and cleanup

// utf8.isvalid(s) — true, or false and the position of the first broken byte.
static int u8_isvalid(lua_State* L)
{
    size_t n;
    const uc* s = (const uc*)luaL_checklstring(L, 1, &n);
    const uc* e = s + n;
    for (const uc* p = s; p < e;)
    {
        if (*p < 0x80)
        {
            ++p;
            continue;
        }
        uint32_t cp;
        int k = u8_decode(p, e, &cp);
        if (k == 0)
        {
            lua_pushboolean(L, 0);
            lua_pushinteger(L, (lua_Integer)(p - s) + 1);
            return 2;
        }
        p += k;
    }
    lua_pushboolean(L, 1);
    return 1;
}

// Length of the valid prefix of the string, in bytes.
static size_t u8_validprefix(const uc* s, size_t n)
{
    const uc* e = s + n;
    const uc* p = s;
    while (p < e)
    {
        uint32_t cp;
        int k = *p < 0x80 ? 1 : u8_decode(p, e, &cp);
        if (k == 0)
            break;
        p += k;
    }
    return (size_t)(p - s);
}

// utf8.clean(s [, repl]) — replaces each run of broken bytes with repl (U+FFFD by default).
// Returns the string and true if the original was valid.
static int u8_clean(lua_State* L)
{
    size_t n, rl;
    const uc* s = (const uc*)luaL_checklstring(L, 1, &n);
    const char* r = luaL_optlstring(L, 2, "\xEF\xBF\xBD", &rl);
    luaL_argcheck(L, u8_validprefix((const uc*)r, rl) == rl, 2, "replacement is not valid UTF-8");
    size_t i = u8_validprefix(s, n);
    if (i == n)
    {
        lua_settop(L, 1);
        lua_pushboolean(L, 1);
        return 2;
    }
    const uc* e = s + n;
    luaL_Buffer b;
    luaL_buffinit(L, &b);
    luaL_addlstring(&b, (const char*)s, i);
    int bad = 0;
    for (const uc* p = s + i; p < e;)
    {
        uint32_t cp;
        int k = *p < 0x80 ? 1 : u8_decode(p, e, &cp);
        if (k)
        {
            luaL_addlstring(&b, (const char*)p, (size_t)k);
            p += k;
            bad = 0;
        }
        else
        {
            if (!bad)
                luaL_addlstring(&b, r, rl);
            bad = 1;
            ++p;
        }
    }
    luaL_pushresult(&b);
    lua_pushboolean(L, 0);
    return 2;
}

// Graphemes (UAX #29: extended grapheme clusters)

enum
{
    GB_OTHER, GB_CR, GB_LF, GB_CONTROL, GB_EXTEND, GB_ZWJ, GB_RI, GB_PREPEND,
    GB_SPACINGMARK, GB_L, GB_V, GB_T, GB_LV, GB_LVT
};
enum { INCB_NONE, INCB_LINKER, INCB_CONSONANT, INCB_EXTEND };
#define GB_EXTPICT 0x10

// Property: low 4 bits — Grapheme_Cluster_Break, bit 4 — Extended_Pictographic,
// bits 5-6 — Indic_Conjunct_Break.
static uint32_t u8_gprop(uint32_t cp)
{
    if (cp >= 0xAC00 && cp <= 0xD7A3)
        return (cp - 0xAC00) % 28 == 0 ? GB_LV : GB_LVT;
    if (cp >= 0x20 && cp < 0x7F)
        return GB_OTHER;
    int i = u8_inrange(u8_grapheme_range, U8_COUNT(u8_grapheme_range), cp);
    return i < 0 ? (uint32_t)GB_OTHER : u8_grapheme_value[i];
}

struct u8_gstate
{
    uint32_t prev;  // property of the previous code point
    int emoji;      // GB11: 0 — none, 1 — ExtPict Extend*, 2 — ExtPict Extend* ZWJ
    int ri;         // GB12/13: how many Regional_Indicator in a row
    int incb;       // GB9c: 0 — none, 1 — Consonant [Extend|Linker]*, 2 — after Linker
};

static void u8_gupdate(u8_gstate* st, uint32_t cur)
{
    uint32_t g = cur & 0x0F, ic = (cur >> 5) & 3;
    st->prev = cur;
    if (cur & GB_EXTPICT)
        st->emoji = 1;
    else if (g == GB_EXTEND && st->emoji == 1)
        st->emoji = 1;
    else if (g == GB_ZWJ && st->emoji == 1)
        st->emoji = 2;
    else
        st->emoji = 0;
    st->ri = g == GB_RI ? st->ri + 1 : 0;
    if (ic == INCB_CONSONANT)
        st->incb = 1;
    else if (ic == INCB_LINKER && st->incb)
        st->incb = 2;
    else if (!(ic == INCB_EXTEND && st->incb))
        st->incb = 0;
}

static int u8_gbreak(const u8_gstate* st, uint32_t cur)
{
    uint32_t p = st->prev & 0x0F, c = cur & 0x0F;
    if (p == GB_CR && c == GB_LF)
        return 0; // GB3
    if (p == GB_CR || p == GB_LF || p == GB_CONTROL)
        return 1; // GB4
    if (c == GB_CR || c == GB_LF || c == GB_CONTROL)
        return 1; // GB5
    if (p == GB_L && (c == GB_L || c == GB_V || c == GB_LV || c == GB_LVT))
        return 0; // GB6
    if ((p == GB_LV || p == GB_V) && (c == GB_V || c == GB_T))
        return 0; // GB7
    if ((p == GB_LVT || p == GB_T) && c == GB_T)
        return 0; // GB8
    if (c == GB_EXTEND || c == GB_ZWJ || c == GB_SPACINGMARK || p == GB_PREPEND)
        return 0; // GB9, GB9a, GB9b
    if (((cur >> 5) & 3) == INCB_CONSONANT && st->incb == 2)
        return 0; // GB9c
    if (p == GB_ZWJ && (cur & GB_EXTPICT) && st->emoji == 2)
        return 0; // GB11
    if (p == GB_RI && c == GB_RI && st->ri % 2 == 1)
        return 0; // GB12, GB13
    return 1; // GB999
}

// End of the grapheme that starts at p (p < e).
static const uc* u8_gnext(const uc* p, const uc* e)
{
    uint32_t cp;
    u8_gstate st = { 0, 0, 0, 0 };
    p = u8_take(p, e, &cp);
    u8_gupdate(&st, u8_gprop(cp));
    while (p < e)
    {
        const uc* q = u8_take(p, e, &cp);
        uint32_t prop = u8_gprop(cp);
        if (u8_gbreak(&st, prop))
            break;
        u8_gupdate(&st, prop);
        p = q;
    }
    return p;
}

static lua_Integer u8_gcount(const uc* s, size_t n)
{
    lua_Integer count = 0;
    for (const uc* p = s; p < s + n; p = u8_gnext(p, s + n))
        ++count;
    return count;
}

// Offset of the start of grapheme k (k >= 1), or n.
static size_t u8_gfwd(const uc* s, size_t n, lua_Integer k)
{
    const uc* p = s;
    while (k > 1 && p < s + n)
    {
        p = u8_gnext(p, s + n);
        --k;
    }
    return (size_t)(p - s);
}

// utf8.grapheme_len(s) — number of user-perceived characters (graphemes).
static int u8_grapheme_len(lua_State* L)
{
    size_t n;
    const uc* s = (const uc*)luaL_checklstring(L, 1, &n);
    lua_pushinteger(L, u8_gcount(s, n));
    return 1;
}

// utf8.grapheme_sub(s, i [, j]) — like string.sub, but in graphemes.
static int u8_grapheme_sub(lua_State* L)
{
    size_t n;
    const uc* s = (const uc*)luaL_checklstring(L, 1, &n);
    lua_Integer i = u8_clampidx(luaL_optinteger(L, 2, 1), n);
    lua_Integer j = u8_clampidx(luaL_optinteger(L, 3, -1), n);
    if (i < 0 || j < 0)
    {
        lua_Integer count = u8_gcount(s, n);
        if (i < 0)
            i = count + i + 1;
        if (j < 0)
            j = count + j + 1;
    }
    if (i < 1)
        i = 1;
    if (j < i)
    {
        lua_pushliteral(L, "");
        return 1;
    }
    size_t b = u8_gfwd(s, n, i);
    const uc* e = s + b;
    for (lua_Integer k = i; k <= j && e < s + n; ++k)
        e = u8_gnext(e, s + n);
    lua_pushlstring(L, (const char*)s + b, (size_t)(e - (s + b)));
    return 1;
}

static int u8_grapheme_aux(lua_State* L)
{
    size_t n;
    const uc* s = (const uc*)lua_tolstring(L, lua_upvalueindex(1), &n);
    lua_Integer p = lua_tointeger(L, lua_upvalueindex(2));
    if (p < 0 || (size_t)p >= n)
        return 0;
    const uc* e = u8_gnext(s + p, s + n);
    lua_pushinteger(L, (lua_Integer)(e - s));
    lua_replace(L, lua_upvalueindex(2));
    lua_pushinteger(L, p + 1);
    lua_pushinteger(L, (lua_Integer)(e - s));
    return 2;
}

// utf8.grapheme_indices(s) — for first, last in ...: byte bounds of each grapheme.
static int u8_grapheme_indices(lua_State* L)
{
    luaL_checkstring(L, 1);
    lua_settop(L, 1);
    lua_pushinteger(L, 0);
    lua_pushcclosure(L, u8_grapheme_aux, 2);
    return 1;
}

// Character classes

static uint32_t u8_checkcp(lua_State* L)
{
    lua_Integer c = luaL_checkinteger(L, 1);
    return c < 0 || c > 0x10FFFF ? 0x110000u : (uint32_t)c;
}

// utf8.isalpha(cp) — a letter of any script (Alphabetic property).
static int u8_isalpha(lua_State* L)
{
    uint32_t c = u8_checkcp(L);
    int r = c < 0x80 ? ((c | 0x20) >= 'a' && (c | 0x20) <= 'z') : u8_inrange(u8_alpha, U8_COUNT(u8_alpha), c) >= 0;
    lua_pushboolean(L, r);
    return 1;
}

// utf8.isdigit(cp) — a decimal digit of any script (category Nd).
static int u8_isdigit(lua_State* L)
{
    uint32_t c = u8_checkcp(L);
    int r = c < 0x80 ? (c >= '0' && c <= '9') : u8_inrange(u8_digit, U8_COUNT(u8_digit), c) >= 0;
    lua_pushboolean(L, r);
    return 1;
}

// utf8.isspace(cp) — whitespace, including no-break and wide spaces (White_Space).
static int u8_isspace(lua_State* L)
{
    uint32_t c = u8_checkcp(L);
    lua_pushboolean(L, u8_inrange(u8_space, U8_COUNT(u8_space), c) >= 0);
    return 1;
}

// Druid compatibility: gmatch(s, ".") and match

static int u8_gmatch_aux(lua_State* L)
{
    size_t n;
    const uc* s = (const uc*)lua_tolstring(L, lua_upvalueindex(1), &n);
    lua_Integer p = lua_tointeger(L, lua_upvalueindex(2));
    if (p < 0 || (size_t)p >= n)
        return 0;
    const uc* e = u8_skip(s + p, s + n);
    lua_pushinteger(L, (lua_Integer)(e - s));
    lua_replace(L, lua_upvalueindex(2));
    lua_pushlstring(L, (const char*)s + p, (size_t)(e - (s + p)));
    return 1;
}

// utf8.gmatch(s, pattern): "." iterates characters; anything else is string.gmatch, in bytes.
static int u8_gmatch(lua_State* L)
{
    luaL_checkstring(L, 1);
    size_t pl;
    const char* pat = luaL_checklstring(L, 2, &pl);
    if (pl == 1 && pat[0] == '.')
    {
        lua_settop(L, 1);
        lua_pushinteger(L, 0);
        lua_pushcclosure(L, u8_gmatch_aux, 2);
        return 1;
    }
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, lua_gettop(L) - 1, LUA_MULTRET);
    return lua_gettop(L);
}

// Registration

static const luaL_Reg u8_funcs[] = {
    { "len", u8_len },
    { "sub", u8_sub },
    { "offset", u8_offset },
    { "char", u8_char },
    { "codepoint", u8_codepoint },
    { "codes", u8_codes },
    { "upper", u8_upper },
    { "lower", u8_lower },
    { "fold", u8_fold },
    { "ncasecmp", u8_ncasecmp },
    { "isvalid", u8_isvalid },
    { "clean", u8_clean },
    { "grapheme_len", u8_grapheme_len },
    { "grapheme_sub", u8_grapheme_sub },
    { "grapheme_indices", u8_grapheme_indices },
    { "isalpha", u8_isalpha },
    { "isdigit", u8_isdigit },
    { "isspace", u8_isspace },
    { 0, 0 }
};

// Stores the utf8 table in a global and leaves it on the stack.
static void u8_register(lua_State* L)
{
    luaL_register(L, "utf8", u8_funcs);
    lua_pushliteral(L, "[%z\x01-\x7F\xC2-\xF4][\x80-\xBF]*");
    lua_setfield(L, -2, "charpattern");
    lua_pushliteral(L, U8_UNICODE_VERSION);
    lua_setfield(L, -2, "unicode_version");
    lua_getglobal(L, "string");
    if (lua_istable(L, -1))
    {
        lua_getfield(L, -1, "gmatch");
        lua_pushcclosure(L, u8_gmatch, 1);
        lua_setfield(L, -3, "gmatch");
        lua_getfield(L, -1, "match");
        lua_setfield(L, -3, "match");
    }
    lua_pop(L, 1);
}

#if defined(U8_HOST)

extern "C" int luaopen_utf8(lua_State* L)
{
    u8_register(L);
    return 1;
}

#else

static dmExtension::Result Utf8Initialize(dmExtension::Params* params)
{
    lua_State* L = params->m_L;
    u8_register(L);
    lua_pop(L, 1);
    return dmExtension::RESULT_OK;
}

static dmExtension::Result Utf8Finalize(dmExtension::Params* params)
{
    (void)params;
    return dmExtension::RESULT_OK;
}

// The symbol must match name in ext.manifest
DM_DECLARE_EXTENSION(Utf8, "Utf8", 0, 0, Utf8Initialize, 0, 0, Utf8Finalize)

#endif
