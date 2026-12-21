set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
enable_language(CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MINGW)
  # Keep line numbers for native dumps without embedding the builder's checkout.
  # GCC uses both CMake's forward slashes and native paths for debug records.
  get_filename_component(kiki_compiler_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
  get_filename_component(kiki_toolchain_root "${kiki_compiler_bin}" DIRECTORY)
  function(kiki_map_path directory relative)
    file(TO_NATIVE_PATH "${directory}" native)
    add_compile_options("-ffile-prefix-map=${directory}=${relative}"
      "-ffile-prefix-map=${native}=${relative}")
  endfunction()
  add_compile_options(-g1)
  kiki_map_path("${CMAKE_CURRENT_SOURCE_DIR}" src)
  kiki_map_path("${CMAKE_CURRENT_BINARY_DIR}" build)
  kiki_map_path("${kiki_toolchain_root}" mingw)
endif()
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "" FORCE)
endif()

# The MSYS2 runner may omit the Windows processor environment variable.
# Ask the target compiler so host labels cannot disable the x64 frontend.
include(CheckCSourceCompiles)
check_c_source_compiles("
#if !(defined(__x86_64__) || defined(_M_X64)) || defined(_M_ARM64EC)
#error Not an x86-64 compiler target
#endif
int main(void) { return 0; }
" KIKI_TARGET_X86_64)
message(STATUS "Kiki compiler target x86-64: ${KIKI_TARGET_X86_64} (system processor: ${CMAKE_SYSTEM_PROCESSOR})")
set(KIKI_DYNARMIC_DEFAULT OFF)
if(CMAKE_SIZEOF_VOID_P EQUAL 8 AND KIKI_TARGET_X86_64)
  set(KIKI_DYNARMIC_DEFAULT ON)
endif()
option(KIKI_ENABLE_DYNARMIC
  "Build the default Spike 2 Dynarmic A32 backend (ARMv5TE/ARMv7, x86-64 hosts)"
  ${KIKI_DYNARMIC_DEFAULT})
