# Runs pluginval as a test: cmake -DPLUGINVAL=... -DPLUGIN=... -DLOG=... -P RunPluginval.cmake
#
# pluginval 1.0.4 sometimes crashes on Windows after printing its verdict (Tracktion/pluginval#177),
# so its exit code cannot be trusted alone. But a crash of our own plugin while it unloads would look
# the same: a run that ends badly is tried again, and must end well once.
foreach(attempt 1 2)
    execute_process(
        COMMAND "${PLUGINVAL}" --strictness-level 10 --validate-in-process --validate "${PLUGIN}"
        OUTPUT_VARIABLE output
        ERROR_VARIABLE output
        RESULT_VARIABLE result
        TIMEOUT 50) # twice this stays under the time limit given to ctest
    file(WRITE "${LOG}" "${output}")

    if(NOT output MATCHES "(^|\n)SUCCESS" OR output MATCHES "(\\*\\*\\* FAILED|!!! Test)")
        message(FATAL_ERROR "pluginval did not succeed (result: ${result}), see ${LOG}\n${output}")
    endif()
    if(result EQUAL 0)
        return()
    endif()
    # Kept, so that a crash hidden by a good second run leaves a trace.
    file(COPY_FILE "${LOG}" "${LOG}.crash${attempt}")
endforeach()
message(FATAL_ERROR "pluginval reported SUCCESS but crashed twice (result: ${result}), see ${LOG}")
