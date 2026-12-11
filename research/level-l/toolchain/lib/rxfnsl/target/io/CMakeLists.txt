cmake_minimum_required(VERSION 3.24)

set(CREXX_RXAS_GRAMMAR_LEXER_WORKERS "4" CACHE STRING
  "Maintained RXAS grammar lexer shards: 0 serial, or 1/2/4/8 local task workers")
set_property(CACHE CREXX_RXAS_GRAMMAR_LEXER_WORKERS PROPERTY STRINGS 0 1 2 4 8)
if(NOT CREXX_RXAS_GRAMMAR_LEXER_WORKERS MATCHES "^(0|1|2|4|8)$")
  message(FATAL_ERROR "CREXX_RXAS_GRAMMAR_LEXER_WORKERS must be 0, 1, 2, 4 or 8")
endif()

# The prepared L grammar is build input; no parsing request invokes a tool.
set(_grammar "${CMAKE_CURRENT_BINARY_DIR}/rrxasgrammar.rxas")
set(_grammar_stamp "${_grammar}.generation.stamp")
set(_records_profile compact)
set(_records_profile_file "${_grammar}.records-profile")
# The output profile is a build dependency, not part of lexical semantics.
# Make must also rebuild when the same generator switches record profiles.
file(GENERATE OUTPUT "${_records_profile_file}" CONTENT "${_records_profile}\n")
set(_generator_identity "${CMAKE_BINARY_DIR}/langtools/bootstrap/source/generator.identity")
# Full Unicode RXAS uses the maintained Classic grammar's finite DFA allowance.
# Keep this build profile local and reuse the canonical output-owned lexer cache.
set_property(DIRECTORY APPEND PROPERTY ADDITIONAL_CLEAN_FILES
  "${_grammar}.lexer" "${_grammar}.lexer.manifest" "${_grammar}.lexer.lock")
set(_generate_args
  -DLEVEL_L=$<TARGET_FILE:rxlang>
  -DSPEC=${CMAKE_CURRENT_SOURCE_DIR}/rxas.rxl -DOUTPUT=${_grammar} -DFORMAT=rxas
  -DRECORDS=${_records_profile}
  -DGENERATOR_LIMITS=dfa.states=16384 -DREUSE_LEXER=ON
  -DLEXER_WORKERS=${CREXX_RXAS_GRAMMAR_LEXER_WORKERS}
  -DGENERATOR_IDENTITY=${_generator_identity})
add_custom_command(OUTPUT "${_grammar_stamp}" BYPRODUCTS "${_grammar}"
  COMMAND ${CMAKE_COMMAND} ${_generate_args}
    -P "${CMAKE_SOURCE_DIR}/langtools/cmake/generate.cmake"
  COMMAND ${CMAKE_COMMAND} -E touch "${_grammar_stamp}"
  DEPENDS rxlang rxlanglib "${_generator_identity}" "${_records_profile_file}" "${CMAKE_CURRENT_SOURCE_DIR}/rxas.rxl"
    "${CMAKE_SOURCE_DIR}/langtools/cmake/generate.cmake" VERBATIM)
if(CMAKE_GENERATOR MATCHES "^Ninja")
  add_custom_target(rrxasgrammar_source DEPENDS "${_grammar_stamp}")
else()
  # Make-style generators do not rebuild a missing BYPRODUCT when its success
  # stamp remains. The guard is cheap on no-op builds and uses the same owner.
  add_custom_target(rrxasgrammar_source
    COMMAND ${CMAKE_COMMAND} ${_generate_args}
      -P "${CMAKE_SOURCE_DIR}/langtools/cmake/ensure-generated.cmake"
    DEPENDS "${_grammar_stamp}" VERBATIM)
endif()
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/rrxasgrammar.rxbin"
  COMMAND $<TARGET_FILE:rxas> "${CMAKE_CURRENT_BINARY_DIR}/rrxasgrammar"
  DEPENDS rxas "${_grammar}" VERBATIM)
add_custom_target(rrxasgrammar
  DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/rrxasgrammar.rxbin")
add_dependencies(rrxasgrammar rrxasgrammar_source)

crexx_add_import_root(rxfnsl_target_io_imports
  DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/imports" OUTPUT_VARIABLE _imports
  FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
    "${RRXAS_PACKAGE_DIR}/rxfnsl-research-rxas.rxbin"
    "${RRXAS_PACKAGE_DIR}/rxfnsl-target.rxbin"
    "${RRXAS_PACKAGE_DIR}/rxfnsl-research-analysis.rxbin"
    "${CMAKE_BINARY_DIR}/langtools/common/llrxastext.rxbin"
  DEPENDS library rxfnsl rrxas_constraints rxfnsl_target rrxas_analysis llrxastext)
set(_flags)
if(CREXX_LEVEL_L_NOOPT)
  list(APPEND _flags -n)
endif()
set(_bins "${CMAKE_CURRENT_BINARY_DIR}/rrxasgrammar.rxbin")
set(_modules rrxasrecords rrxasprojection rrxasinput rrxasoutput rrxasopt rrxaspost)
foreach(_module IN LISTS _modules)
  set(_deps)
  if(NOT _module STREQUAL "rrxasrecords" AND NOT _module STREQUAL "rrxasprojection")
    list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/rrxasrecords.rxbin")
  endif()
  if(_module STREQUAL "rrxasinput")
    list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/rrxasprojection.rxbin"
      "${CMAKE_CURRENT_BINARY_DIR}/rrxasgrammar.rxbin")
  endif()
  if(_module STREQUAL "rrxasopt" OR _module STREQUAL "rrxaspost")
    list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/rrxasinput.rxbin"
      "${CMAKE_CURRENT_BINARY_DIR}/rrxasoutput.rxbin")
  endif()
  if(_module STREQUAL "rrxaspost")
    list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/rrxasopt.rxbin")
  endif()
  crexx_add_fixture_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin"
    COMMAND $<TARGET_FILE:rxc> ${_flags} -x --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/imports;${CMAKE_CURRENT_BINARY_DIR}"
      -o "${CMAKE_CURRENT_BINARY_DIR}/${_module}"
      "${CMAKE_CURRENT_SOURCE_DIR}/${_module}.crexx"
    COMMAND $<TARGET_FILE:rxas> ${_flags} "${CMAKE_CURRENT_BINARY_DIR}/${_module}"
    DEPENDS rxc rxas rxfnsl_target_io_imports ${_imports} rrxasgrammar ${_deps}
      "${CMAKE_CURRENT_SOURCE_DIR}/${_module}.crexx" VERBATIM)
  list(APPEND _bins "${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin")
endforeach()
rrxas_link_package(rxfnsl_target_io rxfnsl-target-io ${_bins})

# Assembly adds physical layout to the shared typed I/O package.
crexx_add_import_root(rrxasassemble_imports
  DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/assembler-imports"
  OUTPUT_VARIABLE _assembler_imports
  FILES ${_imports} "${RRXAS_PACKAGE_DIR}/rxfnsl-target-io.rxbin"
  DEPENDS rxfnsl_target_io rxfnsl_target_io_imports)
set(_assembler_modules rrxasmachine rrxaslegacyproof rrxaslegacy rrxasassemble)
set(_assembler_bins)
foreach(_module IN LISTS _assembler_modules)
  set(_stem "${CMAKE_CURRENT_BINARY_DIR}/${_module}")
  crexx_add_fixture_command(OUTPUT "${_stem}.rxbin"
    BYPRODUCTS "${_stem}.rxas"
    COMMAND $<TARGET_FILE:rxc> ${_flags} -x --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/assembler-imports;${CMAKE_CURRENT_BINARY_DIR}"
      -o "${_stem}" "${CMAKE_CURRENT_SOURCE_DIR}/${_module}.crexx"
    COMMAND $<TARGET_FILE:rxas> ${_flags} "${_stem}"
    DEPENDS rxc rxas rrxasassemble_imports ${_assembler_imports} ${_assembler_bins}
      "${CMAKE_CURRENT_SOURCE_DIR}/${_module}.crexx" VERBATIM)
  list(APPEND _assembler_bins "${_stem}.rxbin")
endforeach()
rrxas_link_package(rxfnsl_rxas_assemble rxfnsl-rxas-assemble ${_assembler_bins})
