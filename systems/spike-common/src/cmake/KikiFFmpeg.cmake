# Private, checksum-pinned media dependency. Never select host-installed FFmpeg.
include(ExternalProject)
include(ProcessorCount)

set(KIKI_FFMPEG_BUILD_ROOT "${CMAKE_BINARY_DIR}/_deps/kiki_ffmpeg"
  CACHE PATH "Private static FFmpeg build directory")
option(KIKI_FFMPEG_REUSE_INSTALL
  "Reuse an explicitly selected, compatible Kiki FFmpeg installation without rebuilding it" OFF)
ProcessorCount(KIKI_FFMPEG_DEFAULT_JOBS)
if(NOT KIKI_FFMPEG_DEFAULT_JOBS OR KIKI_FFMPEG_DEFAULT_JOBS GREATER 8)
  set(KIKI_FFMPEG_DEFAULT_JOBS 8)
endif()
set(KIKI_FFMPEG_JOBS "${KIKI_FFMPEG_DEFAULT_JOBS}" CACHE STRING
  "Parallel compiler jobs for the private FFmpeg build")
if(NOT KIKI_FFMPEG_JOBS MATCHES "^[1-9][0-9]*$")
  message(FATAL_ERROR "KIKI_FFMPEG_JOBS must be a positive integer.")
endif()

get_filename_component(KIKI_FFMPEG_COMPILER_DIR "${CMAKE_C_COMPILER}" DIRECTORY)
get_filename_component(KIKI_FFMPEG_MSYS_ROOT
  "${KIKI_FFMPEG_COMPILER_DIR}/../.." ABSOLUTE)
find_program(KIKI_FFMPEG_SHELL NAMES bash
  HINTS "${KIKI_FFMPEG_MSYS_ROOT}/usr/bin")
find_program(KIKI_FFMPEG_MAKE NAMES gmake make
  HINTS "${KIKI_FFMPEG_MSYS_ROOT}/usr/bin")
if(NOT KIKI_FFMPEG_SHELL OR NOT KIKI_FFMPEG_MAKE)
  message(FATAL_ERROR
    "Static FFmpeg requires bash and GNU make (MSYS2 usr/bin on Windows).")
endif()

# FFmpeg's Makefile starts the compiler itself, so CMake's launcher does not
# reach it. When the build compiles through ccache, the directory of
# compiler-named launchers that ccache installs goes first on PATH for the
# FFmpeg steps, and what configure wrote is kept beside the compiler cache
# (build_ffmpeg.sh says under which name). No flag changes, and neither does
# the configuration string that FFmpeg embeds in its libraries.
set(KIKI_FFMPEG_RUN "${KIKI_FFMPEG_SHELL}")
if(MINGW AND CMAKE_C_COMPILER_LAUNCHER)
  list(GET CMAKE_C_COMPILER_LAUNCHER 0 KIKI_FFMPEG_LAUNCHER)
  get_filename_component(KIKI_FFMPEG_LAUNCHER "${KIKI_FFMPEG_LAUNCHER}" NAME_WE)
  get_filename_component(KIKI_FFMPEG_COMPILER_NAME "${CMAKE_C_COMPILER}" NAME)
  get_filename_component(KIKI_FFMPEG_LAUNCHERS
    "${KIKI_FFMPEG_COMPILER_DIR}/../lib/ccache/bin" ABSOLUTE)
  if(KIKI_FFMPEG_LAUNCHER STREQUAL "ccache" AND
      EXISTS "${KIKI_FFMPEG_LAUNCHERS}/${KIKI_FFMPEG_COMPILER_NAME}")
    set(KIKI_FFMPEG_ENVIRONMENT "KIKI_FFMPEG_LAUNCHERS=${KIKI_FFMPEG_LAUNCHERS}")
    if(NOT "$ENV{CCACHE_DIR}" STREQUAL "")
      file(TO_CMAKE_PATH "$ENV{CCACHE_DIR}" KIKI_FFMPEG_CONFIGURED)
      list(APPEND KIKI_FFMPEG_ENVIRONMENT
        "KIKI_FFMPEG_CONFIGURED=${KIKI_FFMPEG_CONFIGURED}/kiki-ffmpeg")
    endif()
    set(KIKI_FFMPEG_RUN "${CMAKE_COMMAND}" -E env ${KIKI_FFMPEG_ENVIRONMENT}
      "${KIKI_FFMPEG_SHELL}")
    message(STATUS "FFmpeg compiles through ccache: ${KIKI_FFMPEG_LAUNCHERS}")
  endif()
endif()

set(KIKI_FFMPEG_PLATFORM_ARGS)
set(KIKI_FFMPEG_HAS_VAAPI FALSE)
set(KIKI_FFMPEG_HAS_VIDEOTOOLBOX FALSE)
if(WIN32)
  # Both entries are required for FFmpeg's modern AV_PIX_FMT_D3D11 device path.
  list(APPEND KIKI_FFMPEG_PLATFORM_ARGS --enable-d3d11va
    --enable-hwaccel=h264_d3d11va,h264_d3d11va2,hevc_d3d11va,hevc_d3d11va2)
elseif(APPLE)
  list(APPEND KIKI_FFMPEG_PLATFORM_ARGS --enable-videotoolbox
    --enable-hwaccel=h264_videotoolbox,hevc_videotoolbox)
  set(KIKI_FFMPEG_HAS_VIDEOTOOLBOX TRUE)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  # Opt-in so portable release runtimes do not acquire a load-time DT_NEEDED
  # dependency on libva/libva-drm/libdrm on systems without VA-API installed.
  option(KIKI_ENABLE_LINUX_MEDIA_VAAPI
    "Link libva/libdrm into static FFmpeg for Linux direct-media VA-API decode" OFF)
  if(KIKI_ENABLE_LINUX_MEDIA_VAAPI)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
      pkg_check_modules(KIKI_LIBVA QUIET libva libva-drm libdrm)
    endif()
    if(KIKI_LIBVA_FOUND)
      # Both --enable-vaapi and --enable-libdrm are required under --disable-autodetect
      # so FFmpeg compiles CONFIG_LIBDRM and AV_PIX_FMT_DRM_PRIME export.
      list(APPEND KIKI_FFMPEG_PLATFORM_ARGS --enable-vaapi --enable-libdrm
        --enable-hwaccel=h264_vaapi,hevc_vaapi,vp8_vaapi,vp9_vaapi)
      set(KIKI_FFMPEG_HAS_VAAPI TRUE)
    endif()
  endif()
endif()
set(KIKI_FFMPEG_LIB_PREFIX lib)
set(KIKI_FFMPEG_LIB_SUFFIX .a)
if(MINGW)
  list(APPEND KIKI_FFMPEG_PLATFORM_ARGS
    --target-os=mingw32 --enable-w32threads --disable-pthreads)
elseif(MSVC)
  # One archive prefix cannot safely serve different CRT configurations.
  if(CMAKE_CONFIGURATION_TYPES)
    list(LENGTH CMAKE_CONFIGURATION_TYPES KIKI_FFMPEG_CONFIG_COUNT)
    if(NOT KIKI_FFMPEG_CONFIG_COUNT EQUAL 1)
      message(FATAL_ERROR
        "Static FFmpeg needs one MSVC configuration per build directory. "
        "Set -DCMAKE_CONFIGURATION_TYPES=Release (or Debug in a separate directory).")
    endif()
    list(GET CMAKE_CONFIGURATION_TYPES 0 KIKI_FFMPEG_MSVC_CONFIG)
  else()
    set(KIKI_FFMPEG_MSVC_CONFIG "${CMAKE_BUILD_TYPE}")
  endif()
  if(TARGET kiki_video_decoder)
    get_target_property(KIKI_FFMPEG_MSVC_CRT
      kiki_video_decoder MSVC_RUNTIME_LIBRARY)
  elseif(DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
    set(KIKI_FFMPEG_MSVC_CRT "${CMAKE_MSVC_RUNTIME_LIBRARY}")
  else()
    set(KIKI_FFMPEG_MSVC_CRT KIKI_FFMPEG_MSVC_CRT-NOTFOUND)
  endif()
  if(KIKI_FFMPEG_MSVC_CRT STREQUAL "KIKI_FFMPEG_MSVC_CRT-NOTFOUND")
    set(KIKI_FFMPEG_MSVC_CRT "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
  endif()
  string(TOUPPER "${KIKI_FFMPEG_MSVC_CONFIG}" KIKI_FFMPEG_MSVC_CONFIG_UPPER)
  set(KIKI_FFMPEG_CRT_DEBUG "")
  if(KIKI_FFMPEG_MSVC_CONFIG_UPPER STREQUAL "DEBUG")
    set(KIKI_FFMPEG_CRT_DEBUG Debug)
  endif()
  string(REPLACE "$<$<CONFIG:Debug>:Debug>" "${KIKI_FFMPEG_CRT_DEBUG}"
    KIKI_FFMPEG_MSVC_CRT "${KIKI_FFMPEG_MSVC_CRT}")
  if(NOT KIKI_FFMPEG_MSVC_CRT MATCHES "^MultiThreaded(Debug)?(DLL)?$")
    message(FATAL_ERROR
      "Static FFmpeg cannot resolve MSVC_RUNTIME_LIBRARY '${KIKI_FFMPEG_MSVC_CRT}'. "
      "Use an explicit CMake CRT value or its standard Debug expression.")
  endif()
  set(KIKI_FFMPEG_CRT_FLAG -MT)
  if(KIKI_FFMPEG_MSVC_CRT MATCHES "DLL$")
    set(KIKI_FFMPEG_CRT_FLAG -MD)
  endif()
  if(KIKI_FFMPEG_MSVC_CRT MATCHES "Debug")
    string(APPEND KIKI_FFMPEG_CRT_FLAG d)
  endif()
  # FFmpeg expands compiler commands as shell words. Keep the selected tools'
  # basenames and put their exact directories first on PATH in both build steps.
  get_filename_component(KIKI_FFMPEG_CC_NAME "${CMAKE_C_COMPILER}" NAME)
  get_filename_component(KIKI_FFMPEG_AR_NAME "${CMAKE_AR}" NAME)
  list(APPEND KIKI_FFMPEG_PLATFORM_ARGS --toolchain=msvc
    --target-os=win32 --enable-w32threads --disable-pthreads
    "--cc=${KIKI_FFMPEG_CC_NAME}" "--ar=${KIKI_FFMPEG_AR_NAME}" --ranlib=:
    "--extra-cflags=${KIKI_FFMPEG_CRT_FLAG}")
  set(KIKI_FFMPEG_LIB_PREFIX "")
  set(KIKI_FFMPEG_LIB_SUFFIX .lib)
elseif(APPLE)
  list(APPEND KIKI_FFMPEG_PLATFORM_ARGS --target-os=darwin)
  set(KIKI_FFMPEG_APPLE_FLAGS "")
  if(CMAKE_OSX_SYSROOT)
    set(KIKI_FFMPEG_SDK "${CMAKE_OSX_SYSROOT}")
    if(NOT IS_DIRECTORY "${KIKI_FFMPEG_SDK}")
      execute_process(COMMAND xcrun --sdk "${CMAKE_OSX_SYSROOT}" --show-sdk-path
        OUTPUT_VARIABLE KIKI_FFMPEG_SDK OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE KIKI_FFMPEG_SDK_RESULT)
      if(NOT KIKI_FFMPEG_SDK_RESULT EQUAL 0)
        message(FATAL_ERROR "Cannot resolve FFmpeg macOS SDK: ${CMAKE_OSX_SYSROOT}")
      endif()
    endif()
    list(APPEND KIKI_FFMPEG_PLATFORM_ARGS "--sysroot=${KIKI_FFMPEG_SDK}")
  endif()
  if(CMAKE_OSX_DEPLOYMENT_TARGET)
    string(APPEND KIKI_FFMPEG_APPLE_FLAGS
      " -mmacosx-version-min=${CMAKE_OSX_DEPLOYMENT_TARGET}")
  endif()
  if(CMAKE_OSX_ARCHITECTURES)
    list(LENGTH CMAKE_OSX_ARCHITECTURES KIKI_FFMPEG_ARCH_COUNT)
    if(KIKI_FFMPEG_ARCH_COUNT GREATER 1)
      message(FATAL_ERROR
        "Build static FFmpeg once per macOS architecture, then combine the runtime artifacts.")
    endif()
    list(APPEND KIKI_FFMPEG_PLATFORM_ARGS "--arch=${CMAKE_OSX_ARCHITECTURES}")
    string(APPEND KIKI_FFMPEG_APPLE_FLAGS " -arch ${CMAKE_OSX_ARCHITECTURES}")
  endif()
  if(KIKI_FFMPEG_APPLE_FLAGS)
    list(APPEND KIKI_FFMPEG_PLATFORM_ARGS
      "--extra-cflags=${KIKI_FFMPEG_APPLE_FLAGS}"
      "--extra-ldflags=${KIKI_FFMPEG_APPLE_FLAGS}")
  endif()
elseif(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "Static FFmpeg supports Windows, Linux and macOS hosts.")
endif()
if(CMAKE_CROSSCOMPILING)
  string(TOLOWER "${CMAKE_SYSTEM_NAME}" KIKI_FFMPEG_TARGET_OS)
  if(WIN32)
    set(KIKI_FFMPEG_TARGET_OS mingw32)
  endif()
  list(APPEND KIKI_FFMPEG_PLATFORM_ARGS --enable-cross-compile
    "--arch=${CMAKE_SYSTEM_PROCESSOR}" "--target-os=${KIKI_FFMPEG_TARGET_OS}")
endif()

set(KIKI_FFMPEG_PREFIX "${KIKI_FFMPEG_BUILD_ROOT}/install")
set(KIKI_FFMPEG_CONFIGURE_PREFIX "<INSTALL_DIR>")
set(KIKI_FFMPEG_MAKE_ARGS)
if(MINGW)
  # FFmpeg embeds its configure arguments. NASM also writes source paths into
  # COFF file records. Both steps run in the build directory beside source.
  set(KIKI_FFMPEG_CONFIGURE_PREFIX "../install")
  set(KIKI_FFMPEG_MAKE_ARGS "SRC_PATH=../source" "SRC_LINK=../source")
endif()
set(KIKI_FFMPEG_RANLIB "${CMAKE_RANLIB}")
if(NOT KIKI_FFMPEG_RANLIB)
  set(KIKI_FFMPEG_RANLIB ":")
endif()
if(NOT KIKI_FFMPEG_REUSE_INSTALL)
  file(MAKE_DIRECTORY "${KIKI_FFMPEG_PREFIX}/include")
endif()
set(KIKI_FFMPEG_ARCHIVES)
foreach(component avformat avcodec swscale avutil)
  list(APPEND KIKI_FFMPEG_ARCHIVES
    "${KIKI_FFMPEG_PREFIX}/lib/${KIKI_FFMPEG_LIB_PREFIX}${component}${KIKI_FFMPEG_LIB_SUFFIX}")
endforeach()
set(KIKI_FFMPEG_DOWNLOAD_ARGS)
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.24)
  list(APPEND KIKI_FFMPEG_DOWNLOAD_ARGS DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
endif()
if(KIKI_FFMPEG_REUSE_INSTALL)
  # This is an explicit local-development import, not host package discovery.
  # The caller owns toolchain/provenance verification and must keep the selected
  # installation stable while linking. Default/CI builds remain checksum-pinned.
  foreach(required IN LISTS KIKI_FFMPEG_ARCHIVES)
    if(NOT EXISTS "${required}")
      message(FATAL_ERROR "FFmpeg reuse requires an existing archive: ${required}")
    endif()
  endforeach()
  set(KIKI_FFMPEG_VERSION_HEADER "${KIKI_FFMPEG_PREFIX}/include/libavutil/ffversion.h")
  if(NOT EXISTS "${KIKI_FFMPEG_VERSION_HEADER}")
    message(FATAL_ERROR "FFmpeg reuse requires installed version headers.")
  endif()
  file(READ "${KIKI_FFMPEG_VERSION_HEADER}" KIKI_FFMPEG_INSTALLED_VERSION)
  if(NOT KIKI_FFMPEG_INSTALLED_VERSION MATCHES "#define FFMPEG_VERSION \"8\\.1\\.1\"")
    message(FATAL_ERROR "FFmpeg reuse requires the current Kiki FFmpeg 8.1.1 installation.")
  endif()
  message(STATUS "Reusing FFmpeg installation without rebuilding: ${KIKI_FFMPEG_PREFIX}")
else()
  ExternalProject_Add(kiki_ffmpeg_build
  PREFIX "${KIKI_FFMPEG_BUILD_ROOT}/project"
  SOURCE_DIR "${KIKI_FFMPEG_BUILD_ROOT}/source"
  BINARY_DIR "${KIKI_FFMPEG_BUILD_ROOT}/build"
  INSTALL_DIR "${KIKI_FFMPEG_PREFIX}"
  URL https://ffmpeg.org/releases/ffmpeg-8.1.1.tar.xz
  URL_HASH SHA256=b6863adde98898f42602017462871b5f6333e65aec803fdd7a6308639c52edf3
  ${KIKI_FFMPEG_DOWNLOAD_ARGS}
  CONFIGURE_COMMAND ${KIKI_FFMPEG_RUN}
    "${CMAKE_CURRENT_LIST_DIR}/build_ffmpeg.sh" configure
    "<SOURCE_DIR>" "${KIKI_FFMPEG_CONFIGURE_PREFIX}" "${CMAKE_C_COMPILER}"
    "${CMAKE_AR}" "${KIKI_FFMPEG_RANLIB}" ${KIKI_FFMPEG_PLATFORM_ARGS}
  BUILD_COMMAND ${KIKI_FFMPEG_RUN}
    "${CMAKE_CURRENT_LIST_DIR}/build_ffmpeg.sh" make
    "${KIKI_FFMPEG_MAKE}" "${CMAKE_C_COMPILER}" "${CMAKE_AR}"
    "-j${KIKI_FFMPEG_JOBS}" ${KIKI_FFMPEG_MAKE_ARGS}
  INSTALL_COMMAND ${KIKI_FFMPEG_RUN}
    "${CMAKE_CURRENT_LIST_DIR}/build_ffmpeg.sh" make
    "${KIKI_FFMPEG_MAKE}" "${CMAKE_C_COMPILER}" "${CMAKE_AR}" ${KIKI_FFMPEG_MAKE_ARGS} install
  BUILD_BYPRODUCTS ${KIKI_FFMPEG_ARCHIVES}
  LOG_CONFIGURE ON LOG_BUILD ON LOG_INSTALL ON
  LOG_OUTPUT_ON_FAILURE ON)
ExternalProject_Add_StepDependencies(kiki_ffmpeg_build configure
  "${CMAKE_CURRENT_LIST_DIR}/build_ffmpeg.sh")
endif()

add_library(kiki_ffmpeg_static INTERFACE)
if(NOT KIKI_FFMPEG_REUSE_INSTALL)
  add_dependencies(kiki_ffmpeg_static kiki_ffmpeg_build)
endif()
target_include_directories(kiki_ffmpeg_static SYSTEM INTERFACE
  "${KIKI_FFMPEG_PREFIX}/include")
target_link_libraries(kiki_ffmpeg_static INTERFACE ${KIKI_FFMPEG_ARCHIVES})
if(WIN32)
  target_link_libraries(kiki_ffmpeg_static INTERFACE bcrypt ole32 user32)
else()
  find_package(Threads REQUIRED)
  target_link_libraries(kiki_ffmpeg_static INTERFACE Threads::Threads m)
  if(KIKI_FFMPEG_HAS_VAAPI)
    target_link_libraries(kiki_ffmpeg_static INTERFACE ${KIKI_LIBVA_LINK_LIBRARIES})
  endif()
  if(KIKI_FFMPEG_HAS_VIDEOTOOLBOX)
    target_link_libraries(kiki_ffmpeg_static INTERFACE
      "-framework VideoToolbox"
      "-framework CoreMedia"
      "-framework CoreVideo"
      "-framework CoreFoundation"
      "-framework IOSurface")
  endif()
endif()
if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
  execute_process(COMMAND "${CMAKE_C_COMPILER}" -print-file-name=libatomic.a
    OUTPUT_VARIABLE KIKI_FFMPEG_ATOMIC_ARCHIVE OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE KIKI_FFMPEG_ATOMIC_RESULT)
  if(NOT KIKI_FFMPEG_ATOMIC_RESULT EQUAL 0 OR
      NOT EXISTS "${KIKI_FFMPEG_ATOMIC_ARCHIVE}")
    message(FATAL_ERROR "Static FFmpeg requires the compiler's libatomic.a archive.")
  endif()
  target_link_libraries(kiki_ffmpeg_static INTERFACE "${KIKI_FFMPEG_ATOMIC_ARCHIVE}")
  if(MINGW)
    target_link_libraries(kiki_ffmpeg_static INTERFACE m)
  endif()
endif()
install(FILES
  "${KIKI_FFMPEG_BUILD_ROOT}/source/COPYING.LGPLv2.1"
  "${KIKI_FFMPEG_BUILD_ROOT}/source/LICENSE.md"
  "${CMAKE_CURRENT_LIST_DIR}/../third_party/ffmpeg/IJG-ATTRIBUTION.txt"
  DESTINATION licenses/ffmpeg COMPONENT kiki_ffmpeg_notices)
