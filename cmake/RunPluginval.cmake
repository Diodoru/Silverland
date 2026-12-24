# Runs pluginval as a test: cmake -DPLUGINVAL=... -DPLUGIN=... -DLOG=... -P RunPluginval.cmake
#
# pluginval 1.0.4 can crash on Windows after printing its verdict (Tracktion/pluginval#177), so its
# exit code proves nothing in either direction: the verdict is read from its output.
execute_process(
    COMMAND "${PLUGINVAL}" --strictness-level 10 --validate-in-process --validate "${PLUGIN}"
    OUTPUT_VARIABLE output
    ERROR_VARIABLE output
    RESULT_VARIABLE result
    TIMEOUT 240)
file(WRITE "${LOG}" "${output}")

if(NOT output MATCHES "(^|\n)SUCCESS" OR output MATCHES "(\\*\\*\\* FAILED|!!! Test)")
    message(FATAL_ERROR "pluginval did not succeed (result: ${result}), see ${LOG}\n${output}")
endif()
if(NOT result EQUAL 0)
    message(WARNING "pluginval reported SUCCESS, then exited with: ${result}")
endif()
