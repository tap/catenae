# Copyright 2026 Timothy Place
#
# Throwaway evidence for docs/design/cancellers.md, section 11.5: MuTap's bare-metal battery built
# as catenae's Cortex-M4 soft-float leg builds its own (cmake/arm-cortex-m4-mps2.cmake with
# CATENAE_M4_FPU off), on MuTap's CMake: the M4 without its FPU, MPS2 AN386 under qemu-system-arm,
# catenae's linker script and start-up from its platform/. Passed to MuTap's CMake as
# -DCMAKE_TOOLCHAIN_FILE, from this file's place in a catenae checkout.

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)
set(CMAKE_C_COMPILER arm-none-eabi-gcc)
set(CMAKE_CXX_COMPILER arm-none-eabi-g++)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(CMAKE_C_FLAGS_INIT "-mcpu=cortex-m4 -mthumb -mfloat-abi=soft -ffunction-sections -fdata-sections")
set(CMAKE_CXX_FLAGS_INIT "${CMAKE_C_FLAGS_INIT}")
get_filename_component(_measure_platform "${CMAKE_CURRENT_LIST_DIR}/../../../../platform" ABSOLUTE)
set(CMAKE_EXE_LINKER_FLAGS_INIT
    "--specs=rdimon.specs -nostartfiles -Wl,--gc-sections -T${_measure_platform}/mps2_an386.ld -x c ${_measure_platform}/cortexm_startup.c -x none")
set(CMAKE_CROSSCOMPILING_EMULATOR "qemu-system-arm;-M;mps2-an386;-nographic;-semihosting;-kernel")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
# As MuTap's M33 file: no MVE, so DspTap's own float32 FFT, and MuTap's one-shot bare-metal main.
set(TAP_DSP_FFT_CMSIS OFF CACHE BOOL "No MVE on the Cortex-M4: srdif float32 FFT")
set(MUTAP_BARE_METAL ON)
