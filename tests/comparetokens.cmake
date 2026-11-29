# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
# Run DUMP on INPUT, write its output to ACTUAL and fail unless it equals EXPECTED.
execute_process(COMMAND ${DUMP} INPUT_FILE ${INPUT} OUTPUT_FILE ${ACTUAL} RESULT_VARIABLE _result)
if(NOT _result EQUAL 0)
  message(FATAL_ERROR "${DUMP} failed on ${INPUT}: ${_result}")
endif()
execute_process(COMMAND ${CMAKE_COMMAND} -E compare_files ${ACTUAL} ${EXPECTED} RESULT_VARIABLE _result)
if(NOT _result EQUAL 0)
  message(FATAL_ERROR "Output differs. Compare ${ACTUAL} with ${EXPECTED}")
endif()
