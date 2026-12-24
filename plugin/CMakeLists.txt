juce_add_plugin(Silverland
    PRODUCT_NAME "Silverland"
    COMPANY_NAME "Silverland"
    BUNDLE_ID "com.silverland.amp"
    # Saved in every REAPER project that uses the plugin: never change these two codes.
    PLUGIN_MANUFACTURER_CODE Slvr
    PLUGIN_CODE Slv1
    FORMATS VST3 Standalone
    VST3_CATEGORIES Fx Distortion
    COPY_PLUGIN_AFTER_BUILD FALSE)

set(sources
    src/AmpLookAndFeel.cpp
    src/CabinetSlot.cpp
    src/PluginEditor.cpp
    src/PluginProcessor.cpp)

target_sources(Silverland PRIVATE
    ${sources}
    src/AmpLookAndFeel.h
    src/CabinetSlot.h
    src/PluginEditor.h
    src/PluginProcessor.h)
target_include_directories(Silverland PUBLIC src)
silverland_strict_sources(${sources})

target_compile_definitions(Silverland PUBLIC
    # Only the standalone application opens the audio interface. The ASIO sources that come with
    # JUCE are under the GPLv3: fine for a personal build, to be reviewed before any distribution.
    JUCE_ASIO=1
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_WEB_BROWSER=0)

target_link_libraries(Silverland
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        silverland_dsp
        juce::juce_recommended_config_flags)

# The tests link the code of the plugin itself, JUCE modules included, so that JUCE is compiled
# once and the tests run what ships.
set(test_sources
    tests/AllocationProbe.cpp
    tests/CabinetSlotTests.cpp
    tests/PluginProcessorTests.cpp)

add_executable(silverland_plugin_tests ${test_sources} tests/AllocationProbe.h tests/TestSupport.h)
target_include_directories(silverland_plugin_tests SYSTEM PRIVATE
    $<TARGET_PROPERTY:Silverland,INCLUDE_DIRECTORIES>)
target_compile_definitions(silverland_plugin_tests PRIVATE
    $<TARGET_PROPERTY:Silverland,COMPILE_DEFINITIONS>)
target_link_libraries(silverland_plugin_tests PRIVATE Silverland Catch2::Catch2WithMain)
silverland_strict_sources(${test_sources})

catch_discover_tests(silverland_plugin_tests TEST_PREFIX "plugin: " DISCOVERY_MODE PRE_TEST)

# Release only: in a debug build the JUCE assertions stop the validator.
if(DEFINED pluginval_SOURCE_DIR)
    add_test(NAME "pluginval"
        CONFIGURATIONS Release
        COMMAND ${CMAKE_COMMAND}
            "-DPLUGINVAL=${pluginval_SOURCE_DIR}/pluginval.exe"
            "-DPLUGIN=$<GENEX_EVAL:$<TARGET_PROPERTY:Silverland_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>"
            "-DLOG=${CMAKE_BINARY_DIR}/pluginval.log"
            -P "${CMAKE_SOURCE_DIR}/cmake/RunPluginval.cmake")
endif()
