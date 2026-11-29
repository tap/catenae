# Copyright 2026 Timothy Place and the catenae contributors
#
# The C ABI (PLAN.md section 7.5, D45): catenae_manifest.h expanded into the C header and, a
# notebook's section a file, into the definitions here. They compile on every leg that builds
# them, so every target's sizes are checked against the manifest's capacities. On a host they are
# also the one shared target, catenae_c, that the battery and the notebooks load: it exports the
# manifest's functions and nothing else, which capi.TheSharedTargetExportsTheManifest pins.
enable_language(C)

file(GLOB _catenae_c_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")
add_library(catenae_c_objects OBJECT ${_catenae_c_sources})
target_include_directories(catenae_c_objects PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
                           PRIVATE "${PROJECT_SOURCE_DIR}/examples")
# The numbers are the battery's: contraction off, as the compiled core and the battery are.
target_link_libraries(catenae_c_objects PUBLIC catenae::catenae PRIVATE catenae_test_warnings catenae_contraction)
target_compile_definitions(catenae_c_objects PRIVATE CATENAE_C_BUILDING_SHARED)
set_target_properties(catenae_c_objects PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden
                                                   VISIBILITY_INLINES_HIDDEN ON)
if(NOT MSVC)
    target_compile_options(catenae_c_objects PRIVATE -ffunction-sections -fdata-sections)
endif()

if(NOT CMAKE_CROSSCOMPILING)
    add_library(catenae_c SHARED)
    target_link_libraries(catenae_c PRIVATE catenae_c_objects catenae::catenae catenae::trap_handler)
    set_target_properties(catenae_c PROPERTIES POSITION_INDEPENDENT_CODE ON)
    # Only the manifest's functions leave the library, whatever the static core it links holds.
    if(APPLE)
        target_link_options(catenae_c PRIVATE "LINKER:-exported_symbol,_catenae_c_*")
    elseif(NOT WIN32)
        target_link_options(catenae_c PRIVATE "LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/exports.map")
        set_property(TARGET catenae_c APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/exports.map")
    endif()
endif()
