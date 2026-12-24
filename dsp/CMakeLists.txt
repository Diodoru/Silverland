set(sources
    src/FaultGuard.cpp
    src/ImpulseResponse.cpp
    src/SmoothedGain.cpp)

add_library(silverland_dsp STATIC
    ${sources}
    include/silverland/dsp/FaultGuard.h
    include/silverland/dsp/ImpulseResponse.h
    include/silverland/dsp/Parameters.h
    include/silverland/dsp/Realtime.h
    include/silverland/dsp/SmoothedGain.h)
target_include_directories(silverland_dsp PUBLIC include)
silverland_strict_sources(${sources})

set(test_sources
    tests/FaultGuardTests.cpp
    tests/ImpulseResponseTests.cpp
    tests/ParametersTests.cpp
    tests/SmoothedGainTests.cpp)

add_executable(silverland_dsp_tests ${test_sources})
target_link_libraries(silverland_dsp_tests PRIVATE silverland_dsp Catch2::Catch2WithMain)
silverland_strict_sources(${test_sources})

include(Catch)
catch_discover_tests(silverland_dsp_tests TEST_PREFIX "dsp: " DISCOVERY_MODE PRE_TEST)
