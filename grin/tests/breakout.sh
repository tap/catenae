#!/bin/sh
# Copyright 2026 Timothy Place
# Run in an isolated checkout. Never installs to the system prefix.
set -eu
cd "$(dirname "$0")/.."
checkout=$PWD
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
mkdir "$d/grin" "$d/user"
cp -R CMakeLists.txt wscript include src tests capi tools "$d/grin"
cd "$d/grin"
python3 tools/amalgamate.py "$d/a"
python3 tools/amalgamate.py "$d/b"
cmp "$d/a/grin.h" "$d/b/grin.h"
cmp "$d/a/grin.cpp" "$d/b/grin.cpp"
cat > "$d/user/main.cpp" <<'BODY'
#include "grin/prepared.h"
#include "grin/osc.h"
constexpr grin::byte path[]="/gain";
int main(){
    grin::byte buffer[16]{};
    grin::bytes out{};
    const grin::argument value{'f',0x3f800000U,{}};
    if(!grin::encode({buffer,16},{path,5},&value,1,out)) return 1;
    grin::message m{};
    return grin::decode(out,m) && m.payload.size==4 && m.payload.data[0]==63 ? 0:2;
}
BODY
cat > "$d/user/CMakeLists.txt" <<'BODY'
cmake_minimum_required(VERSION 3.25)
project(consumer LANGUAGES C CXX)
find_package(grin CONFIG REQUIRED)
add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE grin::grin)
add_executable(c_consumer capi.c)
target_link_libraries(c_consumer PRIVATE grin::grin_c)
BODY
cp tests/capi.c "$d/user"
cmake -S . -B "$d/build" -DGRIN_BUILD_C_API=ON -DGRIN_BUILD_TUTORIAL=OFF -DCMAKE_INSTALL_PREFIX="$d/install" -DCMAKE_BUILD_TYPE=Release
cmake --build "$d/build" --parallel 3
ctest --test-dir "$d/build" --output-on-failure
cmake --install "$d/build"
cmake -S "$d/user" -B "$d/use" -DCMAKE_PREFIX_PATH="$d/install"
cmake --build "$d/use"
"$d/use/consumer"
"$d/use/c_consumer"
# Treat each chapter as an external package consumer, with no checkout include flags.
cmake -S "$checkout/tutorial" -B "$d/chapters" -DCMAKE_PREFIX_PATH="$d/install" -DCMAKE_BUILD_TYPE=Release
cmake --build "$d/chapters" --parallel 3
ctest --test-dir "$d/chapters" --output-on-failure
sed '/#include "grin\//d' "$d/user/main.cpp" >"$d/a/main.cpp"
for std in 17 20 23; do
    for level in 0 1; do
        flags="-std=c++$std -DGRIN_AUDIT=$level -fno-exceptions -fno-rtti -Wall -Wextra -Werror -Os"
        "${CXX:-g++}" $flags -include "$d/a/grin.h" "$d/a/main.cpp" "$d/a/grin.cpp" -o "$d/out"
        "$d/out"
    done
done
echo "C and C++ package consumers and amalgamated builds passed"
