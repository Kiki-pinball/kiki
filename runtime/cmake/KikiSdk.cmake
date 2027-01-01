# The one check of a staged Kiki SDK. tools/stage_sdk.py ships this file in
# every SDK as cmake/KikiSdk.cmake. Hosts include it from the SDK folder they
# are given and say only which runtime library and CPU frontends they accept:
#
#   include("${KIKI_HOST_BUILD_DIR}/cmake/KikiSdk.cmake")
#   kiki_sdk_check("${KIKI_HOST_BUILD_DIR}" <library> "<frontends>" "${expected_sdk_revision}")
#
# Tools apply the same rules in script mode, and read the result from a file:
#
#   cmake -DKIKI_SDK_ROOT=<sdk> -DKIKI_SDK_LIBRARY=<library> -DKIKI_SDK_FRONTENDS=<A32;...>
#         -DKIKI_SDK_MODE=<candidate|preview> [-DKIKI_SDK_REVISION=<commit>]
#         [-DKIKI_SDK_RESULT=<file.json>] -P <sdk>/cmake/KikiSdk.cmake
#
# Every refusal stops: an SDK that is incomplete, extended or changed after
# staging, a missing or malformed identity, another library or CPU selection, a
# runtime built for another identity, a preview SDK in a candidate, and a
# candidate without the approved revision or with another one.
#
# After kiki_sdk_check() the caller has KIKI_SDK_LIBRARY, KIKI_SDK_BUILD_ID,
# KIKI_SDK_FRONTENDS, KIKI_SDK_PROFILES, KIKI_SDK_REVISION, KIKI_SDK_PREVIEW,
# KIKI_SDK_RUNTIME (the shared library) and KIKI_SDK_LINK (what to link).
include_guard(GLOBAL)
# Script mode starts without policies; IN_LIST and the rest need the hosts' baseline.
cmake_policy(VERSION 3.24)

function(_kiki_sdk_fail reason)
  message(FATAL_ERROR "Kiki SDK refused: ${reason}")
endfunction()

# Reads a staged text file with LF line ends, or CRLF where crlf is set, and
# returns it with LF only. The bytes decide, since CMake may read a file in text
# mode on Windows. A NUL, a lone CR or an unwanted CR returns nothing.
function(_kiki_sdk_read path out crlf)
  file(READ "${path}" hex HEX)
  set(text "")
  if(NOT hex MATCHES "^(..)*(00|0d(0[^a]|[^0].|$))" AND (crlf OR NOT hex MATCHES "^(..)*0d"))
    file(READ "${path}" text)
    string(REPLACE "\r" "" text "${text}")
  endif()
  set(${out} "${text}" PARENT_SCOPE)
endfunction()

# Checks one SDK root in the given mode and sets the KIKI_SDK_ results in the
# caller's scope. target_platform is "windows", "linux" or "any".
function(_kiki_sdk_verify root library frontends preview revision target_platform)
  if(NOT IS_ABSOLUTE "${root}" OR NOT IS_DIRECTORY "${root}")
    _kiki_sdk_fail("the SDK root must be an absolute folder: '${root}'")
  endif()
  if(NOT library MATCHES "^[a-z][a-z0-9_]*$" OR frontends STREQUAL "")
    _kiki_sdk_fail("the host must name its runtime library and CPU frontends")
  endif()
  if(NOT EXISTS "${root}/SHA256SUMS" OR IS_DIRECTORY "${root}/SHA256SUMS")
    _kiki_sdk_fail("no inventory in ${root}")
  endif()
  # Reject partially replaced, mixed or extended SDKs before reading anything else.
  # Read as bytes: one LF-terminated line per file, as tools/stage_sdk.py writes it.
  _kiki_sdk_read("${root}/SHA256SUMS" inventory FALSE)
  if(NOT inventory MATCHES "\n$")
    _kiki_sdk_fail("invalid inventory in ${root}")
  endif()
  string(REGEX REPLACE "\n$" "" inventory "${inventory}")
  string(REPLACE "\n" ";" manifest "${inventory}")
  set(files "")
  foreach(entry IN LISTS manifest)
    if(NOT entry MATCHES "^([0-9a-f]+)  ([a-zA-Z0-9_+-][a-zA-Z0-9_./+-]*)$")
      _kiki_sdk_fail("invalid inventory line: ${entry}")
    endif()
    set(expected "${CMAKE_MATCH_1}")
    set(item "${CMAKE_MATCH_2}")
    string(LENGTH "${expected}" expected_length)
    if(NOT expected_length EQUAL 64 OR item MATCHES "(//|/$|[.][.])" OR item STREQUAL "SHA256SUMS"
       OR item IN_LIST files)
      _kiki_sdk_fail("invalid inventory entry: ${item}")
    endif()
    list(APPEND files "${item}")
    if(NOT EXISTS "${root}/${item}" OR IS_DIRECTORY "${root}/${item}" OR IS_SYMLINK "${root}/${item}")
      _kiki_sdk_fail("missing file: ${item}")
    endif()
    file(SHA256 "${root}/${item}" actual)
    if(NOT expected STREQUAL actual)
      _kiki_sdk_fail("file changed after staging: ${item}")
    endif()
  endforeach()

  if(NOT "generated/identity.txt" IN_LIST files)
    _kiki_sdk_fail("incomplete, generated/identity.txt is missing")
  endif()
  # Four lines. CMake generates the file with the platform's line ends.
  _kiki_sdk_read("${root}/generated/identity.txt" identity TRUE)
  if(NOT identity MATCHES "^([a-z][a-z0-9_]*)\n([0-9a-f]+)\n([A-Z0-9+]+)\n([1-9][0-9]*)\n$")
    _kiki_sdk_fail("malformed identity")
  endif()
  set(found_library "${CMAKE_MATCH_1}")
  set(build_id "${CMAKE_MATCH_2}")
  set(found_frontends "${CMAKE_MATCH_3}")
  set(profiles "${CMAKE_MATCH_4}")
  string(LENGTH "${build_id}" build_id_length)
  if(NOT build_id_length EQUAL 64)
    _kiki_sdk_fail("malformed identity")
  endif()
  if(NOT found_library STREQUAL library)
    _kiki_sdk_fail("the runtime is ${found_library}, this host takes ${library}")
  endif()
  # Exact names, so a prefix of an accepted selection is not accepted.
  if(NOT found_frontends IN_LIST frontends)
    _kiki_sdk_fail("CPU frontends ${found_frontends} are not among ${frontends}")
  endif()

  # The runtime family decides the platform; a host also needs its own.
  if("${library}.dll" IN_LIST files OR "lib${library}.dll.a" IN_LIST files)
    set(platform windows)
    set(runtime_names "${library}.dll" "lib${library}.dll.a")
    set(runtime "${root}/${library}.dll")
    set(link "${root}/lib${library}.dll.a")
  else()
    set(platform linux)
    set(runtime_names "${library}.so")
    set(runtime "${root}/${library}.so")
    set(link "${runtime}")
  endif()
  if(NOT target_platform STREQUAL "any" AND NOT target_platform STREQUAL platform)
    _kiki_sdk_fail("the SDK holds no ${library} runtime for ${target_platform}")
  endif()
  set(required ${runtime_names} revision.txt cmake/KikiSdk.cmake tests/host_abi.py
    generated/identity.txt generated/kiki_host_catalog.h
    generated/kiki_profile_manifest_ids.inc generated/kiki_profile_pairs.inc
    generated/kiki_spike2_machines.inc
    include/kiki/kiki_runtime.h include/kiki/kiki_game_formats.h include/kiki/kiki_rom_profiles.h
    include/kiki/kiki_save_paths.h
    include/host_api/tools.hpp include/host_api/tools.inc)
  foreach(item IN LISTS required)
    if(NOT item IN_LIST files)
      _kiki_sdk_fail("incomplete, ${item} is missing")
    endif()
  endforeach()
  # Only the SDK's own names. Another composition's files, such as private
  # helper inventories, fail here, and so does any file the inventory omits.
  file(GLOB_RECURSE present LIST_DIRECTORIES FALSE RELATIVE "${root}" "${root}/*")
  foreach(item IN LISTS present)
    if(NOT item STREQUAL "SHA256SUMS" AND NOT item IN_LIST files)
      _kiki_sdk_fail("unrecorded file: ${item}")
    endif()
  endforeach()
  foreach(item IN LISTS files)
    if(NOT item IN_LIST required AND NOT item MATCHES "^(preview[.]txt|(ffmpeg|notices)/.+)$")
      _kiki_sdk_fail("unexpected file: ${item}")
    endif()
  endforeach()

  # A stale runtime next to a new header has a different build identity.
  file(STRINGS "${runtime}" runtime_identity LIMIT_COUNT 1 REGEX "${build_id}")
  if(NOT runtime_identity)
    _kiki_sdk_fail("the runtime does not match the SDK identity")
  endif()

  _kiki_sdk_read("${root}/revision.txt" sdk_revision FALSE)
  string(LENGTH "${sdk_revision}" revision_length)
  if(NOT sdk_revision MATCHES "^[0-9a-f]+\n$" OR NOT revision_length EQUAL 41)
    _kiki_sdk_fail("invalid revision.txt")
  endif()
  string(STRIP "${sdk_revision}" sdk_revision)
  # Local previews may use any local SDK and are never promoted. Candidates need
  # an SDK staged without the preview marker from the approved Kiki revision.
  if(preview)
    if(NOT "$ENV{CI}" STREQUAL "" OR NOT "$ENV{GITHUB_ACTIONS}" STREQUAL "")
      _kiki_sdk_fail("local previews are forbidden in CI")
    endif()
  else()
    string(LENGTH "${revision}" approved_length)
    if("preview.txt" IN_LIST files)
      _kiki_sdk_fail("candidates cannot use a local preview SDK")
    elseif(NOT revision MATCHES "^[0-9a-f]+$" OR NOT approved_length EQUAL 40)
      _kiki_sdk_fail("candidates need the approved 40-character Kiki commit (expected_sdk_revision)")
    elseif(NOT sdk_revision STREQUAL revision)
      _kiki_sdk_fail("SDK revision ${sdk_revision} is not the approved ${revision}")
    endif()
  endif()

  set(KIKI_SDK_LIBRARY "${found_library}" PARENT_SCOPE)
  set(KIKI_SDK_BUILD_ID "${build_id}" PARENT_SCOPE)
  set(KIKI_SDK_FRONTENDS "${found_frontends}" PARENT_SCOPE)
  set(KIKI_SDK_PROFILES "${profiles}" PARENT_SCOPE)
  set(KIKI_SDK_REVISION "${sdk_revision}" PARENT_SCOPE)
  set(KIKI_SDK_PREVIEW "${preview}" PARENT_SCOPE)
  set(KIKI_SDK_RUNTIME "${runtime}" PARENT_SCOPE)
  set(KIKI_SDK_LINK "${link}" PARENT_SCOPE)
endfunction()

# In a host project: check the SDK at configure time and bind the build
# directory to one mode. frontends is a list of exact CPU selections.
function(kiki_sdk_check root library frontends revision)
  # Keep the original mode when Ninja or an IDE reconfigures without the wrapper.
  if(NOT DEFINED KIKI_BUILD_PREVIEW)
    if("$ENV{KIKI_LOCAL_PREVIEW}" STREQUAL "1")
      set(KIKI_BUILD_PREVIEW 1 CACHE INTERNAL "Bound preview mode")
    else()
      set(KIKI_BUILD_PREVIEW 0 CACHE INTERNAL "Bound preview mode")
    endif()
  elseif(DEFINED ENV{KIKI_LOCAL_PREVIEW} AND NOT "$ENV{KIKI_LOCAL_PREVIEW}" STREQUAL "${KIKI_BUILD_PREVIEW}")
    message(FATAL_ERROR "Use separate build directories for candidates and previews")
  endif()
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${root}/SHA256SUMS"
    "${root}/revision.txt" "${root}/generated/identity.txt")
  if(WIN32)
    set(platform windows)
  else()
    set(platform linux)
  endif()
  _kiki_sdk_verify("${root}" "${library}" "${frontends}" "${KIKI_BUILD_PREVIEW}" "${revision}" "${platform}")
  if(KIKI_SDK_PREVIEW)
    message(STATUS "Local preview SDK ${KIKI_SDK_REVISION}")
  endif()
  foreach(name LIBRARY BUILD_ID FRONTENDS PROFILES REVISION PREVIEW RUNTIME LINK)
    set(KIKI_SDK_${name} "${KIKI_SDK_${name}}" PARENT_SCOPE)
  endforeach()
endfunction()

if(CMAKE_SCRIPT_MODE_FILE STREQUAL CMAKE_CURRENT_LIST_FILE)
  if(KIKI_SDK_MODE STREQUAL "preview")
    set(preview 1)
  elseif(KIKI_SDK_MODE STREQUAL "candidate")
    set(preview 0)
  else()
    _kiki_sdk_fail("KIKI_SDK_MODE must be candidate or preview")
  endif()
  _kiki_sdk_verify("${KIKI_SDK_ROOT}" "${KIKI_SDK_LIBRARY}" "${KIKI_SDK_FRONTENDS}" "${preview}"
    "${KIKI_SDK_REVISION}" any)
  if(KIKI_SDK_RESULT)
    file(WRITE "${KIKI_SDK_RESULT}" "{\"library\": \"${KIKI_SDK_LIBRARY}\", \"build_id\": \"${KIKI_SDK_BUILD_ID}\", \"frontends\": \"${KIKI_SDK_FRONTENDS}\", \"profiles\": ${KIKI_SDK_PROFILES}, \"revision\": \"${KIKI_SDK_REVISION}\", \"preview\": ${KIKI_SDK_PREVIEW}}\n")
  endif()
endif()
