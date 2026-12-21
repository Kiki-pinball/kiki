add_executable(state_lifecycle "${root_spike2}/tests/runtime_state_lifecycle.c")
target_include_directories(state_lifecycle PRIVATE "${common}" "${common}/include" "${common}/tests" "${root_spike2}")
target_link_libraries(state_lifecycle PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,kiki_core>" kiki_engines)
add_test(NAME state_lifecycle COMMAND "${Python3_EXECUTABLE}" -B
  "${runtime_root}/tests/fresh_state.py" "$<TARGET_FILE:state_lifecycle>")
# The SPIKE 2 behavioural checks run in every composition that links this
# adapter, so a composition with additional adapters is held to the same
# results as the public one.
include("${root_spike2}/cmake/ReleaseChecks.cmake")
