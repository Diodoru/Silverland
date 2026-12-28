# Renders the pictures of the interface with the graphics card. Windows only, and never part of the
# normal build: the pictures are committed in plugin/assets.
#   cmake --preset windows -DSILVERLAND_BUILD_ART=ON
#   cmake --build build/windows --config Release --target silverland_studio
#   build/windows/art/Release/silverland_studio.exe all plugin/assets
set(sources Studio.cpp)
add_executable(silverland_studio ${sources} Studio.hlsl)
set_source_files_properties(Studio.hlsl PROPERTIES HEADER_FILE_ONLY TRUE)
target_include_directories(silverland_studio PRIVATE ${CMAKE_SOURCE_DIR}/plugin/src)
target_compile_definitions(silverland_studio PRIVATE
    UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
    SHADER_FILE=L"${CMAKE_CURRENT_SOURCE_DIR}/Studio.hlsl")
target_link_libraries(silverland_studio PRIVATE d3d11 d3dcompiler dxgi windowscodecs gdi32 ole32)
silverland_strict_sources(${sources})
