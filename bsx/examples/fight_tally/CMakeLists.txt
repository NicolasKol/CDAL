# Builds Fight Tally on its own from an unzipped CDAL SDK, the way a mod author outside CDAL would.
# The SDK has this folder at bsx/examples/fight_tally, so from there no path is needed:
#   cmake -S . -B build -A x64
#   cmake --build build --config Release
# From a copy elsewhere, name the SDK folder: cmake -S . -B build -A x64 -DCDAL_SDK=C:/CDAL-SDK-0.7.0
cmake_minimum_required(VERSION 3.20)
project(fight_tally C)

set(CDAL_SDK "${CMAKE_CURRENT_SOURCE_DIR}/../../.." CACHE PATH
    "Unzipped CDAL SDK folder (it has include/cdal, bsx/include/bsx and lib/cdal.lib)")
if(NOT EXISTS "${CDAL_SDK}/include/cdal/cdal.h" OR NOT EXISTS "${CDAL_SDK}/bsx/include/bsx/bsx.h")
    message(FATAL_ERROR "CDAL_SDK=${CDAL_SDK} is not an unzipped CDAL SDK: pass -DCDAL_SDK=<folder>")
endif()

add_library(fight_tally MODULE fight_tally.c)
target_include_directories(fight_tally PRIVATE "${CDAL_SDK}/include" "${CDAL_SDK}/bsx/include")
set_target_properties(fight_tally PROPERTIES PREFIX "" C_VISIBILITY_PRESET hidden)
if(MSVC)
    target_compile_options(fight_tally PRIVATE /W4 /utf-8)
else()
    target_compile_options(fight_tally PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(WIN32)
    # cdal.dll's import library: the plugin calls cdal_build_name(). Players install cdal.dll
    # once with CDAL; don't ship it with the plugin.
    if(NOT EXISTS "${CDAL_SDK}/lib/cdal.lib")
        message(FATAL_ERROR "${CDAL_SDK}/lib/cdal.lib is missing: use the SDK zip, not a source checkout")
    endif()
    target_link_libraries(fight_tally PRIVATE "${CDAL_SDK}/lib/cdal.lib")
endif()
