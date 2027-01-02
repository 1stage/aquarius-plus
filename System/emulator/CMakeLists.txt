cmake_minimum_required(VERSION 3.15)

project(aqplus-emu
    VERSION 1.2
    DESCRIPTION "Emulator for the Aquarius+ system"
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (APPLE)
    set(CMAKE_OSX_ARCHITECTURES "x86_64;arm64" CACHE STRING "" FORCE)
endif()

add_executable(${CMAKE_PROJECT_NAME})

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE SYSTEM
    esp32/mocks
)

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    .
    lib
    fpga_cores

    esp32
    esp32/FpgaCores
    esp32/HID
    esp32/VFS
    esp32/USB

    external/cjson
    external/imgui
    external/libz80
    external/lodepng
    external/tinyfiledialogs

    external/xz
)

target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    Audio.cpp
    Config.cpp
    main.cpp
    MemoryEditor.cpp
    UI.cpp
    Version.cpp
    Midi.cpp
    
    lib/Common.cpp
    
    fpga_cores/EmuState.cpp
    fpga_cores/CorePlugin.cpp
    fpga_cores/Z80Core.cpp
    fpga_cores/AssemblyListing.cpp
    fpga_cores/AY8910.cpp
    fpga_cores/SN76489.cpp

    fpga_cores/aqplus/AqpEmuState.cpp
    fpga_cores/aqplus/AqpVideo.cpp

    fpga_cores/aqms/AqmsEmuState.cpp
    fpga_cores/aqms/VDP.cpp

    fpga_cores/aq32/Aq32EmuState.cpp
    fpga_cores/aq32/Aq32Video.cpp
    fpga_cores/aq32/Aq32FmSynth.cpp
    fpga_cores/aq32/Aq32Pcm.cpp
    fpga_cores/aq32/cpu/riscv.cpp
    fpga_cores/aq32/cpu/riscv_util.cpp

    fpga_cores/aqua-8/Aqua8EmuState.cpp

    esp32/main.cpp
    esp32/FPGA.cpp
    esp32/Keyboard.cpp
    esp32/UartProtocol.cpp
    esp32/MidiData.cpp
    esp32/xz.c
    esp32/VFS/VFS.cpp
    esp32/VFS/EspVFS.cpp
    esp32/VFS/HttpVFS.cpp
    esp32/VFS/SDCardVFS.cpp
    esp32/VFS/TcpVFS.cpp
    esp32/FpgaCores/AquariusPlus/CoreAquariusPlus.cpp
    esp32/FpgaCores/Aquarius32/CoreAquarius32.cpp
    esp32/FpgaCores/FpgaCore.cpp
    esp32/FpgaCores/KbHcEmu.cpp
    esp32/DisplayOverlay/DisplayOverlay.cpp
    esp32/DisplayOverlay/Menu.cpp
    esp32/DisplayOverlay/Menus.cpp
    esp32/mocks/FreeRtosMock.cpp
    esp32/mocks/nvs_flash.cpp
    esp32/mocks/esp_ota_ops.cpp
    esp32/USB/USBHost.cpp

    external/cjson/cJSON.c
    external/imgui/imgui_demo.cpp
    external/imgui/imgui_draw.cpp
    external/imgui/imgui_impl_sdl2.cpp
    external/imgui/imgui_impl_sdlrenderer2.cpp
    external/imgui/imgui_tables.cpp
    external/imgui/imgui_widgets.cpp
    external/imgui/imgui.cpp
    external/libz80/z80.c
    external/lodepng/lodepng.cpp
    external/tinyfiledialogs/tinyfiledialogs.cpp
)

target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE EMULATOR)

option(AQPLUS_MARK_TEST_BUILD "Mark the emulator window as a test build" OFF)
if (AQPLUS_MARK_TEST_BUILD)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE AQPLUS_MARK_TEST_BUILD)
endif()

set(AQPLUS_TEST_GUEST_VERSION "" CACHE STRING "Guest version override for a local test build")
if (NOT AQPLUS_TEST_GUEST_VERSION STREQUAL "")
    if (NOT AQPLUS_MARK_TEST_BUILD OR NOT AQPLUS_TEST_GUEST_VERSION MATCHES "^V[0-9]+\\.[0-9]+$")
        message(FATAL_ERROR "AQPLUS_TEST_GUEST_VERSION requires a test build and a numeric version such as V1.8")
    endif()
    set_property(SOURCE Version.cpp APPEND PROPERTY COMPILE_DEFINITIONS
        AQPLUS_TEST_GUEST_VERSION="${AQPLUS_TEST_GUEST_VERSION}")
endif()

if (LINUX)
    find_package(PkgConfig)
    target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE -Wall -Wextra -Wpedantic -Wno-psabi -Wno-unused-parameter)

    # Add SDL includes/library/options
    find_package(SDL2 REQUIRED)
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE ${SDL2_LIBRARIES})
    target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${SDL2_INCLUDE_DIRS})
    target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE ${SDL2_CFLAGS_OTHER})

    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE asound)
endif()

if (APPLE)
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE
        fpga_cores/worker/PackageApprovalMac.cpp
        ${CMAKE_SOURCE_DIR}/macos/AquariusPlusEmu.app/Contents/Frameworks/SDL2.framework
    )
    find_library(AQPLUS_SECURITY_FRAMEWORK Security REQUIRED)
    find_library(AQPLUS_COREFOUNDATION_FRAMEWORK CoreFoundation REQUIRED)
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE
        "${AQPLUS_SECURITY_FRAMEWORK}"
        "${AQPLUS_COREFOUNDATION_FRAMEWORK}"
    )
    target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE -F${CMAKE_SOURCE_DIR}/macos/AquariusPlusEmu.app/Contents/Frameworks)
    target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${CMAKE_SOURCE_DIR}/macos/AquariusPlusEmu.app/Contents/Frameworks/SDL2.framework/Headers)
    target_link_options(${CMAKE_PROJECT_NAME} PRIVATE -F${CMAKE_CURRENT_SOURCE_DIR}/macos/AquariusPlusEmu.app/Contents/Frameworks -framework SDL2 -Wl,-rpath,@executable_path/../Frameworks/)

    add_custom_command(
        TARGET ${CMAKE_PROJECT_NAME} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "${CMAKE_BINARY_DIR}/AquariusPlusEmu.app"
        COMMAND cp -RP "${CMAKE_CURRENT_SOURCE_DIR}/macos/AquariusPlusEmu.app" "${CMAKE_BINARY_DIR}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/AquariusPlusEmu.app/Contents/MacOS"
        COMMAND "${CMAKE_COMMAND}" -E copy "$<TARGET_FILE:${CMAKE_PROJECT_NAME}>" "${CMAKE_BINARY_DIR}/AquariusPlusEmu.app/Contents/MacOS/aquarius_emu"
        VERBATIM
    )

    option(AQPLUS_BUILD_ATARI2600_PLUGIN "Build the local macOS Atari 2600 developer module" OFF)
    if (AQPLUS_BUILD_ATARI2600_PLUGIN)
        add_subdirectory(examples/atari2600-pilot EXCLUDE_FROM_ALL)
        add_dependencies(${CMAKE_PROJECT_NAME} a26d)

        set(atari_sd "${CMAKE_CURRENT_BINARY_DIR}/atari2600-sd")
        file(MAKE_DIRECTORY "${atari_sd}/roms" "${atari_sd}/cores/2600")
        # The emulator dispatches by filename. This marker is only for the local test SD.
        file(GENERATE OUTPUT "${atari_sd}/cores/2600/2600.core" CONTENT "Atari 2600 macOS emulator marker\n")
        file(GENERATE OUTPUT "${atari_sd}/cores/2600/2600.coreinfo" CONTENT "Atari 2600\n")
    endif()
endif()

if (MSVC)
    target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE /W3)
    target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
        windows
        windows/SDL2-2.0.20/include
    )
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE windows/Resource.rc)
    target_link_options(${CMAKE_PROJECT_NAME} PRIVATE /SUBSYSTEM:WINDOWS)
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE ${CMAKE_SOURCE_DIR}/windows/SDL2-2.0.20/lib/x64/SDL2.lib)
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE ${CMAKE_SOURCE_DIR}/windows/SDL2-2.0.20/lib/x64/SDL2main.lib)
endif()

if (WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8)
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE
        fpga_cores/worker/Client.cpp
        fpga_cores/worker/PackageApproval.cpp
        fpga_cores/worker/Sandbox.cpp
    )
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE bcrypt crypt32 advapi32 ole32 userenv)

    add_executable(aqplus-core-worker fpga_cores/worker/Main.cpp)
    target_link_libraries(aqplus-core-worker PRIVATE advapi32)
    add_dependencies(${CMAKE_PROJECT_NAME} aqplus-core-worker)
endif()

if (APPLE OR (WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8))
    set(AQPLUS_PLUGIN_APPROVAL_KEY "" CACHE FILEPATH "DER SubjectPublicKeyInfo for approved core packages")
    if (AQPLUS_PLUGIN_APPROVAL_KEY)
        file(SIZE "${AQPLUS_PLUGIN_APPROVAL_KEY}" keySize)
        if (keySize EQUAL 0 OR keySize GREATER 8192)
            message(FATAL_ERROR "The plugin approval public key must be a nonempty DER file of at most 8192 bytes")
        endif()
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${AQPLUS_PLUGIN_APPROVAL_KEY}")
        file(READ "${AQPLUS_PLUGIN_APPROVAL_KEY}" keyHex HEX)
        string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1, " keyBytes "${keyHex}")
        file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/CoreApprovalKey.inc" CONTENT "${keyBytes}\n")
        target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
        target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE AQPLUS_HAS_PLUGIN_APPROVAL_KEY)
    endif()
endif()

option(AQPLUS_BUILD_AQMS_PLUGIN "Build the Windows AQMS example plugin" OFF)
if (MSVC AND AQPLUS_BUILD_AQMS_PLUGIN)
    add_library(aqms-plugin MODULE
        fpga_cores/EmuState.cpp
        fpga_cores/aqms/AqmsEmuState.cpp
        fpga_cores/aqms/VDP.cpp
        fpga_cores/Z80Core.cpp
        fpga_cores/AssemblyListing.cpp
        fpga_cores/SN76489.cpp
        external/cjson/cJSON.c
        external/imgui/imgui.cpp
        external/imgui/imgui_draw.cpp
        external/imgui/imgui_tables.cpp
        external/imgui/imgui_widgets.cpp
        external/libz80/z80.c
        external/tinyfiledialogs/tinyfiledialogs.cpp
    )
    set_target_properties(aqms-plugin PROPERTIES OUTPUT_NAME aqpd)
    target_compile_definitions(aqms-plugin PRIVATE EMULATOR AQPLUS_AQMS_PLUGIN)
    target_include_directories(aqms-plugin PRIVATE
        $<TARGET_PROPERTY:aqplus-emu,INCLUDE_DIRECTORIES>
    )
endif()
