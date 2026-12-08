#!/usr/bin/env bash
# Host tests of the extension: builds utf8.cpp for Lua 5.1 and LuaJIT, runs the shared cases, checks
# against the Unicode Character Database and GraphemeBreakTest, fuzzes under ASan/UBSan.
#
#   test/host.sh
#
# Needs g++, lua5.1 with headers (liblua5.1-0-dev), curl, git. LuaJIT is taken from LUAJIT_DIR
# (a built src/luajit and headers) or built in $WORK. Temporary files go to WORK
# (/var/tmp/utf8-test by default).

set -e

cd "$(dirname "$0")/.."

WORK=${WORK:-/var/tmp/utf8-test}
UCD=${UCD:-$WORK/ucd-17.0.0}
FUZZ_ITERATIONS=${FUZZ_ITERATIONS:-200000}
mkdir -p "$WORK" "$UCD"

if [ -z "$LUAJIT_DIR" ]; then
  LUAJIT_DIR=$WORK/luajit
  if [ ! -x "$LUAJIT_DIR/src/luajit" ]; then
    rm -rf "$LUAJIT_DIR"
    git clone -q --depth 1 -b v2.1 https://github.com/LuaJIT/LuaJIT.git "$LUAJIT_DIR"
    make -C "$LUAJIT_DIR" -j8 > /dev/null
  fi
fi
LUAJIT=$LUAJIT_DIR/src/luajit

base=https://www.unicode.org/Public/17.0.0/ucd
for f in UnicodeData.txt CaseFolding.txt DerivedCoreProperties.txt PropList.txt auxiliary/GraphemeBreakTest.txt; do
  [ -f "$UCD/$(basename $f)" ] || curl -sSfo "$UCD/$(basename $f)" "$base/$f"
done

build() { # build <dir> <Lua headers> [flags]
  mkdir -p "$WORK/$1"
  g++ -O2 -Wall -Wextra -Werror -fno-exceptions -fPIC -shared -DU8_HOST -I "$2" "${@:3}" \
    utf8/src/utf8.cpp -o "$WORK/$1/utf8.so"
}
build lua51 /usr/include/lua5.1
build luajit "$LUAJIT_DIR/src"
build asan /usr/include/lua5.1 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all

run() { # run <dir with utf8.so> <interpreter...>
  local dir=$1
  shift
  echo "== $*"
  LUA_PATH="./?.lua" LUA_CPATH="$WORK/$dir/?.so" "$@" test/host.lua "$UCD"
}
run lua51 lua5.1
run luajit "$LUAJIT"
run luajit "$LUAJIT" -joff

echo "== fuzz (ASan + UBSan, lua5.1)"
asan=$(g++ -print-file-name=libasan.so)
ubsan=$(g++ -print-file-name=libubsan.so)
for seed in 1 2 3 4; do
  LD_PRELOAD="$asan $ubsan" ASAN_OPTIONS=detect_leaks=0 LUA_PATH="./?.lua" LUA_CPATH="$WORK/asan/?.so" \
    lua5.1 test/fuzz.lua $seed "$FUZZ_ITERATIONS"
done
echo "== fuzz (LuaJIT)"
LUA_CPATH="$WORK/luajit/?.so" "$LUAJIT" test/fuzz.lua 5 "$FUZZ_ITERATIONS"

echo "all host tests passed"
