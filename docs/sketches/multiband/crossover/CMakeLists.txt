# Copyright 2026 Timothy Place
#
# The crossover's part of the sketch: its designer in the sketch's library, its tests, and the
# programs README.md runs. A part's own CMakeLists.txt is all a part adds to the build (../README.md).

sketch_add_sources(crossover_design.cpp)

# A board's code memory does not hold the whole battery (4 MB, the M55's 2), so there the generic harness's
# five orders are an image of their own, which boards.sh records beside the first.
set(_orders test_generic_order1.cpp test_generic_order2.cpp test_generic_order3.cpp test_generic_order4.cpp
            test_generic_order8.cpp)
if(CATENAE_BARE_METAL)
    catenae_add_test_image(sketch_crossover_orders_tests SOURCES ${_orders} LABELS crossover TEST_PREFIX crossover.
                           NOT_ON_SITE TIMEOUT 600 EMULATED_TIMEOUT 3600)
    target_link_libraries(sketch_crossover_orders_tests PRIVATE sketch sketch_warnings)
    target_include_directories(sketch_crossover_orders_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    _sketch_part(crossover sketch_crossover_orders_tests)
    set(_orders)
endif()
sketch_add_tests(crossover
    SOURCES test_crossover.cpp test_crossover_ramp.cpp test_crossover_response.cpp
            test_crossover_limits.cpp ${_orders}
    TIMEOUT 600 EMULATED_TIMEOUT 3600)

# What a crossover's memory is, printed.
sketch_add_program(crossover sizes SOURCES sizes.cpp RUN)

# The two forms against one another under this tree's flags (rest_loop.sh builds it again with
# other flags and with the resting loop each way).
sketch_add_program(crossover rest_probe SOURCES rest_probe.cpp RUN)

# The designer's bounds against what they bound (a minute: run by hand, README.md).
sketch_add_program(crossover bounds SOURCES bounds.cpp)

# A design that moves under a signal, and a quiet tone on a constant (minutes: run by hand, README.md).
sketch_add_program(crossover motion SOURCES motion.cpp)

# How loud a move is by where the old corners were, over the whole range (a quarter of an hour), and what a
# crossover that stands still does over it (a minute): run by hand, on the host alone.
if(NOT CATENAE_BARE_METAL)
    sketch_add_program(crossover loud SOURCES loud.cpp)
    sketch_add_program(crossover still SOURCES still.cpp)
endif()

# The counted rows: the static form, the moving form at rest and the moving form ramping every frame.
foreach(_bands 2 3 4 8 10)
    sketch_add_workload(crossover crossover_steps_${_bands}_f32 SOURCES workload.cpp DEFINITIONS SKETCH_X_BANDS=${_bands} SKETCH_X_FORM=0)
    sketch_add_workload(crossover crossover_rest_${_bands}_f32 SOURCES workload.cpp DEFINITIONS SKETCH_X_BANDS=${_bands} SKETCH_X_FORM=1)
    sketch_add_workload(crossover crossover_ramp_${_bands}_f32 SOURCES workload.cpp DEFINITIONS SKETCH_X_BANDS=${_bands} SKETCH_X_FORM=2)
endforeach()
foreach(_form steps rest ramp)
    if(_form STREQUAL "steps")
        set(_number 0)
    elseif(_form STREQUAL "rest")
        set(_number 1)
    else()
        set(_number 2)
    endif()
    sketch_add_workload(crossover crossover_${_form}_4_lr8_f32 SOURCES workload.cpp
                        DEFINITIONS SKETCH_X_BANDS=4 SKETCH_X_ORDER=8 SKETCH_X_FORM=${_number})
    sketch_add_workload(crossover crossover_${_form}_4_lr2_f32 SOURCES workload.cpp
                        DEFINITIONS SKETCH_X_BANDS=4 SKETCH_X_ORDER=2 SKETCH_X_FORM=${_number})
    sketch_add_workload(crossover crossover_${_form}_4_f64 SOURCES workload.cpp
                        DEFINITIONS SKETCH_X_BANDS=4 SKETCH_X_DOUBLE=1 SKETCH_X_FORM=${_number})
    sketch_add_workload(crossover crossover_${_form}_4_mono_f32 SOURCES workload.cpp
                        DEFINITIONS SKETCH_X_BANDS=4 SKETCH_X_CH=1 SKETCH_X_FORM=${_number})
endforeach()

# The static form with its design hidden from the compiler, which folds none of its words (rest_board.py).
foreach(_bands 2 3 4 8 10)
    sketch_add_workload(crossover crossover_hidden_${_bands}_f32 SOURCES workload.cpp DEFINITIONS SKETCH_X_BANDS=${_bands} SKETCH_X_FORM=4)
endforeach()
sketch_add_workload(crossover crossover_hidden_4_lr8_f32 SOURCES workload.cpp
                    DEFINITIONS SKETCH_X_BANDS=4 SKETCH_X_ORDER=8 SKETCH_X_FORM=4)
sketch_add_workload(crossover crossover_hidden_4_lr2_f32 SOURCES workload.cpp
                    DEFINITIONS SKETCH_X_BANDS=4 SKETCH_X_ORDER=2 SKETCH_X_FORM=4)
sketch_add_workload(crossover crossover_hidden_4_f64 SOURCES workload.cpp
                    DEFINITIONS SKETCH_X_BANDS=4 SKETCH_X_DOUBLE=1 SKETCH_X_FORM=4)
sketch_add_workload(crossover crossover_hidden_4_mono_f32 SOURCES workload.cpp
                    DEFINITIONS SKETCH_X_BANDS=4 SKETCH_X_CH=1 SKETCH_X_FORM=4)

# What a design costs to make: from_spec() whole, the numbers it reports alone, from_table() over
# numbers made once, and the latency alone, with one state-variable design for scale.
foreach(_bands 2 3 4 10)
    foreach(_order 4 8)
        sketch_add_workload(crossover design_spec_${_bands}_lr${_order}_f32 SOURCES design_workload.cpp
                            DEFINITIONS SKETCH_D_BANDS=${_bands} SKETCH_D_ORDER=${_order} SKETCH_D_FORM=0)
        sketch_add_workload(crossover design_numbers_${_bands}_lr${_order}_f32 SOURCES design_workload.cpp
                            DEFINITIONS SKETCH_D_BANDS=${_bands} SKETCH_D_ORDER=${_order} SKETCH_D_FORM=1)
        sketch_add_workload(crossover design_table_${_bands}_lr${_order}_f32 SOURCES design_workload.cpp
                            DEFINITIONS SKETCH_D_BANDS=${_bands} SKETCH_D_ORDER=${_order} SKETCH_D_FORM=2)
        sketch_add_workload(crossover design_latency_${_bands}_lr${_order}_f32 SOURCES design_workload.cpp
                            DEFINITIONS SKETCH_D_BANDS=${_bands} SKETCH_D_ORDER=${_order} SKETCH_D_FORM=3)
    endforeach()
endforeach()
sketch_add_workload(crossover design_svf_f32 SOURCES design_workload.cpp DEFINITIONS SKETCH_D_FORM=4)
