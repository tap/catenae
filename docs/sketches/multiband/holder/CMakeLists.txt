# Copyright 2026 Timothy Place
#
# The band holder's and the multiband's part of the sketch: its tests, and the programs README.md
# runs. A part's own CMakeLists.txt is all a part adds to the build (../README.md).

sketch_requires(crossover)

# catedyn, beside this repository by default: its compressor, limiter and gate run in the bands. Its
# designers are compiled here from its own sources, over this checkout and not over its pin, so its
# build is not entered. Without it the tests that need it are left out, and build.sh's output says so.
set(_catedyn "$ENV{CATEDYN_ROOT}")
if(NOT _catedyn)
    set(_catedyn "${PROJECT_SOURCE_DIR}/../../../../catedyn")
endif()
get_filename_component(_catedyn "${_catedyn}" ABSOLUTE)
set(_catedyn_tests)
if(EXISTS "${_catedyn}/include/catedyn/compressor.h")
    message(STATUS "sketch: holder: catedyn's stages from ${_catedyn}")
    add_library(sketch_catedyn STATIC "${_catedyn}/src/dynamics_design.cpp" "${_catedyn}/src/gate_design.cpp")
    target_include_directories(sketch_catedyn SYSTEM PUBLIC "${_catedyn}/include" "${_catedyn}/examples")
    target_link_libraries(sketch_catedyn PUBLIC catenae::catenae PRIVATE catenae::contraction)
    set(_catedyn_tests test_multiband_compressor.cpp)
else()
    message(STATUS "sketch: holder: no catedyn at ${_catedyn}: the multiband compressor's tests are left out")
endif()

sketch_add_tests(holder
    SOURCES test_each_band.cpp test_each_band_generic.cpp test_multiband.cpp test_multiband_generic.cpp
            test_dry_path.cpp test_large.cpp ${_catedyn_tests}
    TIMEOUT 600 EMULATED_TIMEOUT 3600)
target_include_directories(sketch_holder_tests PRIVATE "${SKETCH_CATENAE_ROOT}/tests/fixtures")

# Over a library with ../patch/d54.patch, test_large.cpp also puts a large multiband in a parallel's arm.
file(STRINGS "${SKETCH_CATENAE_ROOT}/include/catenae/stage_traits.h" _is_size_exempt REGEX "struct is_size_exempt")
if(_is_size_exempt)
    target_compile_definitions(sketch_holder_tests PRIVATE SKETCH_HAS_IS_SIZE_EXEMPT)
endif()

# The bytes against nested parallels, and of a multiband in each spelling.
sketch_add_program(holder sizes SOURCES sizes.cpp RUN)

# Every type the counted rows are of, built and run once: the shapes to copy.
sketch_add_program(holder shapes SOURCES shapes.cpp RUN)

if(TARGET sketch_catedyn)
    target_link_libraries(sketch_holder_tests PRIVATE sketch_catedyn)
    target_link_libraries(sketch_holder_sizes PRIVATE sketch_catedyn)
    target_link_libraries(sketch_holder_shapes PRIVATE sketch_catedyn)
    target_compile_definitions(sketch_holder_sizes PRIVATE SKETCH_HAS_CATEDYN)
    target_compile_definitions(sketch_holder_shapes PRIVATE SKETCH_HAS_CATEDYN)
endif()
