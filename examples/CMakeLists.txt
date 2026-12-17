# Copyright 2026 Timothy Place
#
# The examples the guide includes (PLAN.md section 11.2, rule 5): every listing on a guide page
# comes from a file here, which the build compiles and CTest runs. An example passes when it
# exits 0 and prints its CATENAE_EXAMPLE_DONE line (the bare-metal legs judge the text, since
# semihosting does not reliably carry an exit code).
function(catenae_add_example name)
    add_executable(catenae_example_${name} ${name}.cpp)
    target_link_libraries(catenae_example_${name} PRIVATE catenae::catenae catenae::trap_handler catenae_test_warnings)
    add_test(NAME example.${name} COMMAND catenae_example_${name})
    set_tests_properties(example.${name} PROPERTIES PASS_REGULAR_EXPRESSION "CATENAE_EXAMPLE_DONE ok=1" TIMEOUT 120)
endfunction()

catenae_add_example(print_version)
catenae_add_example(stages_and_chains)
catenae_add_example(writing_a_stage)
target_include_directories(catenae_example_writing_a_stage PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
catenae_add_example(writing_a_controlled_stage)
target_include_directories(catenae_example_writing_a_controlled_stage PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
catenae_add_example(bursts_and_buffering)
target_include_directories(catenae_example_bursts_and_buffering PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
catenae_add_example(edges)
catenae_add_example(audio_callback)
target_include_directories(catenae_example_audio_callback PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
catenae_add_example(arithmetic_costs)
catenae_add_example(overdrive)
target_include_directories(catenae_example_overdrive PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
catenae_add_example(dynamics)
target_include_directories(catenae_example_dynamics PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
catenae_add_example(leveling)
target_include_directories(catenae_example_leveling PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
catenae_add_example(planar)
catenae_add_example(long_filter)
target_include_directories(catenae_example_long_filter PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
catenae_add_example(meters)
target_include_directories(catenae_example_meters PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
catenae_add_example(loudness)
target_include_directories(catenae_example_loudness PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
catenae_add_example(denoise)
target_include_directories(catenae_example_denoise PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(catenae_example_arithmetic_costs PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
catenae_add_example(fixed_point)
catenae_add_example(fft_back_end)
catenae_add_example(test_signals)
target_include_directories(catenae_example_test_signals PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
catenae_add_example(lfo_sweep)
target_include_directories(catenae_example_lfo_sweep PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
catenae_add_example(ducking)
target_include_directories(catenae_example_ducking PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
catenae_add_example(ring_modulator)
target_include_directories(catenae_example_ring_modulator PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
catenae_add_example(slapback)
target_include_directories(catenae_example_slapback PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
catenae_add_example(rate_within_a_family)
target_include_directories(catenae_example_rate_within_a_family PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
catenae_add_example(between_44k1_and_48k)
target_include_directories(catenae_example_between_44k1_and_48k PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(catenae_example_fixed_point PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
# Its floors are pinned at contraction off, as the battery's are: a fused multiply-add moves float's.
target_link_libraries(catenae_example_fixed_point PRIVATE catenae_contraction)

# Its figure (guide/src/figures/steady.svg) is drawn from its output: on a host with Python, the
# figure is drawn again and must be the committed one.
if(NOT CMAKE_CROSSCOMPILING)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME example.bursts_and_buffering_figure
                 COMMAND "${CMAKE_COMMAND}" "-DEXAMPLE=$<TARGET_FILE:catenae_example_bursts_and_buffering>"
                         "-DPYTHON=${Python3_EXECUTABLE}" "-DSCRIPT=${PROJECT_SOURCE_DIR}/scripts/figure_steady.py"
                         "-DFIGURE=${PROJECT_SOURCE_DIR}/guide/src/figures/steady.svg"
                         "-DWORK=${CMAKE_CURRENT_BINARY_DIR}" -P "${CMAKE_CURRENT_SOURCE_DIR}/figure_check.cmake")
    endif()
endif()

# Two clocks: a minute or two of two clocks on one thread, the converter's every frame resampled;
# hosted only, since under emulation a soft-float core takes hours over it. The bare-metal legs
# run the converter in the battery, with a timer interrupt as its producer. Under Hexagon's QEMU it
# ran past the other examples' 120 s (CI run 46568297196): there it has the emulated battery's 600.
if(NOT CATENAE_BARE_METAL)
    catenae_add_example(two_clocks)
    if(CMAKE_CROSSCOMPILING)
        set_tests_properties(example.two_clocks PROPERTIES TIMEOUT 600)
    endif()
endif()

# Echo and Feedback: seconds of a call and of a loop at 16 and 48 kHz, every hop adapted; hosted only,
# as Two clocks is, since under emulation a soft-float core takes many minutes over them. The bare-metal
# legs run the cancellers in their batteries. Under Hexagon's QEMU they have the emulated battery's 600 s.
if(NOT CATENAE_BARE_METAL)
    foreach(_example echo feedback)
        catenae_add_example(${_example})
        target_include_directories(catenae_example_${_example} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
        if(CMAKE_CROSSCOMPILING)
            set_tests_properties(example.${_example} PROPERTIES TIMEOUT 600)
        endif()
    endforeach()
endif()

# Threads and clocks: a mailbox and a junction across threads, on a host that has them.
if(NOT CATENAE_BARE_METAL)
    find_package(Threads QUIET)
endif()
if(Threads_FOUND)
    catenae_add_example(threads_and_clocks)
    target_link_libraries(catenae_example_threads_and_clocks PRIVATE Threads::Threads)
    # A filter that moves: a control thread posts a sweep's designs through a mailbox.
    catenae_add_example(filter_sweep)
    target_link_libraries(catenae_example_filter_sweep PRIVATE Threads::Threads)
    # What one would naturally write instead (guide: Threads and clocks), built only under the
    # thread sanitizer, where it passes when the sanitizer reports its data race: it never runs
    # in the battery, and the race is the point.
    if(CMAKE_CXX_FLAGS MATCHES "-fsanitize=thread")
        add_executable(catenae_example_racy_level racy_level.cpp)
        target_link_libraries(catenae_example_racy_level PRIVATE catenae_test_warnings Threads::Threads)
        add_test(NAME example.racy_level_is_a_data_race COMMAND catenae_example_racy_level)
        set_tests_properties(example.racy_level_is_a_data_race PROPERTIES
                             PASS_REGULAR_EXPRESSION "WARNING: ThreadSanitizer: data race" TIMEOUT 120)
    endif()
endif()

# The guide's strawman: what one would naturally write instead of a chain. Its nodes are a
# library of their own so that the ratchet's workload counts the same code.
add_library(catenae_example_graph STATIC run_time_graph.cpp)
target_include_directories(catenae_example_graph PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(catenae_example_graph PRIVATE catenae_test_warnings catenae_no_exceptions)
add_executable(catenae_example_run_time_graph run_time_graph_main.cpp)
target_link_libraries(catenae_example_run_time_graph PRIVATE catenae_example_graph catenae_test_warnings)
add_test(NAME example.run_time_graph COMMAND catenae_example_run_time_graph)
set_tests_properties(example.run_time_graph PROPERTIES PASS_REGULAR_EXPRESSION "CATENAE_EXAMPLE_DONE ok=1" TIMEOUT 120)
catenae_add_example(voice)
target_include_directories(catenae_example_voice PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
