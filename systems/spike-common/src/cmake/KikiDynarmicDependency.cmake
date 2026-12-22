set(KIKI_DYNARMIC_SUBMODULES externals/fmt externals/mcl externals/robin-map externals/xbyak externals/zycore externals/zydis)
set(_kiki_dynarmic_target_arch "${CMAKE_SYSTEM_PROCESSOR}")
if(APPLE AND CMAKE_OSX_ARCHITECTURES)
  list(GET CMAKE_OSX_ARCHITECTURES 0 _kiki_dynarmic_target_arch)
endif()
set(_kiki_dynarmic_active_submodules ${KIKI_DYNARMIC_SUBMODULES})
if(_kiki_dynarmic_target_arch MATCHES "^(aarch64|arm64|ARM64)$")
  set(_kiki_dynarmic_active_submodules externals/fmt externals/mcl externals/robin-map externals/oaknut)
endif()
unset(_kiki_dynarmic_target_arch)
FetchContent_Declare(
  dynarmic
  GIT_REPOSITORY https://github.com/Kiki-pinball/dynarmic.git
  GIT_TAG ${KIKI_DYNARMIC_COMMIT}
  GIT_SUBMODULES ${_kiki_dynarmic_active_submodules}
  # Third-party headers must not trip Kiki's -Werror backend flags.
  SYSTEM)


set(DYNARMIC_TESTS OFF CACHE BOOL "" FORCE)
set(DYNARMIC_USE_BUNDLED_EXTERNALS ON CACHE BOOL "" FORCE)
set(DYNARMIC_WARNINGS_AS_ERRORS OFF CACHE BOOL "" FORCE)
set(DYNARMIC_USE_PRECOMPILED_HEADERS OFF CACHE BOOL "" FORCE)

# Several bundled externals still declare pre-3.5 CMake minimums, which
# CMake 4 rejects unless this compatibility floor is set for their scope.
set(KIKI_DYNARMIC_SAVED_POLICY_MINIMUM "${CMAKE_POLICY_VERSION_MINIMUM}")
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
set(KIKI_DYNARMIC_SAVED_SHARED "${BUILD_SHARED_LIBS}")
set(BUILD_SHARED_LIBS OFF)
# Dynarmic and its static externals are linked into the shared runtime. Set
# PIC before their targets are created, including fmt/mcl/decoder libraries.
set(KIKI_DYNARMIC_SAVED_PIC "${CMAKE_POSITION_INDEPENDENT_CODE}")
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
# Check supplied dependency trees before evaluating any of their CMake code.
set(verified_export FALSE)
if(FETCHCONTENT_SOURCE_DIR_DYNARMIC AND NOT EXISTS "${FETCHCONTENT_SOURCE_DIR_DYNARMIC}/.git")
  if(NOT KIKI_DYNARMIC_EXPECTED_LOCAL_COMMIT STREQUAL "b88658cd0888531ccad9a7cd5ea9835c332c3f69")
    message(FATAL_ERROR "No matching exported CPU source pin")
  endif()
  execute_process(COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_LIST_DIR}/verify_tree.py"
    "${FETCHCONTENT_SOURCE_DIR_DYNARMIC}" 18857ca2799f4cdee2e5ec787f70a6549d0b1a2ff1b3b6f68a1fae4dbbe90129
    COMMAND_ERROR_IS_FATAL ANY)
  set(KIKI_DYNARMIC_ACTUAL "${KIKI_DYNARMIC_EXPECTED_LOCAL_COMMIT}")
  set(verified_export TRUE)
endif()
function(verify_cpu_git dynarmic_SOURCE_DIR)
  # Validate the actual source selected by FetchContent, including cached checkouts.
  execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${dynarmic_SOURCE_DIR}" rev-parse HEAD
    OUTPUT_VARIABLE KIKI_DYNARMIC_ACTUAL OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE KIKI_DYNARMIC_RESULT)
  if(NOT KIKI_DYNARMIC_RESULT EQUAL 0 OR NOT KIKI_DYNARMIC_ACTUAL STREQUAL KIKI_DYNARMIC_EXPECTED_LOCAL_COMMIT)
    message(FATAL_ERROR "Dynarmic source mismatch. Expected ${KIKI_DYNARMIC_EXPECTED_LOCAL_COMMIT}, got ${KIKI_DYNARMIC_ACTUAL}")
  endif()
  if(KIKI_REQUIRE_FULL_RUNTIME)
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${dynarmic_SOURCE_DIR}"
        status --porcelain --ignore-submodules=none
      OUTPUT_VARIABLE dirty RESULT_VARIABLE status)
    if(NOT status EQUAL 0 OR dirty)
      message(FATAL_ERROR "Full builds require a clean Dynarmic checkout and submodules. ${dirty}")
    endif()
    # A missing submodule may leave git status clean. Require every gitlink.
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${dynarmic_SOURCE_DIR}"
        submodule status -- ${_kiki_dynarmic_active_submodules}
      OUTPUT_VARIABLE state COMMAND_ERROR_IS_FATAL ANY)
    foreach(module IN LISTS _kiki_dynarmic_active_submodules)
      if(NOT state MATCHES "(^|\n) [0-9a-f]+ ${module}([ \n]|$)")
        message(FATAL_ERROR "Dynarmic submodule ${module} missing or changed.")
      endif()
    endforeach()
  endif()
  set(KIKI_DYNARMIC_ACTUAL "${KIKI_DYNARMIC_ACTUAL}" PARENT_SCOPE)
endfunction()
if(FETCHCONTENT_SOURCE_DIR_DYNARMIC AND NOT verified_export)
  verify_cpu_git("${FETCHCONTENT_SOURCE_DIR_DYNARMIC}")
endif()
FetchContent_MakeAvailable(dynarmic)
if(NOT verified_export AND NOT FETCHCONTENT_SOURCE_DIR_DYNARMIC)
  verify_cpu_git("${dynarmic_SOURCE_DIR}")
endif()
# Link the engine into the runtime without installing its SDK or static archives.
set_property(DIRECTORY "${dynarmic_SOURCE_DIR}" PROPERTY EXCLUDE_FROM_ALL TRUE)
install(FILES "${dynarmic_SOURCE_DIR}/LICENSE.txt" DESTINATION licenses/dynarmic)
foreach(module IN LISTS _kiki_dynarmic_active_submodules)
  get_filename_component(dependency "${module}" NAME)
  set(notice LICENSE)
  if(dependency STREQUAL "xbyak")
    set(notice COPYRIGHT)
  endif()
  install(FILES "${dynarmic_SOURCE_DIR}/${module}/${notice}"
    DESTINATION "licenses/dynarmic/${dependency}")
endforeach()
unset(_kiki_dynarmic_active_submodules)
# Stage consumers compare the resolved pin and actual frontend set before
# reading notices or copying any runtime variant.
set(KIKI_DYNARMIC_REVISION "${KIKI_DYNARMIC_ACTUAL}" CACHE INTERNAL "Resolved CPU source revision" FORCE)
message(STATUS "Kiki Dynarmic ${KIKI_DYNARMIC_ACTUAL} frontends ${DYNARMIC_FRONTENDS}")
if(KIKI_DYNARMIC_SAVED_PIC STREQUAL "")
  unset(CMAKE_POSITION_INDEPENDENT_CODE)
else()
  set(CMAKE_POSITION_INDEPENDENT_CODE "${KIKI_DYNARMIC_SAVED_PIC}")
endif()
set(BUILD_SHARED_LIBS "${KIKI_DYNARMIC_SAVED_SHARED}")
set(CMAKE_POLICY_VERSION_MINIMUM "${KIKI_DYNARMIC_SAVED_POLICY_MINIMUM}")
