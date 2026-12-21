cmake_minimum_required(VERSION 3.24)
project(Kiki LANGUAGES C CXX)
# Accept only the A32 selection, the documented public options and the cache
# entries this build writes itself (see cmake/PublicCacheGuard.cmake).
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/PublicCacheGuard.cmake")
kiki_check_public_cache()
get_cmake_property(options CACHE_VARIABLES)
# The public runtime has no extra adapters.
set(KIKI_ADAPTER_HOOK "")
include("${CMAKE_CURRENT_SOURCE_DIR}/runtime/cmake/Composition.cmake")
if(EXISTS "${kiki_root}/vendor/dynarmic")
  foreach(key IN LISTS options)
    if(key STREQUAL "FETCHCONTENT_SOURCE_DIR_DYNARMIC" AND
       "${${key}}" STREQUAL "${kiki_root}/vendor/dynarmic")
      continue()
    endif()
    if(key MATCHES "^FETCHCONTENT_SOURCE_DIR_.+" AND NOT "${${key}}" STREQUAL "")
      message(FATAL_ERROR "An exported build cannot override dependency sources")
    endif()
  endforeach()
  if(KIKI_FFMPEG_REUSE_INSTALL OR
     (DEFINED KIKI_FFMPEG_BUILD_ROOT AND NOT KIKI_FFMPEG_BUILD_ROOT STREQUAL "${CMAKE_BINARY_DIR}/_deps/kiki_ffmpeg"))
    message(FATAL_ERROR "An exported build must build its own media libraries")
  endif()
  set(FETCHCONTENT_SOURCE_DIR_DYNARMIC "${kiki_root}/vendor/dynarmic")
endif()
kiki_add_system(spike2)
kiki_build_runtime()
# The runtime embeds the runtime revision of this owning checkout (tools/runtime_revision.py)
# and its API header.
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/BuildIdentity.cmake")
kiki_embed_build_identity(kiki_runtime "${CMAKE_CURRENT_SOURCE_DIR}" kiki RUNTIME_REVISION
  API_HEADER "${CMAKE_BINARY_DIR}/generated/kiki_host_catalog.h")
