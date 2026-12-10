# Copyright 2026 Timothy Place
#
# The design bridge: catenae_design, a shared library the design notebooks (design/*.md) reach
# their software units through, by ctypes (design/catenae_design_py.py). It is built only with
# -DCATENAE_BUILD_DESIGN=ON, never installed and in no export list, and promises no ABI: its
# functions are whatever the notebooks call, and it may include catenae/detail/. It is compiled as
# the battery is, its warnings the battery's and contraction off, so its bits are the battery's, at
# the shipping level, boundary.

file(GLOB _catenae_design_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/bridge/*.cpp")
add_library(catenae_design SHARED ${_catenae_design_sources})
target_include_directories(catenae_design PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/bridge" "${PROJECT_SOURCE_DIR}/tests/fixtures")
target_link_libraries(catenae_design PRIVATE catenae::catenae catenae::trap_handler catenae_test_warnings
                                             catenae_no_exceptions catenae_contraction)
set_target_properties(catenae_design PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden
                                                VISIBILITY_INLINES_HIDDEN ON)
