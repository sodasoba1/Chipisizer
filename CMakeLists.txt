# Chipisizer on a PC:  cmake -B build && cmake --build build
cmake_minimum_required(VERSION 3.16)
project(chipisizer C CXX)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# The Switch build uses the same list.
file(STRINGS sources.txt SOURCES)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS sources.txt)
list(TRANSFORM SOURCES PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/src/)

find_package(SDL2 REQUIRED)
find_package(Threads REQUIRED)
find_package(PkgConfig QUIET)
if(PKG_CONFIG_FOUND)
    pkg_check_modules(MORE_FORMATS QUIET IMPORTED_TARGET vorbisfile flac libmodplug)
endif()

# Code of others, with its own warnings
file(STRINGS third_party.txt THIRD_PARTY)
list(TRANSFORM THIRD_PARTY PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/src/)
add_library(third_party STATIC ${THIRD_PARTY})
target_compile_definitions(third_party PRIVATE VGM_YM2612_MAME BLARGG_LITTLE_ENDIAN=1)
if(NOT MSVC)
    target_compile_options(third_party PRIVATE -w -fno-strict-aliasing)
endif()

add_library(chipisizer_parts STATIC ${SOURCES})
target_include_directories(chipisizer_parts PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(chipisizer_parts PUBLIC cxx_std_17)
target_link_libraries(chipisizer_parts PUBLIC Threads::Threads third_party)
if(MINGW AND TARGET SDL2::SDL2-static) # one .exe without DLLs
    target_link_libraries(chipisizer_parts PUBLIC SDL2::SDL2-static)
elseif(TARGET SDL2::SDL2)
    target_link_libraries(chipisizer_parts PUBLIC SDL2::SDL2)
else()
    target_link_libraries(chipisizer_parts PUBLIC ${SDL2_LIBRARIES})
    target_include_directories(chipisizer_parts PUBLIC ${SDL2_INCLUDE_DIRS})
endif()
if(MORE_FORMATS_FOUND) # OGG, FLAC and tracker music
    target_compile_definitions(chipisizer_parts PUBLIC RECCA_MORE_FORMATS)
    target_compile_definitions(third_party PRIVATE RECCA_MORE_FORMATS)
    if(MINGW)
        target_compile_definitions(chipisizer_parts PUBLIC FLAC__NO_DLL MODPLUG_STATIC)
    endif()
    target_link_libraries(third_party PRIVATE PkgConfig::MORE_FORMATS)
    target_link_libraries(chipisizer_parts PUBLIC PkgConfig::MORE_FORMATS)
    if(MINGW) # static libraries need the ones below them, too
        target_link_directories(chipisizer_parts PUBLIC ${MORE_FORMATS_STATIC_LIBRARY_DIRS})
        target_link_libraries(chipisizer_parts PUBLIC ${MORE_FORMATS_STATIC_LIBRARIES})
    endif()
endif()
# SDL.h renames the word main on Windows; only desktop_main.cpp needs that.
target_compile_definitions(chipisizer_parts PRIVATE SDL_MAIN_HANDLED)
if(NOT MSVC)
    target_compile_options(chipisizer_parts PUBLIC -Wall -Wextra -Wpedantic -Werror)
endif()

add_executable(chipisizer src/app/desktop_main.cpp)
if(MINGW) # icon, version and UTF-8 file names; no console window
    target_sources(chipisizer PRIVATE windows/chipisizer.rc)
    set_target_properties(chipisizer PROPERTIES WIN32_EXECUTABLE ON)
    target_link_libraries(chipisizer PRIVATE mingw32 SDL2::SDL2main)
    target_link_options(chipisizer PRIVATE -static)
endif()
target_link_libraries(chipisizer PRIVATE chipisizer_parts)

enable_testing()
add_executable(chipisizer_tests tests/tests.cpp)
target_link_libraries(chipisizer_tests PRIVATE chipisizer_parts)
target_compile_definitions(chipisizer_tests PRIVATE SDL_MAIN_HANDLED)
if(MINGW)
    target_sources(chipisizer_tests PRIVATE windows/chipisizer.rc)
    target_link_options(chipisizer_tests PRIVATE -static)
endif()
add_test(NAME chipisizer_tests COMMAND chipisizer_tests)
