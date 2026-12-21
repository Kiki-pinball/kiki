# Cache guard for the public root. The public build accepts only the A32
# selection, its documented options and the cache entries its own CMake files
# write; anything else, such as a key left by another composition, is refused
# instead of quietly reusing a mixed cache.

# Entries with fixed names: documented options, internal results and the
# FFmpeg build's own settings and tool lookups.
set(KIKI_PUBLIC_CACHE_KEYS
  KIKI_ENABLE_DYNARMIC KIKI_ENABLE_FFMPEG_MEDIA KIKI_ENABLE_LINUX_MEDIA_VAAPI KIKI_REQUIRE_FULL_RUNTIME
  KIKI_ANGLE_RUNTIME_DIR KIKI_ANGLE_LICENSE_DIR
  KIKI_BUILD_ID KIKI_DYNARMIC_REVISION KIKI_ENGINE_ROOT KIKI_TARGET_X86_64
  KIKI_FFMPEG_BUILD_ROOT KIKI_FFMPEG_JOBS KIKI_FFMPEG_MAKE KIKI_FFMPEG_REUSE_INSTALL KIKI_FFMPEG_SHELL)
# Generated families: the pkg-config probes for Linux FFmpeg headers and optional libva/libdrm.
set(KIKI_PUBLIC_CACHE_PREFIXES KIKI_FFMPEG_HEADERS_ KIKI_LIBVA_)
# Composition hooks that only another composition root may set.
set(KIKI_PUBLIC_CACHE_HOOKS KIKI_ADAPTER_HOOK)
# Projects whose <name>_SOURCE_DIR the public configure writes: the root and
# the pinned CPU recompiler with its dependencies. Another project's source,
# such as an extra decoder, means another composition.
set(KIKI_PUBLIC_CACHE_PROJECTS Kiki dynarmic FMT mcl tsl-robin-map xbyak Zycore Zydis oaknut)

# Sets <out> to an error message for one cache entry, or to "" if accepted.
function(kiki_public_cache_error out key value)
  set(error "")
  string(TOUPPER "${key}" upper)
  if(key IN_LIST KIKI_PUBLIC_CACHE_HOOKS)
    if(NOT "${value}" STREQUAL "")
      set(error "The public build takes no composition hook: ${key}")
    endif()
  elseif(key STREQUAL "DYNARMIC_FRONTENDS")
    if(NOT "${value}" STREQUAL "A32")
      set(error "Unsupported public architecture option: ${key}")
    endif()
  elseif(key MATCHES "^(.+)_(SOURCE_DIR|BINARY_DIR|IS_TOP_LEVEL)$" AND CMAKE_MATCH_1 IN_LIST KIKI_PUBLIC_CACHE_PROJECTS)
    # Variables project() writes for the public projects.
  elseif(key MATCHES "_SOURCE_DIR$")
    # Another project's sources mean another composition.
    set(error "Unsupported public source project: ${key}")
  elseif(upper MATCHES "^KIKI_" AND NOT key IN_LIST KIKI_PUBLIC_CACHE_KEYS)
    set(error "Unsupported public architecture option: ${key}")
    foreach(prefix IN LISTS KIKI_PUBLIC_CACHE_PREFIXES)
      string(LENGTH "${prefix}" length)
      string(SUBSTRING "${key}" 0 ${length} head)
      if(head STREQUAL prefix)
        set(error "")
      endif()
    endforeach()
  endif()
  set(${out} "${error}" PARENT_SCOPE)
endfunction()

# Refuses the configure on the first cache entry that is not accepted.
function(kiki_check_public_cache)
  get_cmake_property(keys CACHE_VARIABLES)
  foreach(key IN LISTS keys)
    kiki_public_cache_error(error "${key}" "$CACHE{${key}}")
    if(error)
      message(FATAL_ERROR "${error}")
    endif()
  endforeach()
endfunction()
