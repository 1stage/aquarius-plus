cmake_minimum_required(VERSION 3.21)
project(c64_windows_pilot LANGUAGES C CXX)

add_library(c64-model STATIC ChipsModel.c)
target_compile_features(c64-model PRIVATE c_std_11)
target_include_directories(c64-model PUBLIC chips)

add_executable(c64-boot-probe BootProbe.c)
target_compile_features(c64-boot-probe PRIVATE c_std_11)
target_compile_definitions(c64-boot-probe PRIVATE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(c64-boot-probe PRIVATE c64-model)

set(AQPLUS_SOURCE_DIR "" CACHE PATH "Aquarius+ source checkout containing CorePlugin.h")
if (AQPLUS_SOURCE_DIR)
    set(emulator "${AQPLUS_SOURCE_DIR}/System/emulator")
    if (NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR
        NOT EXISTS "${emulator}/fpga_cores/CorePlugin.h")
        message(FATAL_ERROR "The C64 plugin requires Windows x64 and an Aquarius+ checkout with CorePlugin.h.")
    endif()
    add_library(c64 MODULE Plugin.cpp)
    target_compile_features(c64 PRIVATE cxx_std_17)
    target_include_directories(c64 PRIVATE "${emulator}/fpga_cores" "${emulator}/esp32/FpgaCores")
    target_link_libraries(c64 PRIVATE c64-model)
endif()
