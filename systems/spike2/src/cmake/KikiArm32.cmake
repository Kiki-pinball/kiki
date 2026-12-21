if(KIKI_ENABLE_DYNARMIC)
  # The backend builds trap blocks with dynarmic's IR emitter, whose headers
  # need fmt and mcl beside the public interface.
  add_library(kiki_cpu_dynarmic STATIC cpu/cpu_dynarmic.cpp)
  set_target_properties(kiki_cpu_dynarmic PROPERTIES
    POSITION_INDEPENDENT_CODE ON CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
  target_link_libraries(kiki_cpu_dynarmic PUBLIC kiki_cpu
    PRIVATE dynarmic fmt::fmt merry::mcl)
endif()

# Guest loader, ARMHF shim, Linux ABI and devices used only by SPIKE 2.
add_library(kiki_emu_elf32_cpu STATIC loader/elf32_loader.c)
set_target_properties(kiki_emu_elf32_cpu PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_emu_elf32_cpu PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kiki_emu_elf32_cpu PUBLIC
  kiki_emu_memory_cpu kiki_host_path kiki_host_sha256)

add_library(kiki_emu_arm32_process_cpu STATIC emu/arm32_process.c)
set_target_properties(kiki_emu_arm32_process_cpu PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_emu_arm32_process_cpu PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kiki_emu_arm32_process_cpu PUBLIC kiki_emu_elf32_cpu)

add_library(kiki_emu_arm32_eabi_cpu STATIC kernel/arm32_eabi.c)
set_target_properties(kiki_emu_arm32_eabi_cpu PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_emu_arm32_eabi_cpu PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kiki_emu_arm32_eabi_cpu PUBLIC kiki_cpu)
add_library(kiki_emu_arm32_linux_cpu STATIC kernel/arm32_linux.c)
set_target_properties(kiki_emu_arm32_linux_cpu PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_definitions(kiki_emu_arm32_linux_cpu PRIVATE
  KIKI_ARM32_LINUX_TEST_SUPPORT=1)
target_include_directories(kiki_emu_arm32_linux_cpu PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}
)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND
   CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  # GNU language modes define the obsolete lowercase `linux` macro, which
  # collides with the runtime's public parameter and local variable names.
  target_compile_options(kiki_emu_arm32_linux_cpu PUBLIC -Ulinux)
endif()
target_link_libraries(kiki_emu_arm32_linux_cpu PUBLIC
  kiki_emu_arm32_eabi_cpu kiki_emu_guest_kernel_cpu kiki_emu_memory_cpu
  kiki_emu_host_thread kiki_host_fs kiki_cpu_legacy_diagnostics)

add_library(kiki_runtime_spike2_support STATIC platforms/spike2/api/kiki_runtime_spike2.c)
set_target_properties(kiki_runtime_spike2_support PROPERTIES
  POSITION_INDEPENDENT_CODE ON
  C_VISIBILITY_PRESET hidden)
target_include_directories(kiki_runtime_spike2_support PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kiki_runtime_spike2_support PUBLIC kiki_host_path)

set(KIKI_SPIKE2_HEADLESS_RESOURCE
  "${CMAKE_CURRENT_SOURCE_DIR}/resources/platforms/spike2/armhf/kiki_spike2_headless.so")
if(NOT EXISTS "${KIKI_SPIKE2_HEADLESS_RESOURCE}")
  message(FATAL_ERROR
    "Missing checked-in ARMHF headless guest resource: ${KIKI_SPIKE2_HEADLESS_RESOURCE}")
endif()
file(STRINGS
  "${KIKI_SPIKE2_HEADLESS_RESOURCE}.sha256"
  KIKI_SPIKE2_HEADLESS_CHECKSUM LIMIT_COUNT 1)
string(REGEX REPLACE "[ \t].*$" "" KIKI_SPIKE2_HEADLESS_EXPECTED
  "${KIKI_SPIKE2_HEADLESS_CHECKSUM}")
file(SHA256 "${KIKI_SPIKE2_HEADLESS_RESOURCE}" KIKI_SPIKE2_HEADLESS_ACTUAL)
if(NOT KIKI_SPIKE2_HEADLESS_ACTUAL STREQUAL KIKI_SPIKE2_HEADLESS_EXPECTED)
  message(FATAL_ERROR "ARMHF headless guest resource checksum mismatch")
endif()
set(KIKI_SPIKE2_HEADLESS_BLOB
  "${CMAKE_CURRENT_BINARY_DIR}/generated/kiki_spike2_headless_blob.c")
add_custom_command(
  OUTPUT "${KIKI_SPIKE2_HEADLESS_BLOB}"
  COMMAND ${CMAKE_COMMAND}
          -DINPUT=${KIKI_SPIKE2_HEADLESS_RESOURCE}
          -DOUTPUT=${KIKI_SPIKE2_HEADLESS_BLOB}
          -DSYMBOL=kiki_spike2_headless_blob
          -P "${common}/cmake/embed_binary.cmake"
  DEPENDS
    "${KIKI_SPIKE2_HEADLESS_RESOURCE}"
    "${KIKI_SPIKE2_HEADLESS_RESOURCE}.sha256"
    "${common}/cmake/embed_binary.cmake"
  VERBATIM
  COMMENT "Embedding the ARMHF Spike 2 headless guest shim")
set_source_files_properties("${KIKI_SPIKE2_HEADLESS_BLOB}" PROPERTIES GENERATED TRUE)

add_library(kiki_guest_resources STATIC
  ${common}/api/kiki_guest_resource.c
  "${KIKI_SPIKE2_HEADLESS_BLOB}")
set_target_properties(kiki_guest_resources PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_guest_resources PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kiki_guest_resources PUBLIC kiki_host_fs)

add_library(kiki_spike2_patches STATIC platforms/spike2/kernel/spike2_patches.c)
set_target_properties(kiki_spike2_patches PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_spike2_patches PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kiki_spike2_patches PUBLIC kiki_emu_memory_cpu)

add_library(kiki_spike2_input STATIC platforms/spike/kernel/spike2_input.c)
set_target_properties(kiki_spike2_input PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_spike2_input PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(kiki_spike2_input PUBLIC
  $<$<C_COMPILER_ID:MSVC>:/std:c11>
  $<$<C_COMPILER_ID:MSVC>:/experimental:c11atomics>)

target_link_libraries(kiki_runtime_spike2_support PUBLIC kiki_nodebus_output kiki_spike2_input)

add_library(kiki_spike2_uart STATIC platforms/spike2/kernel/spike2_uart.c
  platforms/spike2/kernel/spike2_lcd.c)
set_target_properties(kiki_spike2_uart PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_spike2_uart PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kiki_spike2_uart PUBLIC kiki_nodebus_output)
target_link_libraries(kiki_emu_arm32_linux_cpu PUBLIC kiki_spike2_uart)

add_library(kiki_spike2_spi STATIC platforms/spike2/kernel/spike2_spi.c)
set_target_properties(kiki_spike2_spi PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_spike2_spi PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kiki_spike2_spi PUBLIC kiki_host_path)

target_link_libraries(kiki_emu_arm32_linux_cpu PUBLIC kiki_spike2_spi)

add_library(kiki_spike2_i2c STATIC platforms/spike2/kernel/spike2_i2c.c)
set_target_properties(kiki_spike2_i2c PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(kiki_spike2_i2c PUBLIC kiki_spike_i2c)
target_link_libraries(kiki_runtime_spike2_support PUBLIC kiki_spike_i2c)
target_link_libraries(kiki_emu_arm32_linux_cpu PUBLIC kiki_spike2_i2c)

add_library(kiki_node_bridge STATIC api/kiki_node_bridge.c)
set_target_properties(kiki_node_bridge PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_node_bridge PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(kiki_node_bridge PUBLIC
  $<$<C_COMPILER_ID:MSVC>:/std:c11>
  $<$<C_COMPILER_ID:MSVC>:/experimental:c11atomics>)


