# Copyright 2026 Timothy Place
#
# The compile-fail battery (PLAN.md section 10, C0b): each case is one source that must not
# compile, and must fail with the message on its "// Expect: " line (a regex). Each case also
# compiles as its own control, with CATENAE_CF_CONTROL defined, in the ordinary build: the
# control is the case with its one defect removed, so a case fails for the reason it names and
# no other. A "// Compilers: " line lists the CMAKE_CXX_COMPILER_IDs a case is for, and a
# "// Requires: " line the FFT engine it needs. catenae_add_compile_fail_cases() of
# cmake/catenae_testing.cmake makes each a target outside the default build, catenae_cf_<name>,
# that CTest asks the build tree to build.
catenae_add_compile_fail_cases(catenae DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/../fixtures" "${CMAKE_CURRENT_SOURCE_DIR}/../support")
