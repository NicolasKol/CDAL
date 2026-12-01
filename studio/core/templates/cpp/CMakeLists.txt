# {{NAME}}: a CDAL mod (an .asi that Ultimate ASI Loader loads into Crimson Desert).
# Build (Visual Studio 2022, x64):
#   cmake -S . -B build -A x64 -DCDAL_SDK="{{SDK}}"
#   cmake --build build --config Release
# Install: copy build/Release/{{TARGET}}.asi into the game's bin64 folder. Players install CDAL once
# from the CDAL releases page; never ship cdal.dll with the mod.
cmake_minimum_required(VERSION 3.20)
project({{TARGET}} CXX)

set(CDAL_SDK "{{SDK}}" CACHE PATH "Folder of the unzipped CDAL-SDK-<version>.zip")
if(NOT EXISTS "${CDAL_SDK}/include/cdal/cdal.hpp")
  message(FATAL_ERROR "CDAL_SDK (${CDAL_SDK}) has no include/cdal/cdal.hpp: unzip CDAL-SDK-<version>.zip and pass -DCDAL_SDK=<folder>")
endif()

add_library({{TARGET}} SHARED src/main.cpp)
set_target_properties({{TARGET}} PROPERTIES SUFFIX ".asi" MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_compile_features({{TARGET}} PRIVATE cxx_std_17)
target_include_directories({{TARGET}} PRIVATE "${CDAL_SDK}/include")
# Lookups and hooks go through cdal.dll, so every mod shares one database and one hook chain.
target_compile_definitions({{TARGET}} PRIVATE CDAL_SHARED NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries({{TARGET}} PRIVATE "${CDAL_SDK}/lib/cdal.lib")
