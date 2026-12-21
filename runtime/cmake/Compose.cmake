# Composes the runtime library from the selected systems. Included by
# kiki_build_runtime() in Composition.cmake.
#
# Every edition exports the same kiki_host_ functions from the same generated
# header; editions differ only in library name, build identity and profiles.
#
# Composition hook. The composition root sets this input explicitly as a normal
# variable before kiki_build_runtime(), empty when unused. It is never read
# from the cache, and the public edition does not accept it:
#   KIKI_ADAPTER_HOOK          A CMake file included once, after kiki_contract
#                              exists and before the registry is generated. It
#                              builds the adapters of the selected systems that
#                              have no CPU frontend (native_keys, with root_<key>
#                              from kiki_add_system) or any other adapter, and
#                              registers them with:
#     kiki_register_adapter(<system> <factory> <profile count> <static target>)
#       Adds a factory "extern C const kiki::host::Adapter *<factory>()" defined
#       in <static target>, which is linked whole into the runtime.
#     kiki_link_adapters(<static target>...)
#       Links further static libraries whole into the runtime, for example code
#       shared by several adapters.
# A selection with systems that have no CPU frontend requires the hook.
set(generated "${CMAKE_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${generated}")
set(host "${runtime_root}/src/host_api")
if(edition STREQUAL "public")
  set(library kiki_runtime)
elseif(NOT edition STREQUAL "" AND DEFINED KIKI_EDITION_LIBRARY)
  set(library "${KIKI_EDITION_LIBRARY}")
else()
  message(FATAL_ERROR "Unknown composition identity")
endif()
if(NOT "$CACHE{KIKI_ADAPTER_HOOK}" STREQUAL "")
  message(FATAL_ERROR "KIKI_ADAPTER_HOOK is an input of the composition root, not a cache option")
endif()
if(edition STREQUAL "public" AND KIKI_ADAPTER_HOOK)
  message(FATAL_ERROR "The public composition takes no KIKI_ADAPTER_HOOK")
endif()
set(binding_options "")
if(keys)
  list(APPEND binding_options --spike)
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${host}/generate_catalog.py")
execute_process(COMMAND "${Python3_EXECUTABLE}" -B "${host}/generate_catalog.py"
  "${generated}" "${library}" ${binding_options} COMMAND_ERROR_IS_FATAL ANY)
add_library(kiki_contract INTERFACE)
target_include_directories(kiki_contract INTERFACE "${runtime_root}/src" "${host}" "${generated}")
target_compile_definitions(kiki_contract INTERFACE KIKI_HOST_BUILD=1)

set(declarations "")
set(entries "")
set(adapter_targets "")
set(total 0)
macro(kiki_register_adapter name symbol length library_target)
  if(NOT "${symbol}" MATCHES "^[a-z][a-z0-9_]*$" OR "${symbol}" IN_LIST factories OR
     NOT "${name}" MATCHES "^[a-z][a-z0-9_-]*$" OR "${name}" IN_LIST names)
    message(FATAL_ERROR "Invalid or duplicate backend ${name}, ${symbol}")
  endif()
  list(APPEND factories "${symbol}")
  list(APPEND names "${name}")
  list(APPEND adapter_targets "${library_target}")
  string(APPEND declarations "extern \"C\" const kiki::host::Adapter *${symbol}();\n")
  string(APPEND entries "    {\"${name}\", &${symbol}, ${length}},\n")
  math(EXPR total "${total}+${length}")
endmacro()
macro(kiki_link_adapters)
  list(APPEND adapter_targets ${ARGN})
endmacro()
if(keys)
  add_subdirectory("${common}" "${CMAKE_BINARY_DIR}/common")
  foreach(key IN LISTS keys)
    file(READ "${root_${key}}/composition.json" meta)
    string(JSON factory GET "${meta}" factory)
    kiki_register_adapter("${key}" "${factory}" "${count_${key}}" "kiki_${key}")
  endforeach()
  list(APPEND adapter_targets kiki_spike_common)
endif()
if(KIKI_ADAPTER_HOOK)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${KIKI_ADAPTER_HOOK}")
  include("${KIKI_ADAPTER_HOOK}")
elseif(native_keys)
  message(FATAL_ERROR "Systems without a CPU frontend need KIKI_ADAPTER_HOOK: ${native_keys}")
endif()
file(GENERATE OUTPUT "${generated}/factories.inc" CONTENT
  "${declarations}static const kiki::host::Entry registry[] = {\n${entries}};\nstatic constexpr uint32_t profile_count = ${total};\n")
file(SHA256 "${generated}/kiki_host_catalog.h" header_digest)
if(keys)
  foreach(file host_api/tools.inc host_api/tools.hpp include/kiki/kiki_runtime.h)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${common}/${file}")
    file(SHA256 "${common}/${file}" part)
    string(APPEND header_digest "-${part}")
  endforeach()
endif()
string(SHA256 build_id "${identity};${header_digest};${lock};${entries}")
file(GENERATE OUTPUT "${generated}/identity.txt" CONTENT "${library}\n${build_id}\n${selector}\n${total}\n")
add_library(kiki_engines INTERFACE)
target_link_libraries(kiki_engines INTERFACE "$<LINK_LIBRARY:WHOLE_ARCHIVE,${adapter_targets}>")
add_subdirectory("${host}" "${CMAKE_BINARY_DIR}/host")
if(BUILD_TESTING)
  foreach(key IN LISTS keys)
    include("${root_${key}}/platforms/${key}/api/phase2.cmake")
  endforeach()
endif()
