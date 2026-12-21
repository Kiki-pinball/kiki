cmake_minimum_required(VERSION 3.24)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  message(FATAL_ERROR "Configure the Kiki composition instead")
endif()
include(cmake/KikiArm32.cmake)
add_library(kiki_spike2 STATIC platforms/spike2/api/factory.cpp api/kiki_runtime_arm32.c
  platforms/spike2/api/bridge_replay.c platforms/spike2/api/runtime_devices.c
  platforms/spike2/cabinet_audio.c)
target_link_libraries(kiki_spike2 PRIVATE kiki_contract kiki_cpu_dynarmic kiki_guest_resources
  kiki_emu_arm32_process_cpu kiki_emu_arm32_linux_cpu kiki_runtime_spike2_support
  kiki_spike2_patches kiki_spike2_input kiki_spike2_uart kiki_spike2_spi kiki_spike2_i2c kiki_node_bridge)
set(platform_services kiki_cpu_dynarmic kiki_guest_resources kiki_emu_arm32_process_cpu
  kiki_emu_arm32_linux_cpu kiki_runtime_spike2_support kiki_spike2_patches PARENT_SCOPE)
