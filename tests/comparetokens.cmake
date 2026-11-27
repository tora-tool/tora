# Run DUMP on INPUT, write the tokens to ACTUAL and fail unless they equal EXPECTED.
execute_process(COMMAND ${DUMP} INPUT_FILE ${INPUT} OUTPUT_FILE ${ACTUAL} RESULT_VARIABLE _result)
if(NOT _result EQUAL 0)
  message(FATAL_ERROR "${DUMP} failed on ${INPUT}: ${_result}")
endif()
execute_process(COMMAND ${CMAKE_COMMAND} -E compare_files ${ACTUAL} ${EXPECTED} RESULT_VARIABLE _result)
if(NOT _result EQUAL 0)
  message(FATAL_ERROR "Tokens differ. Compare ${ACTUAL} with ${EXPECTED}")
endif()
