#!/usr/bin/env bash
# Хостовые тесты расширения: сборка utf8.cpp под Lua 5.1 и LuaJIT, общий набор, сверка с базой
# Unicode, GraphemeBreakTest и фаззинг под ASan/UBSan.
#
#   test/host.sh
#
# Нужны g++, lua5.1 с заголовками (liblua5.1-0-dev), curl, git. LuaJIT берётся из LUAJIT_DIR
# (собранный src/luajit и заголовки) или собирается в $WORK. Временные файлы — в WORK
# (по умолчанию /var/tmp/utf8-test).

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

build() { # build <папка> <заголовки Lua> [флаги]
  mkdir -p "$WORK/$1"
  g++ -O2 -Wall -Wextra -Werror -fno-exceptions -fPIC -shared -DU8_HOST -I "$2" "${@:3}" \
    utf8/src/utf8.cpp -o "$WORK/$1/utf8.so"
}
build lua51 /usr/include/lua5.1
build luajit "$LUAJIT_DIR/src"
build asan /usr/include/lua5.1 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all

run() { # run <папка с utf8.so> <интерпретатор...>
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

echo "все хостовые тесты прошли"
