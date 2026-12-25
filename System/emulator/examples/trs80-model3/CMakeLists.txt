cmake_minimum_required(VERSION 3.21)
project(trs80_model3_probe LANGUAGES C CXX)

get_filename_component(repo "${CMAKE_CURRENT_SOURCE_DIR}/../../../.." ABSOLUTE)
set(AQPLUS_SOURCE_DIR "${repo}" CACHE PATH "Aquarius+ source checkout")
set(emulator "${AQPLUS_SOURCE_DIR}/System/emulator")
set(libz80 "${emulator}/external/libz80")
if (NOT EXISTS "${libz80}/z80.c")
    message(FATAL_ERROR "Set AQPLUS_SOURCE_DIR to an Aquarius+ checkout containing libz80.")
endif()

add_library(model3-machine STATIC Model3.c "${libz80}/z80.c")
target_compile_features(model3-machine PRIVATE c_std_11)
target_include_directories(model3-machine PUBLIC "${libz80}")

add_executable(model3-probe Model3Probe.c)
target_link_libraries(model3-probe PRIVATE model3-machine)

if (WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8)
    add_library(model3-video STATIC Model3Video.cpp)
    target_compile_features(model3-video PUBLIC cxx_std_17)
    target_include_directories(model3-video PUBLIC "${emulator}/esp32" "${emulator}/esp32/FpgaCores")
    target_link_libraries(model3-video PUBLIC model3-machine)

    set(sdl "${emulator}/windows/SDL2-2.0.20")
    add_executable(model3-laptop Model3Window.cpp "${emulator}/external/lodepng/lodepng.cpp")
    target_include_directories(model3-laptop PRIVATE "${sdl}/include" "${emulator}/external/lodepng")
    target_link_libraries(model3-laptop PRIVATE model3-video "${sdl}/lib/x64/SDL2.lib" "${sdl}/lib/x64/SDL2main.lib")
    add_custom_command(TARGET model3-laptop POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${sdl}/lib/x64/SDL2.dll" "$<TARGET_FILE_DIR:model3-laptop>")

    foreach(core IN ITEMS m3dg m3ba)
        add_library(${core} MODULE AqplusPlugin.cpp)
        target_include_directories(${core} PRIVATE "${emulator}/fpga_cores")
        target_link_libraries(${core} PRIVATE model3-video)
    endforeach()
    target_compile_definitions(m3ba PRIVATE MODEL3_USE_LOCAL_ROM)
endif()
