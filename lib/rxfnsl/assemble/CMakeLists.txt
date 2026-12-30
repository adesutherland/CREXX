cmake_minimum_required(VERSION 3.24)

# Physical RXAS grammar, records, compact projection and optimising assembly service.
set(CREXX_LEVEL_L_LEXER_WORKERS "0" CACHE STRING
  "Level L lexer shards: 0 serial, or 1/2/4/8 real local task workers")
set_property(CACHE CREXX_LEVEL_L_LEXER_WORKERS PROPERTY STRINGS 0 1 2 4 8)
if(NOT CREXX_LEVEL_L_LEXER_WORKERS MATCHES "^(0|1|2|4|8)$")
  message(FATAL_ERROR "CREXX_LEVEL_L_LEXER_WORKERS must be 0, 1, 2, 4 or 8")
endif()

set(_modules llrxasgrammar llrxasrecords llrxasprojection llrxasinput llrxasassemble)
set(RXFNSL_RXAS_ASSEMBLE_SELECTORS ${_modules} CACHE INTERNAL "")
set_property(GLOBAL PROPERTY RXFNSL_RXAS_ASSEMBLE_SELECTORS "${_modules}")

if(TARGET rxtvm)
  set(_ll_vm rxtvm)
else()
  set(_ll_vm rxbvm)
endif()

set(_grammar_spec "${CMAKE_CURRENT_SOURCE_DIR}/rxas.rxl")
set(_grammar_rxas "${CMAKE_CURRENT_BINARY_DIR}/llrxasgrammar.rxas")
set(_grammar_stamp "${_grammar_rxas}.generation.qa-output")
set_property(DIRECTORY APPEND PROPERTY ADDITIONAL_CLEAN_FILES
  "${_grammar_rxas}.lexer" "${_grammar_rxas}.lexer.manifest" "${_grammar_rxas}.lexer.lock")

# Share source generation only when the resolved VM producer, L2 generator
# bytecode, grammar specification and options are identical. Each stage keeps
# its own output paths, named targets and stage-specific RXAS assembly.
crexx_resolve_producer(_effective_ll_vm "${_ll_vm}")
set(_canonical_ll_vm "${_effective_ll_vm}")
if(_effective_ll_vm STREQUAL "crexx-host-${_ll_vm}")
  set(_canonical_ll_vm "${_ll_vm}")
endif()
file(RELATIVE_PATH _rel_grammar_spec "${CMAKE_SOURCE_DIR}" "${_grammar_spec}")
# The ASan consumer copies this file by its ordinary build-relative path.
# Preserve the ordinary key (empty fixture field) in both trees. The fixture
# validator checks the donor's identity separately before copying.
string(SHA256 _grammar_contract_hash
  "vm=${_canonical_ll_vm};bytecode=langtools/bootstrap/L2/rxlang-linked.rxbin;spec=${_rel_grammar_spec};format=rxas;records=compact;limits=dfa.states=16384;reuse_lexer=ON;workers=${CREXX_LEVEL_L_LEXER_WORKERS};fixture=")
string(SUBSTRING "${_grammar_contract_hash}" 0 16 _grammar_contract_id)
get_property(_recorded_ll_vm GLOBAL PROPERTY "CREXX_RXAS_GRAMMAR_VM_${_grammar_contract_id}")
if(_recorded_ll_vm AND NOT _recorded_ll_vm STREQUAL "${_effective_ll_vm}")
  string(SHA256 _stage_vm_hash "${_grammar_contract_hash};actual_vm=${_effective_ll_vm}")
  string(SUBSTRING "${_stage_vm_hash}" 0 16 _grammar_contract_id)
endif()
set_property(GLOBAL PROPERTY "CREXX_RXAS_GRAMMAR_VM_${_grammar_contract_id}" "${_effective_ll_vm}")
set(_shared_grammar_dir "${CMAKE_BINARY_DIR}/generated/rxas-grammar-${_grammar_contract_id}")
set(_shared_grammar_rxas "${_shared_grammar_dir}/llrxasgrammar.rxas")
set(_shared_grammar_stamp "${_shared_grammar_rxas}.generation.qa-output")
set(_shared_grammar_target "llrxasgrammar_shared_${_grammar_contract_id}")
set(_shared_generate_args
  -DLEVEL_L_VM=$<TARGET_FILE:${_ll_vm}>
  -DLEVEL_L_BYTECODE=${CMAKE_BINARY_DIR}/langtools/bootstrap/L2/rxlang-linked.rxbin
  -DSPEC=${_grammar_spec}
  -DOUTPUT=${_shared_grammar_rxas}
  -DFORMAT=rxas
  -DRECORDS=compact
  -DGENERATOR_LIMITS=dfa.states=16384
  -DREUSE_LEXER=ON
  -DLEXER_WORKERS=${CREXX_LEVEL_L_LEXER_WORKERS})

if(NOT TARGET "${_shared_grammar_target}")
  file(MAKE_DIRECTORY "${_shared_grammar_dir}")
  crexx_add_fixture_command(OUTPUT "${_shared_grammar_stamp}" BYPRODUCTS "${_shared_grammar_rxas}"
    COMMAND ${CMAKE_COMMAND} ${_shared_generate_args}
      -P "${CMAKE_SOURCE_DIR}/langtools/cmake/generate.cmake"
    COMMAND ${CMAKE_COMMAND} -E touch "${_shared_grammar_stamp}"
    DEPENDS ${_ll_vm}
      "${CMAKE_BINARY_DIR}/langtools/bootstrap/verified.stamp"
      "${CMAKE_BINARY_DIR}/langtools/bootstrap/L2/rxlang-linked.rxbin"
      "${_grammar_spec}"
      "${CMAKE_SOURCE_DIR}/langtools/cmake/generate.cmake"
    VERBATIM)
  if(CMAKE_GENERATOR MATCHES "^Ninja")
    add_custom_target("${_shared_grammar_target}" DEPENDS "${_shared_grammar_stamp}" "${_shared_grammar_rxas}")
  else()
    add_custom_target("${_shared_grammar_target}"
      COMMAND ${CMAKE_COMMAND} ${_shared_generate_args}
        -P "${CMAKE_SOURCE_DIR}/langtools/cmake/ensure-generated.cmake"
      DEPENDS "${_shared_grammar_stamp}" VERBATIM)
  endif()
  add_dependencies("${_shared_grammar_target}" rxlang_bootstrap)
endif()

add_custom_command(OUTPUT "${_grammar_stamp}" BYPRODUCTS "${_grammar_rxas}"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_shared_grammar_rxas}" "${_grammar_rxas}"
  COMMAND ${CMAKE_COMMAND} -E touch "${_grammar_stamp}"
  DEPENDS "${_shared_grammar_target}" "${_shared_grammar_stamp}" "${_shared_grammar_rxas}"
  VERBATIM)
if(CMAKE_GENERATOR MATCHES "^Ninja")
  add_custom_target(${_stage_prefix}llrxasgrammar_source DEPENDS "${_grammar_stamp}" "${_grammar_rxas}")
else()
  add_custom_target(${_stage_prefix}llrxasgrammar_source
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_shared_grammar_rxas}" "${_grammar_rxas}"
    DEPENDS "${_shared_grammar_target}" "${_grammar_stamp}" VERBATIM)
endif()
add_dependencies(${_stage_prefix}llrxasgrammar_source rxlang_bootstrap "${_shared_grammar_target}")

set(_flags)
if(CREXX_LEVEL_L_NOOPT)
  list(APPEND _flags -n)
endif()
crexx_add_fixture_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/llrxasgrammar.rxbin"
  COMMAND $<TARGET_FILE:rxas> ${_flags} -o "${CMAKE_CURRENT_BINARY_DIR}/llrxasgrammar" "${_grammar_rxas}"
  DEPENDS rxas ${_stage_prefix}llrxasgrammar_source "${_grammar_rxas}" VERBATIM)
add_custom_target(${_stage_prefix}llrxasgrammar DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/llrxasgrammar.rxbin")
add_dependencies(${_stage_prefix}llrxasgrammar rxlang_bootstrap ${_stage_prefix}llrxasgrammar_source)

set(_imports "${CMAKE_CURRENT_BINARY_DIR}/imports")
crexx_add_import_root(${_stage_prefix}rxfnsl_assemble_imports DIRECTORY "${_imports}"
  OUTPUT_VARIABLE _import_files
  FILES
    "${_stage_bin}/library.rxbin"
    "${_stage_bin}/rxfnsl.rxbin"
    "${_stage_bin}/rxfnsl-rxas.rxbin"
  DEPENDS ${_stage_prefix}library ${_stage_prefix}rxfnsl ${_stage_prefix}rxfnsl_rxas)

foreach(_module llrxasrecords llrxasprojection llrxasinput llrxasassemble)
  set(_source "${CMAKE_CURRENT_SOURCE_DIR}/${_module}.crexx")
  set(_deps)
  set(_include "${_imports}")
  if(_module STREQUAL "llrxasinput")
    list(APPEND _deps ${_stage_prefix}llrxasgrammar
      "${CMAKE_CURRENT_BINARY_DIR}/llrxasgrammar.rxbin"
      "${CMAKE_CURRENT_BINARY_DIR}/llrxasrecords.rxbin"
      "${CMAKE_CURRENT_BINARY_DIR}/llrxasprojection.rxbin")
  elseif(_module STREQUAL "llrxasassemble")
    list(APPEND _deps
      "${CMAKE_CURRENT_BINARY_DIR}/llrxasrecords.rxbin"
      "${CMAKE_CURRENT_BINARY_DIR}/llrxasinput.rxbin")
  endif()
  crexx_member_imports(${_stage_prefix}rxfnsl_assemble _include _deps)
  crexx_add_fixture_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin"
    COMMAND $<TARGET_FILE:rxc-b> ${_flags} -x --no-exe-import
      -i "${_include}" -o "${_module}" "${_source}"
    COMMAND $<TARGET_FILE:rxas> ${_flags} "${_module}"
    DEPENDS rxc-b rxas ${_stage_prefix}rxfnsl_assemble_imports ${_import_files} ${_deps} "${_source}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
endforeach()

set(_bins)
set(_control_inputs "")
set(_control_includes "")
foreach(_module IN LISTS _modules)
  list(APPEND _bins "${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin")
  string(APPEND _control_inputs "INPUT ${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin\n")
  string(APPEND _control_includes "INCLUDE ${_module}\n")
endforeach()
set(_control "${CMAKE_CURRENT_BINARY_DIR}/assemble.ctl")
set(_link_root "${CMAKE_CURRENT_BINARY_DIR}/linked")
set(_link_image "${_link_root}/rxfnsl-rxas-assemble.rxbin")
set(_publish_image "${_stage_bin}/rxfnsl-rxas-assemble.rxbin")
set(_publish_temp "${_publish_image}.tmp-$<CONFIG>")
file(GENERATE OUTPUT "${_control}" CONTENT
  "${_control_inputs}${_control_includes}PRESERVE INLINE\nOUTPUT ${_link_root}/rxfnsl-rxas-assemble\n")
crexx_add_fixture_command(OUTPUT "${_link_image}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${_link_root}"
  COMMAND $<TARGET_FILE:rxlink> -c "${_control}"
  DEPENDS rxlink ${_stage_prefix}llrxasgrammar ${_bins} "${_control}" VERBATIM)
add_custom_command(OUTPUT "${_publish_image}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${_stage_bin}"
  COMMAND ${CMAKE_COMMAND} -E copy "${_link_image}" "${_publish_temp}"
  COMMAND ${CMAKE_COMMAND} "-DINPUT=${_publish_temp}" "-DOUTPUT=${_publish_image}"
    -P "${CREXX_PUBLISH_SCRIPT}"
  DEPENDS "${_link_image}" "${CREXX_PUBLISH_SCRIPT}" VERBATIM)
add_custom_target(${_stage_prefix}rxfnsl_rxas_assemble ALL DEPENDS "${_publish_image}")
if(NOT CREXX_BOOTSTRAP_PRODUCERS)
  add_custom_target(rxfnsl_assemble_members DEPENDS ${_bins})
  add_dependencies(rxfnsl_assemble_members rxfnsl_rxas_assemble)
  crexx_install_bytecode(${_stage_prefix}rxfnsl_rxas_assemble "${_publish_image}")
endif()
