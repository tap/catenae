#!/bin/sh
# Copyright 2026 Timothy Place
# Rehearse the Catenae side with a preinstalled GRIN package, on Linux.
set -eu
prefix=${1:?absolute GRIN install prefix}
generated=${2:?absolute generated include directory containing catenae/config.h}
cd "$(dirname "$0")/../.."
root=${3:-$PWD}
test -f "$prefix/lib/cmake/grin/grinConfig.cmake"
test -f "$generated/catenae/config.h"
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
cp grin/tests/catenae.cpp grin/tests/playback.cpp grin/integration/system.cpp grin/integration/calendar.h "$d/"
cat > "$d/CMakeLists.txt" <<'CMAKE'
cmake_minimum_required(VERSION 3.25)
project(grin_consumer LANGUAGES CXX)
enable_testing()
find_package(grin CONFIG REQUIRED PATHS "${GRIN_INSTALL_DIR}/lib/cmake/grin" NO_DEFAULT_PATH)
find_package(Threads REQUIRED)
add_compile_options(-fno-exceptions -fno-rtti -ffp-contract=off)
add_library(support STATIC
    "${CAT_ROOT}/src/biquad_design.cpp" "${CAT_ROOT}/src/frame_clock.cpp" "${CAT_ROOT}/src/handler/trap.cpp")
target_include_directories(support PUBLIC "${CAT_GENERATED}" "${CAT_ROOT}/include" "${CAT_ROOT}/tests/support")
foreach(test catenae playback system)
    add_executable(${test} "${test}.cpp")
    target_link_libraries(${test} PRIVATE grin::grin support Threads::Threads)
    add_test(NAME ${test} COMMAND ${test})
    set_tests_properties(${test} PROPERTIES TIMEOUT 60)
endforeach()
# The startup initializer can disappear if left in an unreferenced archive member.
target_sources(system PRIVATE "${CAT_ROOT}/tests/support/catenae_test/floating_point.cpp")
CMAKE
cmake -S "$d" -B "$d/build" -DGRIN_INSTALL_DIR="$prefix" -DCAT_GENERATED="$generated" -DCAT_ROOT="$root" -DCMAKE_BUILD_TYPE=Release
cmake --build "$d/build" --parallel 3
ctest --test-dir "$d/build" --output-on-failure
