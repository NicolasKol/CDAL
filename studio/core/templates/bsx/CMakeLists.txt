# {{NAME}}: a BSX plugin. BSX loads it from bin64/BSX/plugins and checks its CDAL IDs first.
# Build (Visual Studio 2022, x64):
#   cmake -S . -B build -A x64 -DCDAL_SDK="{{SDK}}"
#   cmake --build build --config Release
# Install: copy build/Release/{{TARGET}}.dll into the game's bin64/BSX/plugins folder.
cmake_minimum_required(VERSION 3.20)
project({{TARGET}} C)

set(CDAL_SDK "{{SDK}}" CACHE PATH "Folder of the unzipped CDAL-SDK-<version>.zip")
if(NOT EXISTS "${CDAL_SDK}/bsx/include/bsx/bsx.h")
  message(FATAL_ERROR "CDAL_SDK (${CDAL_SDK}) has no bsx/include/bsx/bsx.h: unzip CDAL-SDK-<version>.zip and pass -DCDAL_SDK=<folder>")
endif()

add_library({{TARGET}} SHARED src/plugin.c)
set_target_properties({{TARGET}} PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_include_directories({{TARGET}} PRIVATE "${CDAL_SDK}/include" "${CDAL_SDK}/bsx/include")
target_compile_definitions({{TARGET}} PRIVATE CDAL_SHARED)
target_link_libraries({{TARGET}} PRIVATE "${CDAL_SDK}/lib/cdal.lib")
