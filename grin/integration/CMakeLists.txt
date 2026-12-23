# Copyright 2026 Timothy Place
# The parent test battery supplies the same floating-point environment as the host.
add_executable(grin_system system.cpp "${CMAKE_SOURCE_DIR}/tests/support/catenae_test/floating_point.cpp")
target_include_directories(grin_system PRIVATE "${CMAKE_SOURCE_DIR}/tests/support")
target_link_libraries(grin_system PRIVATE grin::grin catenae catenae_trap_handler
                      catenae_test_warnings catenae_no_exceptions)
if(MSVC)
    target_compile_options(grin_system PRIVATE /fp:strict)
else()
    target_compile_options(grin_system PRIVATE -ffp-contract=off)
endif()
add_test(NAME grin_system COMMAND grin_system)
