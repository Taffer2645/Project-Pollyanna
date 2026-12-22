cmake_minimum_required(VERSION 3.22)
project(ProjectPollyanna C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Windows (Visual C++): the C library is built into the exe too, so it runs
# on a PC without Microsoft's Visual C++ Redistributable. Set before the
# libraries below, which must all use the same one.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# SDL3, built from source and linked statically so the port is one exe.
# Android loads it as libSDL3.so beside the game's libmain.so (android/).
include(FetchContent)
if(ANDROID)
    set(SDL_SHARED ON CACHE BOOL "" FORCE)
    set(SDL_STATIC OFF CACHE BOOL "" FORCE)
else()
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
endif()
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-3.4.16
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(SDL3)

# Lua 5.4 (MIT licence) for mod scripts (src/mods/script_lua.c). The
# repository has no CMake build, so only its sources are fetched and the
# library is built here, without the stand-alone interpreter and without
# the io, os, package and debug libraries mods are not given.
FetchContent_Declare(lua
    GIT_REPOSITORY https://github.com/lua/lua.git
    GIT_TAG v5.4.7
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR no-cmake)
FetchContent_MakeAvailable(lua)
set(LUA_NAMES lapi lauxlib lbaselib lcode lcorolib lctype ldebug ldo ldump lfunc lgc llex lmathlib
    lmem lobject lopcodes lparser lstate lstring lstrlib ltable ltablib ltm lundump lutf8lib lvm lzio)
list(TRANSFORM LUA_NAMES PREPEND ${lua_SOURCE_DIR}/)
list(TRANSFORM LUA_NAMES APPEND .c)
add_library(lua_core STATIC ${LUA_NAMES})
target_include_directories(lua_core PUBLIC ${lua_SOURCE_DIR})
if(NOT MSVC)
    target_compile_options(lua_core PRIVATE -w)
endif()

# Music files in mods (src/audio/music_files.c): dr_wav and dr_mp3
# (David Reid, public domain / MIT-0) and stb_vorbis (Sean Barrett,
# public domain / MIT). Single-file libraries: only their sources are
# fetched, and built here into one library with their warnings off.
FetchContent_Declare(dr_libs
    GIT_REPOSITORY https://github.com/mackron/dr_libs.git
    GIT_TAG dfe8377631000664666519fdb83da193fd8037f4
    SOURCE_SUBDIR no-cmake)
FetchContent_Declare(stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG 2c980bb59875b0d32144a71867fbdebb2f77cd20
    SOURCE_SUBDIR no-cmake)
FetchContent_MakeAvailable(dr_libs stb)
set(M1_DECODERS_C ${CMAKE_BINARY_DIR}/gen/audio_decoders.c)
file(WRITE ${M1_DECODERS_C}
    "#define DR_WAV_IMPLEMENTATION\n#include \"dr_wav.h\"\n"
    "#define DR_MP3_IMPLEMENTATION\n#include \"dr_mp3.h\"\n"
    "#include \"stb_vorbis.c\"\n")
add_library(audio_decoders STATIC ${M1_DECODERS_C})
target_include_directories(audio_decoders PUBLIC ${dr_libs_SOURCE_DIR} ${stb_SOURCE_DIR})
if(NOT MSVC)
    target_compile_options(audio_decoders PRIVATE -w)
endif()

file(GLOB_RECURSE PORT_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.c)

# Personal builds: a MOTHER Restored v2.0 patch (pancakes, with Tomato's
# MOTHER 1+2 fan translation) put in assets/mods (not in the repository) is
# built into the exe, so no patch file is needed beside it. It is applied
# to the player's ROM at startup. Off for the public builds (CI): players
# add the patch to their mods folder themselves.
option(M1_BUILTIN_RESTORED "Build the MOTHER Restored patch into the program" ON)
set(M1_PATCHES "")
if(M1_BUILTIN_RESTORED)
    file(GLOB M1_PATCHES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/assets/mods/*.bps)
endif()
set(M1_EMBED ${CMAKE_BINARY_DIR}/gen/embedded_patches.c)
add_custom_command(OUTPUT ${M1_EMBED}
    COMMAND ${CMAKE_COMMAND} "-DOUT=${M1_EMBED}" "-DPATCHES=${M1_PATCHES}"
            -P ${CMAKE_SOURCE_DIR}/tools/mods/embed_patches.cmake
    DEPENDS ${M1_PATCHES} ${CMAKE_SOURCE_DIR}/tools/mods/embed_patches.cmake
    VERBATIM)
# The program icon (assets/icon: the Earth from MOTHER's 1989 box art,
# public domain, Wikimedia Commons "MOTHER_1989_Boxart_(Nintendo).png"):
# the window's from the PNG built in, the Windows exe's from the .ico.
set(M1_ICON_C ${CMAKE_BINARY_DIR}/gen/icon_png.c)
add_custom_command(OUTPUT ${M1_ICON_C}
    COMMAND ${CMAKE_COMMAND} "-DIN=${CMAKE_SOURCE_DIR}/assets/icon/pollyanna.png" "-DOUT=${M1_ICON_C}"
            -DNAME=g_icon_png -P ${CMAKE_SOURCE_DIR}/tools/embed_file.cmake
    DEPENDS ${CMAKE_SOURCE_DIR}/assets/icon/pollyanna.png ${CMAKE_SOURCE_DIR}/tools/embed_file.cmake
    VERBATIM)
list(APPEND M1_EMBED ${M1_ICON_C})
if(WIN32)
    set(M1_ICON_RC ${CMAKE_BINARY_DIR}/gen/icon.rc)
    file(WRITE ${M1_ICON_RC} "IDI_ICON1 ICON \"${CMAKE_SOURCE_DIR}/assets/icon/pollyanna.ico\"\n")
    list(APPEND M1_EMBED ${M1_ICON_RC})
endif()
if(ANDROID)
    # SDLActivity loads libmain.so and calls its SDL_main.
    add_library(ProjectPollyanna SHARED ${PORT_SOURCES} ${M1_EMBED})
    set_target_properties(ProjectPollyanna PROPERTIES OUTPUT_NAME main)
    target_link_libraries(ProjectPollyanna PRIVATE SDL3::SDL3-shared lua_core audio_decoders m)
else()
    add_executable(ProjectPollyanna ${PORT_SOURCES} ${M1_EMBED})
    target_link_libraries(ProjectPollyanna PRIVATE SDL3::SDL3-static lua_core audio_decoders)
    if(NOT WIN32)
        target_link_libraries(ProjectPollyanna PRIVATE m)
    endif()
endif()
target_include_directories(ProjectPollyanna PRIVATE ${CMAKE_SOURCE_DIR}/src)
set_target_properties(ProjectPollyanna PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
    RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CMAKE_BINARY_DIR}/bin
    RUNTIME_OUTPUT_DIRECTORY_DEBUG ${CMAKE_BINARY_DIR}/bin)
if(MSVC)
    target_compile_options(ProjectPollyanna PRIVATE /W3 /utf-8)
    target_compile_definitions(ProjectPollyanna PRIVATE _CRT_SECURE_NO_WARNINGS)
    # Release builds are windowed apps; debug keeps the console for logs.
    set_target_properties(ProjectPollyanna PROPERTIES WIN32_EXECUTABLE $<CONFIG:Release>)
else()
    target_compile_options(ProjectPollyanna PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
