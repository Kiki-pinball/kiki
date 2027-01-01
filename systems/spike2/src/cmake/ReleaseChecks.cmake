# Exercise internal services directly. The shared library exports only the host API.
function(spike2_test_target name file)
  add_executable(${name} "${file}")
  target_include_directories(${name} PRIVATE "${common}" "${common}/include" "${common}/tests"
    "${root_spike2}" "${generated}")
  # Generated composition files may name the sources of every linked adapter.
  foreach(key IN LISTS keys)
    target_include_directories(${name} PRIVATE "${root_${key}}")
  endforeach()
  if(ARGN)
    target_link_libraries(${name} PRIVATE ${ARGN})
  endif()
  if(MINGW)
    target_link_options(${name} PRIVATE -static)
  endif()
endfunction()

function(spike2_check name file)
  spike2_test_target(${name} "${root_spike2}/tests/${file}" ${ARGN})
  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES TIMEOUT 60)
endfunction()

spike2_check(control_address control_address.c)
spike2_check(kiki_ic_data_store kiki_ic_data_store_test.cpp kiki_ic_service)
spike2_check(cpu_dynarmic_announced_code_writes cpu_announced_code_writes.c kiki_cpu_dynarmic)
spike2_check(cpu_dynarmic_memory_contract cpu_dynarmic_memory_contract.cpp dynarmic)
set_target_properties(cpu_dynarmic_memory_contract PROPERTIES
  CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
spike2_test_target(cpu_dynarmic_contract "${root_spike2}/tests/cpu_arm32_contract.c"
  kiki_cpu_dynarmic kiki_emu_host_thread)
foreach(model IN ITEMS armv5te armv7)
  add_test(NAME cpu_dynarmic_contract_${model} COMMAND cpu_dynarmic_contract ${model})
  set_tests_properties(cpu_dynarmic_contract_${model} PROPERTIES TIMEOUT 60)
endforeach()

foreach(name IN ITEMS runtime_machine_catalog runtime_discovery runtime_rom_set_selection runtime_cpu_backend
    board_catalog_selection spike2_motor_targets spike2_coil_self_test)
  spike2_test_target(${name} "${root_spike2}/tests/${name}.c" "$<LINK_LIBRARY:WHOLE_ARCHIVE,kiki_core>" kiki_engines)
  target_compile_definitions(${name} PRIVATE KIKI_ENABLE_DYNARMIC=1 KIKI_TEST_LAUNCH=1
    KIKI_TEST_SPIKE2_ONLY=$<STREQUAL:${selector},A32>)
  if(name STREQUAL "runtime_cpu_backend")
    add_test(NAME ${name} COMMAND "${Python3_EXECUTABLE}" -B
      "${runtime_root}/tests/fresh_state.py" "$<TARGET_FILE:${name}>")
  else()
    add_test(NAME ${name} COMMAND ${name})
  endif()
  set_tests_properties(${name} PROPERTIES TIMEOUT 60)
endforeach()

# The standalone board and switch inspector is only a developer tool.
# It is not part of ROM selection or the shipping runtime.
target_sources(runtime_discovery PRIVATE
  "${common}/api/kiki_runtime_discovery.c"
  "${common}/api/kiki_runtime_discovery_hardware.c")

# This test includes the ARM32 headers directly. GNU modes predefine `linux`,
# which conflicts with the parameter names in those headers.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(board_catalog_selection PRIVATE -Ulinux)
  target_compile_options(spike2_motor_targets PRIVATE -Ulinux)
  target_compile_options(spike2_coil_self_test PRIVATE -Ulinux)
endif()

spike2_check(diagnostic_env diagnostic_env.c)
# The index of a stored-ZIP ROM set and the host file system roots it backs.
spike2_check(host_archive_index host_archive_index.c kiki_host_fs kiki_emu_host_thread)
spike2_check(host_fs_archive_root host_fs_archive_root.c kiki_host_fs)
# Release builds honour only the documented host options from the environment.
add_test(NAME environment_options COMMAND "${Python3_EXECUTABLE}" -B
  "${runtime_root}/tests/environment_options.py" "${common}" "${root_spike2}")
add_test(NAME environment_options_fixture COMMAND "${Python3_EXECUTABLE}" -B
  "${runtime_root}/tests/environment_options.py" --self-test)
spike2_check(spike2_rom_names platforms/spike2/spike2_rom_names.cpp)
if(MINGW OR UNIX)
  find_package(Threads REQUIRED)
  spike2_test_target(spike2_guest_media
    "${root_spike2}/platforms/spike2/guest/headless/test/harness.c" Threads::Threads)
  add_test(NAME spike2_guest_media COMMAND spike2_guest_media)
  set_tests_properties(spike2_guest_media PROPERTIES TIMEOUT 30)
endif()
spike2_check(video_pixels_bounds video_pixels_bounds.c kiki_video_pixels)
spike2_test_target(spike2_video_decoder "${common}/tests/platforms/spike2/spike2_video_decoder.c" kiki_video_decoder)
add_test(NAME spike2_video_decoder COMMAND spike2_video_decoder)
if(TARGET kiki_video_ff)
  target_compile_definitions(spike2_video_decoder PRIVATE KIKI_TEST_FFMPEG_PACKET=1)
  spike2_check(video_ff_packet video_ff_packet.c kiki_video_ff)
  spike2_check(video_rgba video_rgba.c kiki_ffmpeg_static)
  if(WIN32)
    spike2_check(kiki_video_ff_probe kiki_video_ff_probe.c kiki_video_decoder)
  endif()
endif()
if(WIN32)
  spike2_check(display_d3d11_shared display_d3d11_shared.cpp kiki_gl_renderer kiki_video_decoder d3d11 d3d12 dxgi)
  spike2_check(video_decoder_policy video_decoder_selection.c kiki_emu_host_thread kiki_host_path kiki_video_pixels)
  target_sources(video_decoder_policy PRIVATE "${common}/video/kiki_video_decoder.c")
  target_include_directories(video_decoder_policy PRIVATE "${common}/third_party/openh264")
  target_compile_definitions(video_decoder_policy PRIVATE NOMINMAX KIKI_HAVE_FFMPEG_PACKET=1 KIKI_HAVE_FFMPEG_D3D11=1)
endif()

# The exact public host surface and catalog; another composition has its own.
if(edition STREQUAL "public")
  add_test(NAME runtime_abi_load COMMAND "${Python3_EXECUTABLE}" -B
    "${runtime_root}/tests/host_abi.py" "$<TARGET_FILE:kiki_runtime>" "${generated}")
endif()
