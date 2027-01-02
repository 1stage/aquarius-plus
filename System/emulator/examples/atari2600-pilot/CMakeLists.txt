cmake_minimum_required(VERSION 3.21)
project(atari2600_pilot LANGUAGES C CXX)

set(CHIPS_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/chips" CACHE PATH "Root of the floooh/chips checkout")
if (NOT EXISTS "${CHIPS_SOURCE_DIR}/chips/m6502.h")
    message(FATAL_ERROR "Set CHIPS_SOURCE_DIR to the chips source directory used by the C64 pilot.")
endif()

add_executable(atari2600-probe CartProbe.c)
target_compile_features(atari2600-probe PRIVATE c_std_11)
target_include_directories(atari2600-probe PRIVATE "${CHIPS_SOURCE_DIR}")

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(cart "${CMAKE_CURRENT_BINARY_DIR}/Joystick Check.a26")
set(cart_header "${CMAKE_CURRENT_BINARY_DIR}/joystick_cart.h")
add_custom_command(
    OUTPUT "${cart_header}" "${cart}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/MakeJoystickCart.py" "${cart}" "${cart_header}"
    DEPENDS MakeJoystickCart.py
    VERBATIM
)

set(audio_cart "${CMAKE_CURRENT_BINARY_DIR}/TIA Audio Check.a26")
add_custom_command(
    OUTPUT "${audio_cart}"
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/MakeTiaAudioCheckCart.py" "${audio_cart}"
    DEPENDS MakeTiaAudioCheckCart.py MakeJoystickCart.py
    VERBATIM
)
add_custom_target(vcs-audio-check-cart ALL DEPENDS "${audio_cart}")

add_library(vcs-machine STATIC Vcs.c VcsAudio.c VcsSupercharger.c)
target_compile_features(vcs-machine PRIVATE c_std_11)
target_include_directories(vcs-machine PUBLIC "${CHIPS_SOURCE_DIR}")

add_executable(vcs-video-probe VideoProbe.c "${cart_header}")
target_include_directories(vcs-video-probe PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(vcs-video-probe PRIVATE vcs-machine)

add_executable(vcs-hardware-probe HardwareProbe.c)
target_compile_features(vcs-hardware-probe PRIVATE c_std_11)
target_link_libraries(vcs-hardware-probe PRIVATE vcs-machine)

if (APPLE OR (WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8))
    get_filename_component(repo "${CMAKE_CURRENT_SOURCE_DIR}/../../../.." ABSOLUTE)
    set(AQPLUS_SOURCE_DIR "${repo}" CACHE PATH "Aquarius+ source checkout")
    set(emulator "${AQPLUS_SOURCE_DIR}/System/emulator")
    set(ports_cart "${CMAKE_CURRENT_BINARY_DIR}/Joystick Ports Check.a26")
    set(ports_header "${CMAKE_CURRENT_BINARY_DIR}/joystick_ports_cart.h")
    add_custom_command(
        OUTPUT "${ports_header}" "${ports_cart}"
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/MakeJoystickPortsCheckCart.py" "${ports_cart}" "${ports_header}"
        DEPENDS MakeJoystickPortsCheckCart.py MakeJoystickCart.py joytest.png joytest-panels.png
        VERBATIM
    )
    add_library(vcs-video STATIC VcsVideo.cpp "${ports_header}")
    target_compile_features(vcs-video PUBLIC cxx_std_17)
    target_include_directories(vcs-video PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(vcs-video PUBLIC vcs-machine)

    if (WIN32)
        set(sdl "${emulator}/windows/SDL2-2.0.20")
        add_executable(atari2600-laptop AtariWindow.cpp "${emulator}/external/lodepng/lodepng.cpp")
        target_include_directories(atari2600-laptop PRIVATE "${sdl}/include" "${emulator}/external/lodepng")
        target_link_libraries(atari2600-laptop PRIVATE vcs-video "${sdl}/lib/x64/SDL2.lib" "${sdl}/lib/x64/SDL2main.lib")
        add_custom_command(TARGET atari2600-laptop POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${sdl}/lib/x64/SDL2.dll" "$<TARGET_FILE_DIR:atari2600-laptop>")
    endif()

    set(help_header "${CMAKE_CURRENT_BINARY_DIR}/atari_help_layout.h")
    add_custom_command(
        OUTPUT "${help_header}"
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/GenerateAtariHelp.py" cpp "${help_header}"
        DEPENDS GenerateAtariHelp.py
        VERBATIM
    )
    add_library(a26d MODULE AqplusPlugin.cpp CartPicker.cpp "${help_header}")
    set_target_properties(a26d PROPERTIES OUTPUT_NAME 2600)
    if (APPLE)
        set_target_properties(a26d PROPERTIES PREFIX "" SUFFIX ".dylib")
        set_target_properties(vcs-machine vcs-video PROPERTIES POSITION_INDEPENDENT_CODE ON)
    endif()
    target_include_directories(a26d PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${emulator}/fpga_cores" "${emulator}/esp32" "${emulator}/esp32/FpgaCores")
    target_link_libraries(a26d PRIVATE vcs-video)
endif()
