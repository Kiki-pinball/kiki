add_library(kiki_core STATIC registry.cpp session.cpp)
target_link_libraries(kiki_core PRIVATE kiki_contract)
add_library(kiki_runtime SHARED identity.cpp)
target_link_libraries(kiki_runtime PRIVATE kiki_contract
  "$<LINK_LIBRARY:WHOLE_ARCHIVE,kiki_core>" kiki_engines)
target_compile_definitions(kiki_core PRIVATE KIKI_LIBRARY="${library}" KIKI_IDENTITY="${build_id}")
set_target_properties(kiki_runtime PROPERTIES PREFIX "" OUTPUT_NAME "${library}"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}" LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
  ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  file(GENERATE OUTPUT "${generated}/public-exports.map"
    CONTENT "{ global: kiki_host_*; local: *; };\n")
  target_link_options(kiki_runtime PRIVATE "-Wl,--version-script=${generated}/public-exports.map"
    "-Wl,-Map,${CMAKE_BINARY_DIR}/runtime.map")
  set_property(TARGET kiki_runtime APPEND PROPERTY LINK_DEPENDS "${generated}/public-exports.map")
elseif(APPLE)
  file(GENERATE OUTPUT "${generated}/public-exports.txt" CONTENT "_kiki_host_*\n")
  target_link_options(kiki_runtime PRIVATE "LINKER:-exported_symbols_list,${generated}/public-exports.txt"
    "LINKER:-map,${CMAKE_BINARY_DIR}/runtime.map")
  set_property(TARGET kiki_runtime APPEND PROPERTY LINK_DEPENDS "${generated}/public-exports.txt")
endif()
if(MINGW)
  target_link_options(kiki_runtime PRIVATE -static -static-libgcc -static-libstdc++
    -Wl,--no-insert-timestamp -Wl,--gc-sections "-Wl,-Map,${CMAKE_BINARY_DIR}/runtime.map")
endif()
if(BUILD_TESTING)
  add_executable(host_fixture ../tests/host_catalog/fixture.cpp session.cpp)
  target_link_libraries(host_fixture PRIVATE kiki_contract)
  add_test(NAME host_fixture COMMAND host_fixture)
endif()
if(BUILD_TESTING AND edition STREQUAL "public")
  # Synthetic compositions through the adapter hook, including a prepared adapter.
  add_test(NAME host_composition COMMAND "${Python3_EXECUTABLE}" -B "${runtime_root}/tests/composition.py"
    "${CMAKE_BINARY_DIR}/composition-tests" --cmake "${CMAKE_COMMAND}" --generator "${CMAKE_GENERATOR}"
    --make-program "${CMAKE_MAKE_PROGRAM}" --c-compiler "${CMAKE_C_COMPILER}"
    --cxx-compiler "${CMAKE_CXX_COMPILER}" --objdump "${CMAKE_OBJDUMP}" --nm "${CMAKE_NM}")
  set_tests_properties(host_composition PROPERTIES TIMEOUT 900)
endif()
if(BUILD_TESTING AND keys)
  add_executable(host_session ../tests/host_catalog/session.c)
  target_link_libraries(host_session PRIVATE kiki_runtime)
  target_include_directories(host_session PRIVATE "${generated}")
  set_target_properties(host_session PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
  add_test(NAME host_session COMMAND host_session "${CMAKE_BINARY_DIR}/missing/image")
endif()
