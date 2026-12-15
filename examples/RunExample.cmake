# Runs PROGRAM with SCRIPT and fails unless it succeeds and prints exactly the
# text of the file EXPECTED. A program that ends with 77 could not do its
# job here, for want of something optional, and the test counts as skipped.
execute_process(COMMAND ${PROGRAM} ${SCRIPT} OUTPUT_VARIABLE output RESULT_VARIABLE result)
if(result EQUAL 77)
    message("Skipped: ${output}")
    cmake_language(EXIT 77)
endif()
if(NOT result EQUAL 0)
    message(FATAL_ERROR "${PROGRAM} ended with ${result}:\n${output}")
endif()
file(READ ${EXPECTED} expected)
if(NOT output STREQUAL expected)
    message(FATAL_ERROR "${PROGRAM} printed\n${output}\ninstead of\n${expected}")
endif()
