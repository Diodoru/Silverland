# Renders and measures the amplifier from the command line. Never shipped.
set(sources Main.cpp WavFile.cpp)
add_executable(silverland_lab ${sources} WavFile.h)
target_link_libraries(silverland_lab PRIVATE silverland_dsp)
silverland_strict_sources(${sources})
