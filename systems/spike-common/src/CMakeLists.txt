cmake_minimum_required(VERSION 3.24)
set(KIKI_PUBLIC_INCLUDE_DIR "${common}/include")
set(KIKI_ENABLE_DYNARMIC OFF)
# Board catalogs and machines of additional adapters are registered by
# platform, never chosen by one link-time symbol: a session resolves its own
# platform's entry, so linking another adapter cannot change what it runs.
set(boards kiki_default_boards)
set(board_providers "")
set(board_list "")
set(machines "")
set(machine_list "")
set(platforms "")
set(bridges "")
set(adapters "")
set(offset 0)
include_directories("${common}" "${common}/include" "${generated}")
foreach(key IN LISTS keys)
  set(src "${root_${key}}")
  file(READ "${src}/composition.json" meta)
  string(JSON guest GET "${meta}" guest)
  string(JSON frontend GET "${meta}" frontend)
  list(APPEND platforms "${key}:${guest}")
  list(APPEND adapters kiki_${key})
  include_directories("${src}")
  string(APPEND bridges "    extern const kiki_bridge_ops_t kiki_${key}_bridge;\n"
    "    if (kiki_${key}_bridge.supports(profile)) return &kiki_${key}_bridge;\n")
  if(frontend STREQUAL "A32")
    set(KIKI_ENABLE_DYNARMIC ON)
  else()
    # A non-A32 adapter supplies kiki_<key>_boards defining
    # kiki_<key>_nodebus_provider, and the machine kiki_<key>_machine.
    list(APPEND boards kiki_${key}_boards)
    string(APPEND board_providers "extern const nodebus_provider_t kiki_${key}_nodebus_provider;\n")
    string(APPEND board_list " &kiki_${key}_nodebus_provider,")
    string(APPEND machines "extern const kiki_machine_ops_t kiki_${key}_machine;\n")
    string(APPEND machine_list " &kiki_${key}_machine,")
  endif()
endforeach()
if(NOT KIKI_ENABLE_DYNARMIC)
  add_compile_definitions(KIKI_MACHINE_ONLY=1)
endif()
file(GENERATE OUTPUT "${generated}/spike_bridges.inc" CONTENT "${bridges}")
file(GENERATE OUTPUT "${generated}/spike_nodebus_providers.inc"
  CONTENT "${board_providers}#define KIKI_NODEBUS_PROVIDERS${board_list}\n")
file(GENERATE OUTPUT "${generated}/spike_machines.inc"
  CONTENT "${machines}#define KIKI_MACHINES${machine_list}\n")
add_compile_definitions(KIKI_ENABLE_DYNARMIC=$<BOOL:${KIKI_ENABLE_DYNARMIC}>)
include(cmake/Services.cmake)
foreach(key IN LISTS keys)
  add_subdirectory("${root_${key}}" "${CMAKE_BINARY_DIR}/${key}")
endforeach()
include(cmake/KikiCatalog.cmake)
kiki_add_catalog(kiki_runtime_profiles "${generated}" ${platforms})
add_library(kiki_spike_common STATIC api/kiki_runtime.c api/kiki_machine_registry.c
  api/kiki_bridge_registry.c api/kiki_lighting_replay.c
  host_api/catalog.c host_api/rom.cpp host_api/spike.cpp host_api/extensions.cpp)
target_link_libraries(kiki_spike_common PRIVATE kiki_contract ${platform_services}
  kiki_emu_host_thread kiki_output_ring kiki_coil_ring kiki_nodebus_output kiki_spike_i2c
  kiki_audio_ring kiki_spike_audio_gain kiki_display_frame kiki_gl_renderer kiki_video_decoder
  kiki_host_path kiki_start_diagnostics kiki_runtime_profiles kiki_devbus kiki_ic_service
  kiki_conagent kiki_control_server kiki_runtime_game_path kiki_scan_request kiki_diagnostic_recorder)
if(NOT KIKI_ENABLE_DYNARMIC)
  target_sources(kiki_spike_common PRIVATE api/kiki_guest_resource.c)
endif()
foreach(key IN LISTS keys)
  target_compile_definitions(kiki_${key} PRIVATE KIKI_CATALOG_OFFSET=${offset})
  math(EXPR offset "${offset}+${count_${key}}")
  set(count_${key} "${count_${key}}" PARENT_SCOPE)
endforeach()
