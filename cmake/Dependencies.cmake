# Pinned by commit or tag, and checked by hash. Changing a version needs an ADR.
include(FetchContent)

# One download shared by every build tree.
set(SILVERLAND_DOWNLOADS "${CMAKE_SOURCE_DIR}/.deps")

FetchContent_Declare(Catch2
    URL https://github.com/catchorg/Catch2/archive/refs/tags/v3.16.1.tar.gz
    URL_HASH SHA256=d16bd1b8b2364918bd472cb216394acb93bde6784890df0d91bccfb3f28d777d
    DOWNLOAD_DIR "${SILVERLAND_DOWNLOADS}"
    DOWNLOAD_NAME catch2-3.16.1.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP ON
    SYSTEM)
FetchContent_MakeAvailable(Catch2)
list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")

if(SILVERLAND_BUILD_PLUGIN)
    # JUCE 9.0.7
    FetchContent_Declare(JUCE
        URL https://github.com/juce-framework/JUCE/archive/ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a.tar.gz
        URL_HASH SHA256=3c9aff1431b167a504db8d1723a535eb6a8179058505eaa619f6043a715a3235
        DOWNLOAD_DIR "${SILVERLAND_DOWNLOADS}"
        DOWNLOAD_NAME juce-9.0.7.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP ON
        SYSTEM)
    FetchContent_MakeAvailable(JUCE)

    # The plugin validator, only run and never shipped (GPL-3.0). Not 2.0: still in beta, and its
    # command line differs.
    if(WIN32 AND NOT SILVERLAND_SANITIZER)
        FetchContent_Declare(pluginval
            URL https://github.com/Tracktion/pluginval/releases/download/v1.0.4/pluginval_Windows.zip
            URL_HASH SHA256=c08e61ce3b96db41636f8ec7e76f4c7e2c13ebdac7fa1b5a1f52b4f32ec715ab
            DOWNLOAD_DIR "${SILVERLAND_DOWNLOADS}"
            DOWNLOAD_NAME pluginval-1.0.4.zip
            DOWNLOAD_EXTRACT_TIMESTAMP ON)
        FetchContent_MakeAvailable(pluginval)
    endif()
endif()
