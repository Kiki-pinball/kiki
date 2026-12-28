# Common services for either engine. Guest ABIs belong to their own recipes.
# The including project supplies the pinned Dynarmic target and profile registry.
# Backend-neutral CPU contract and legacy ABI v9 error numbers.
add_library(kiki_cpu STATIC cpu/cpu.c)
set_target_properties(kiki_cpu PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_cpu PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
add_library(kiki_cpu_legacy_diagnostics STATIC cpu/cpu_legacy_diagnostics.c)
set_target_properties(kiki_cpu_legacy_diagnostics PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(kiki_cpu_legacy_diagnostics PUBLIC kiki_cpu)
list(APPEND KIKI_CPU_TARGETS kiki_cpu kiki_cpu_legacy_diagnostics)


foreach(cpu_target IN LISTS KIKI_CPU_TARGETS)
  target_compile_options(${cpu_target} PRIVATE
    $<$<C_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<C_COMPILER_ID:MSVC>>:-Wall -Wextra -Werror>)
endforeach()

add_library(kiki_emu_memory_cpu STATIC
  host/host_mem.c
  guest/guest_mem.c
)
set_target_properties(kiki_emu_memory_cpu PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_emu_memory_cpu PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kiki_emu_memory_cpu PUBLIC kiki_cpu)

set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

add_library(kiki_emu_host_thread STATIC host/host_thread.c)
set_target_properties(kiki_emu_host_thread PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_emu_host_thread PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kiki_emu_host_thread PUBLIC Threads::Threads PRIVATE kiki_host_path)
if(WIN32)
  target_link_libraries(kiki_emu_host_thread PUBLIC winmm)
endif()

# Strict UTF-8 filesystem boundary. Windows uses wide, extended-length paths;
# Unix retains its existing byte-path behavior behind the same small API.
add_library(kiki_host_path STATIC
  host/utf8_path.c
  host/led_record.c
  host/run_log.c)
set_target_properties(kiki_host_path PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_host_path PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(kiki_host_path PRIVATE
  $<$<C_COMPILER_ID:MSVC>:/std:c11>
  $<$<C_COMPILER_ID:MSVC>:/experimental:c11atomics>)

add_library(kiki_host_sha256 STATIC host/sha256.c)
set_target_properties(kiki_host_sha256 PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_host_sha256 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(kiki_host_sha256 PRIVATE
  $<$<C_COMPILER_ID:MSVC>:/W4>
  $<$<NOT:$<C_COMPILER_ID:MSVC>>:-Wall -Wextra -Werror>)

add_library(kiki_host_fs STATIC
  host/host_fs.c host/host_fs_archive.c host/host_archive.c)
set_target_properties(kiki_host_fs PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_host_fs PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kiki_host_fs PUBLIC kiki_host_path)
# The probe cache's spinlock uses C11 atomics (same pattern as run_log.c).
target_compile_options(kiki_host_fs PRIVATE
  $<$<C_COMPILER_ID:MSVC>:/std:c11>
  $<$<C_COMPILER_ID:MSVC>:/experimental:c11atomics>)

add_library(kiki_emu_guest_kernel_cpu STATIC
  kernel/guest_futex.c
  kernel/guest_vfs.c
)
set_target_properties(kiki_emu_guest_kernel_cpu PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_emu_guest_kernel_cpu PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kiki_emu_guest_kernel_cpu PUBLIC
  kiki_cpu kiki_emu_host_thread kiki_host_fs)

add_library(kiki_start_diagnostics STATIC
  api/kiki_start_diagnostics.c
  api/kiki_event_queue_diagnostics.c
  api/kiki_startup.c
  api/kiki_profile_probes.c)
set_target_properties(kiki_start_diagnostics PROPERTIES
  POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_start_diagnostics PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR})

add_library(kiki_spike_audio_gain STATIC platforms/spike/audio_gain.c)
set_target_properties(kiki_spike_audio_gain PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_spike_audio_gain PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kiki_spike_audio_gain PUBLIC kiki_host_path)
target_compile_options(kiki_spike_audio_gain PUBLIC
  $<$<C_COMPILER_ID:MSVC>:/std:c11>
  $<$<C_COMPILER_ID:MSVC>:/experimental:c11atomics>)
if(NOT MSVC)
  target_link_libraries(kiki_spike_audio_gain PUBLIC m)
endif()

add_library(kiki_audio_ring STATIC api/kiki_audio_ring.c)
set_target_properties(kiki_audio_ring PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_audio_ring PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(kiki_audio_ring PUBLIC
  $<$<C_COMPILER_ID:MSVC>:/std:c11>
  $<$<C_COMPILER_ID:MSVC>:/experimental:c11atomics>)

add_library(kiki_display_frame STATIC api/kiki_display_frame.c
  api/kiki_node_lcd_display.c api/kiki_node_lcd_bank.c)
set_target_properties(kiki_display_frame PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_display_frame PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kiki_display_frame PUBLIC kiki_host_fs)
target_compile_options(kiki_display_frame PUBLIC
  $<$<C_COMPILER_ID:MSVC>:/std:c11>
  $<$<C_COMPILER_ID:MSVC>:/experimental:c11atomics>)

add_library(kiki_video_pixels STATIC video/kiki_video_pixels.c)
set_target_properties(kiki_video_pixels PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_video_pixels PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

add_library(kiki_video_decoder STATIC video/kiki_video_decoder.c)
target_link_libraries(kiki_video_decoder PRIVATE kiki_video_pixels)
option(KIKI_ENABLE_FFMPEG_MEDIA
  "Build pinned static FFmpeg media services and packet decoders" ON)
if(KIKI_ENABLE_FFMPEG_MEDIA)
  include(cmake/KikiFFmpeg.cmake)
  # Software packet decoding uses the same pinned dependency on every host.
  add_library(kiki_video_ff STATIC video/kiki_video_ff.c)
  set_target_properties(kiki_video_ff PROPERTIES POSITION_INDEPENDENT_CODE ON)
  target_include_directories(kiki_video_ff PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(kiki_video_ff PRIVATE kiki_ffmpeg_static kiki_video_pixels)
  target_compile_definitions(kiki_video_decoder PRIVATE KIKI_HAVE_FFMPEG_PACKET=1)
  target_link_libraries(kiki_video_decoder PRIVATE kiki_video_ff)
  # Keep pinned media headers separate from the Linux VA backend's system headers.
  add_library(kiki_video_media STATIC video/kiki_video_media.c)
  set_target_properties(kiki_video_media PROPERTIES POSITION_INDEPENDENT_CODE ON)
  target_include_directories(kiki_video_media PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(kiki_video_media PRIVATE kiki_ffmpeg_static)
  target_compile_definitions(kiki_video_decoder PRIVATE KIKI_HAVE_FFMPEG_MEDIA=1)
  target_link_libraries(kiki_video_decoder PRIVATE kiki_video_media)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND KIKI_FFMPEG_HAS_VAAPI)
    target_include_directories(kiki_video_media PRIVATE ${KIKI_LIBVA_INCLUDE_DIRS})
    target_compile_definitions(kiki_video_media PRIVATE KIKI_HAVE_MEDIA_VAAPI=1)
    target_compile_definitions(kiki_video_decoder PRIVATE KIKI_HAVE_MEDIA_VAAPI=1)
  endif()
  if(APPLE AND KIKI_FFMPEG_HAS_VIDEOTOOLBOX)
    target_compile_definitions(kiki_video_media PRIVATE KIKI_HAVE_MEDIA_VIDEOTOOLBOX=1)
    target_compile_definitions(kiki_video_decoder PRIVATE KIKI_HAVE_MEDIA_VIDEOTOOLBOX=1)
  endif()
endif()
if(WIN32)
  add_library(kiki_video_d3d11 STATIC video/kiki_video_d3d11.cpp)
  target_include_directories(kiki_video_d3d11 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(kiki_video_d3d11 PRIVATE d3d11 dxgi)
  target_sources(kiki_video_decoder PRIVATE
    video/kiki_video_mf.cpp)
  target_link_libraries(kiki_video_decoder PRIVATE kiki_video_d3d11)
  if(KIKI_ENABLE_FFMPEG_MEDIA)
    add_library(kiki_video_ff_d3d11 STATIC video/kiki_video_ff_d3d11.cpp)
    target_include_directories(kiki_video_ff_d3d11 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(kiki_video_ff_d3d11 PRIVATE kiki_ffmpeg_static kiki_video_d3d11 d3d11 dxgi)
    target_compile_definitions(kiki_video_decoder PRIVATE KIKI_HAVE_FFMPEG_D3D11=1)
    target_link_libraries(kiki_video_decoder PRIVATE kiki_video_ff_d3d11)
    target_sources(kiki_video_media PRIVATE video/kiki_video_media_d3d11.cpp)
    target_compile_definitions(kiki_video_media PRIVATE KIKI_HAVE_MEDIA_D3D11=1)
    target_link_libraries(kiki_video_media PRIVATE kiki_video_d3d11 d3d11 dxgi)
  endif()
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    pkg_check_modules(KIKI_FFMPEG_HEADERS QUIET libavcodec libavutil)
  endif()
  if(KIKI_FFMPEG_HEADERS_FOUND)
    target_sources(kiki_video_decoder PRIVATE video/kiki_video_va.c)
    target_include_directories(kiki_video_decoder PRIVATE
      ${KIKI_FFMPEG_HEADERS_INCLUDE_DIRS})
    target_compile_definitions(kiki_video_decoder PRIVATE
      KIKI_HAVE_FFMPEG_VAAPI=1)
    message(STATUS
      "Linux native H.264/HEVC decode: libavcodec-assisted VA-API backend enabled")
  else()
    message(STATUS
      "Linux native H.264/HEVC decode disabled: FFmpeg development headers not found")
  endif()
endif()
if(APPLE)
  target_sources(kiki_video_decoder PRIVATE video/kiki_video_vt.c)
  target_compile_definitions(kiki_video_decoder PRIVATE
    KIKI_HAVE_VIDEOTOOLBOX=1)
  message(STATUS
    "macOS native H.264/HEVC decode: VideoToolbox backend enabled")
endif()
set_target_properties(kiki_video_decoder PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_video_decoder PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR})
if(MSVC)
  set_property(SOURCE
    video/kiki_video_decoder.c
    video/kiki_video_ff.c
    video/kiki_video_media.c
    APPEND PROPERTY COMPILE_OPTIONS
    /std:c11 /experimental:c11atomics)
endif()
target_link_libraries(kiki_video_decoder PUBLIC
  kiki_emu_host_thread kiki_host_path ${CMAKE_DL_LIBS})
if(WIN32)
  target_compile_definitions(kiki_video_decoder PRIVATE NOMINMAX)
  target_link_libraries(kiki_video_decoder PUBLIC
    d3d11 dxgi mf mfplat mfuuid ole32 wmcodecdspuuid)
endif()
if(APPLE)
  target_link_libraries(kiki_video_decoder PUBLIC
    "-framework VideoToolbox"
    "-framework CoreMedia"
    "-framework CoreVideo"
    "-framework CoreFoundation"
    "-framework IOSurface")
endif()

add_library(kiki_rgb24 STATIC graphics/kiki_rgb24.c)
set_target_properties(kiki_rgb24 PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_rgb24 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_library(kiki_gl_renderer STATIC
  graphics/kiki_gl_renderer.c
  graphics/kiki_display_d3d11.cpp)
set_target_properties(kiki_gl_renderer PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_gl_renderer PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(kiki_gl_renderer PUBLIC
  $<$<C_COMPILER_ID:MSVC>:/std:c11>
  $<$<C_COMPILER_ID:MSVC>:/experimental:c11atomics>)
target_link_libraries(kiki_gl_renderer PUBLIC
  kiki_emu_host_thread ${CMAKE_DL_LIBS})
target_link_libraries(kiki_gl_renderer PRIVATE
  kiki_rgb24 kiki_host_path kiki_host_sha256)
if(WIN32)
  target_link_libraries(kiki_gl_renderer PRIVATE d3d11 dxgi)
endif()
if(APPLE)
  target_link_libraries(kiki_gl_renderer PUBLIC "-framework CoreFoundation")
endif()

set(KIKI_ANGLE_RUNTIME_DIR "" CACHE PATH
  "Optional directory containing the platform ANGLE runtime libraries")
set(KIKI_ANGLE_LICENSE_DIR "" CACHE PATH
  "Optional directory containing notices for a staged ANGLE runtime")

add_library(kiki_devbus STATIC api/kiki_devbus.c)
set_target_properties(kiki_devbus PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_devbus PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kiki_devbus PUBLIC
  kiki_emu_host_thread kiki_host_path)
target_compile_options(kiki_devbus PRIVATE
  $<$<C_COMPILER_ID:MSVC>:/std:c11>
  $<$<C_COMPILER_ID:MSVC>:/experimental:c11atomics>)

add_library(kiki_ic_service STATIC
  ./ic_server/kiki_ic_server.cpp)
set_target_properties(kiki_ic_service PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_features(kiki_ic_service PUBLIC cxx_std_17)
target_include_directories(kiki_ic_service PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(kiki_ic_service PRIVATE "${runtime_root}/src/host_api")
target_link_libraries(kiki_ic_service PUBLIC kiki_host_fs kiki_host_sha256)
if(WIN32)
  target_link_libraries(kiki_ic_service PUBLIC bcrypt shell32 ole32 uuid)
endif()

add_library(kiki_conagent STATIC api/kiki_conagent.c)
set_target_properties(kiki_conagent PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_conagent PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kiki_conagent PUBLIC kiki_host_path)

add_library(kiki_scan_request STATIC api/kiki_scan_request.c)
set_target_properties(kiki_scan_request PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_scan_request PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR})

add_library(kiki_control_server STATIC
  control/kiki_control_transport.cc
  control/kiki_control_server.cc
  control/kiki_control_nodes.cc)
set_target_properties(kiki_control_server PROPERTIES
  POSITION_INDEPENDENT_CODE ON
  CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN YES)
target_compile_definitions(kiki_control_server PRIVATE KIKI_RUNTIME_BUILD=1)
target_compile_features(kiki_control_server PUBLIC cxx_std_17)
target_include_directories(kiki_control_server PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${KIKI_PUBLIC_INCLUDE_DIR})
target_link_libraries(kiki_control_server PUBLIC kiki_emu_host_thread kiki_host_path)
if(WIN32)
  target_link_libraries(kiki_control_server PUBLIC ws2_32)
endif()

add_library(kiki_runtime_game_path STATIC api/kiki_runtime_game_path.c)
set_target_properties(kiki_runtime_game_path PROPERTIES
  POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_runtime_game_path PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR})

add_library(kiki_diagnostic_recorder STATIC api/kiki_diagnostic_recorder.c)
set_target_properties(kiki_diagnostic_recorder PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_diagnostic_recorder PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(kiki_diagnostic_recorder PUBLIC kiki_emu_host_thread kiki_host_path)
target_compile_options(kiki_diagnostic_recorder PRIVATE
  $<$<C_COMPILER_ID:MSVC>:/std:c11>
  $<$<C_COMPILER_ID:MSVC>:/experimental:c11atomics>)

add_library(kiki_output_ring STATIC api/kiki_output_ring.c)
set_target_properties(kiki_output_ring PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_output_ring PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(kiki_output_ring PUBLIC
  $<$<C_COMPILER_ID:MSVC>:/std:c11>
  $<$<C_COMPILER_ID:MSVC>:/experimental:c11atomics>)

add_library(kiki_coil_ring STATIC api/kiki_coil_ring.c)
set_target_properties(kiki_coil_ring PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_coil_ring PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(kiki_coil_ring PUBLIC
  $<$<C_COMPILER_ID:MSVC>:/std:c11>
  $<$<C_COMPILER_ID:MSVC>:/experimental:c11atomics>)

# Guarded, profile-driven ARM32 instruction patches. This stays separate from
# the legacy LD_PRELOAD patcher and operates on the in-process guest backing.
# Resolve the board catalog at the final consumer, never globally on the
# shared archive. Consumers without an explicit provider get the empty one.
add_library(kiki_default_boards STATIC platforms/spike/kernel/nodebus_default.c)
set_target_properties(kiki_default_boards PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_default_boards PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

add_library(kiki_nodebus_output STATIC
  platforms/spike/kernel/nodebus_pin_input.c
  platforms/spike/kernel/nodebus_output.c
  platforms/spike/kernel/nodebus_lighting.c
  platforms/spike/kernel/nodebus_lamp_command.c
  platforms/spike/kernel/nodebus_pin_lighting.c
  platforms/spike/kernel/nodebus_pin_lamp_clock.c
  platforms/spike/kernel/nodebus_pin_output.c
  platforms/spike/kernel/nodebus_pin_clock.c
  platforms/spike/kernel/nodebus_ws_lighting.c
  platforms/spike/kernel/nodebus_pin_store.c
  platforms/spike/kernel/nodebus_pin_driver.c
  platforms/spike/kernel/nodebus_ws_pin_driver.c
  platforms/spike/kernel/nodebus_ws_pin_clock.c
  platforms/spike/kernel/nodebus_lighting_profile.c
  platforms/spike/kernel/nodebus_coil_program.c
  platforms/spike/kernel/nodebus_driver_pattern.c
  platforms/spike/kernel/nodebus_driver_control.c
  platforms/spike/kernel/nodebus_driver_program.c
  platforms/spike/kernel/nodebus_driver_row.c
  platforms/spike/kernel/nodebus_driver_service.c)
set_target_properties(kiki_nodebus_output PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_nodebus_output PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kiki_nodebus_output PUBLIC
  ${boards}
  kiki_output_ring kiki_coil_ring kiki_host_path kiki_emu_host_thread)
if(NOT MSVC)
  target_link_libraries(kiki_nodebus_output PUBLIC m)
endif()
add_library(kiki_spike_i2c STATIC
  platforms/spike/kernel/spike_i2c_bus.c
  platforms/spike/kernel/spike_eeprom.c)
set_target_properties(kiki_spike_i2c PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(kiki_spike_i2c PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kiki_spike_i2c PUBLIC kiki_host_path)

