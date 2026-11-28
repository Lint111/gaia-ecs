execute_process(
	COMMAND "${EXECUTABLE}" oversized-row
	RESULT_VARIABLE result
	OUTPUT_VARIABLE output
	ERROR_VARIABLE error)
if("${result}" STREQUAL "0" OR NOT error MATCHES "Archetype row does not fit in the largest Gaia chunk")
	message(FATAL_ERROR "Expected the chunk row limit diagnostic. Status ${result}.\n${output}${error}")
endif()
