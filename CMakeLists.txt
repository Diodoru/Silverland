cmake_minimum_required(VERSION 3.28)

project(Silverland VERSION 0.7.0 LANGUAGES C CXX)

option(SILVERLAND_BUILD_PLUGIN "Build the JUCE plugin and its tests" ON)
option(SILVERLAND_BUILD_ART "Build the tool that renders the pictures of the interface" OFF)
set(SILVERLAND_SANITIZER "" CACHE STRING
    "Sanitizer to build with: empty, address, undefined, thread or realtime")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

# Static runtime: the plugin must load on a machine without the Visual C++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(cmake/CompilerOptions.cmake)
include(cmake/Dependencies.cmake)

enable_testing()

add_subdirectory(dsp)
add_subdirectory(lab)

if(SILVERLAND_BUILD_PLUGIN)
    add_subdirectory(plugin)
endif()
if(SILVERLAND_BUILD_ART)
    add_subdirectory(art)
endif()
