# Options for our own sources. Third-party code keeps its own warning level.

# Never enable fast-math: the safety guards rely on std::isfinite.
if(MSVC)
    add_compile_options(/utf-8 /MP)
endif()

if(SILVERLAND_SANITIZER STREQUAL "address" AND MSVC)
    add_compile_options(/fsanitize=address)
    # Without debug information the reports name no function and no line.
    set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT Embedded)
    add_link_options(/INCREMENTAL:NO)
elseif(SILVERLAND_SANITIZER)
    if(MSVC)
        message(FATAL_ERROR "MSVC only supports SILVERLAND_SANITIZER=address")
    endif()
    add_compile_options(-fsanitize=${SILVERLAND_SANITIZER} -fno-omit-frame-pointer)
    add_link_options(-fsanitize=${SILVERLAND_SANITIZER})
    if(SILVERLAND_SANITIZER MATCHES "undefined")
        add_compile_options(-fno-sanitize-recover=all)
    endif()
endif()

# Strict warnings, all of them errors, plus the MSVC static analyser.
#
# Applied to the listed files and not to the target: JUCE compiles its modules as part of the
# plugin target, and they are not ours to fix.
function(silverland_strict_sources)
    if(MSVC)
        set(options /W4 /WX /permissive- /analyze /analyze:external- /external:anglebrackets
                    /external:W0)
    else()
        set(options -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wdouble-promotion -Werror)
    endif()
    set_property(SOURCE ${ARGN} APPEND PROPERTY COMPILE_OPTIONS ${options})
endfunction()
