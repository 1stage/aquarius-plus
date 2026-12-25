cmake_minimum_required(VERSION 3.21)
project(atari2600_probe LANGUAGES C)

set(CHIPS_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/chips" CACHE PATH "Root of the floooh/chips checkout")
if (NOT EXISTS "${CHIPS_SOURCE_DIR}/chips/m6502.h")
    message(FATAL_ERROR "Set CHIPS_SOURCE_DIR to the chips source directory used by the C64 pilot.")
endif()

add_executable(atari2600-probe CartProbe.c)
target_compile_features(atari2600-probe PRIVATE c_std_11)
target_include_directories(atari2600-probe PRIVATE "${CHIPS_SOURCE_DIR}")
