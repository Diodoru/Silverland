set(sources
    src/Amplifier.cpp
    src/Cabinet.cpp
    src/Chorus.cpp
    src/Compressor.cpp
    src/CurveTable.cpp
    src/DelayLine.cpp
    src/FaultGuard.cpp
    src/Fuzz.cpp
    src/ImpulseResponse.cpp
    src/NoiseGate.cpp
    src/Overdrive.cpp
    src/Oversampler.cpp
    src/Panel.cpp
    src/PedalBoard.cpp
    src/PitchDetector.cpp
    src/PowerStage.cpp
    src/Presets.cpp
    src/SmoothedGain.cpp
    src/SpringTank.cpp
    src/StudioReverb.cpp
    src/TapeEcho.cpp
    src/TriodeStage.cpp
    src/Tubes.cpp)

add_library(silverland_dsp STATIC
    ${sources}
    include/silverland/dsp/Amplifier.h
    include/silverland/dsp/Cabinet.h
    include/silverland/dsp/Chorus.h
    include/silverland/dsp/Compressor.h
    include/silverland/dsp/CurveTable.h
    include/silverland/dsp/DelayLine.h
    include/silverland/dsp/FaultGuard.h
    include/silverland/dsp/Fuzz.h
    include/silverland/dsp/ImpulseResponse.h
    include/silverland/dsp/NoiseGate.h
    include/silverland/dsp/Overdrive.h
    include/silverland/dsp/Oversampler.h
    include/silverland/dsp/Panel.h
    include/silverland/dsp/Parameters.h
    include/silverland/dsp/PassiveNetwork.h
    include/silverland/dsp/PedalBoard.h
    include/silverland/dsp/PitchDetector.h
    include/silverland/dsp/PowerStage.h
    include/silverland/dsp/Presets.h
    include/silverland/dsp/Realtime.h
    include/silverland/dsp/RootFinding.h
    include/silverland/dsp/SmoothedGain.h
    include/silverland/dsp/SoundCard.h
    include/silverland/dsp/SpringTank.h
    include/silverland/dsp/StudioReverb.h
    include/silverland/dsp/TapeEcho.h
    include/silverland/dsp/TriodeStage.h
    include/silverland/dsp/Tubes.h)
target_include_directories(silverland_dsp PUBLIC include)
silverland_strict_sources(${sources})

set(test_sources
    tests/AmplifierTests.cpp
    tests/CabinetTests.cpp
    tests/FaultGuardTests.cpp
    tests/ImpulseResponseTests.cpp
    tests/NoiseGateTests.cpp
    tests/OversamplerTests.cpp
    tests/PanelTests.cpp
    tests/PresetsTests.cpp
    tests/ParametersTests.cpp
    tests/PassiveNetworkTests.cpp
    tests/PedalBoardTests.cpp
    tests/PitchDetectorTests.cpp
    tests/PowerStageTests.cpp
    tests/SmoothedGainTests.cpp
    tests/SpringTankTests.cpp
    tests/StudioReverbTests.cpp
    tests/TapeEchoTests.cpp
    tests/TubesTests.cpp)

add_executable(silverland_dsp_tests ${test_sources})
target_link_libraries(silverland_dsp_tests PRIVATE silverland_dsp Catch2::Catch2WithMain)
silverland_strict_sources(${test_sources})

include(Catch)
catch_discover_tests(silverland_dsp_tests TEST_PREFIX "dsp: " DISCOVERY_MODE PRE_TEST)
