cmake_minimum_required(VERSION 3.24)

# Private native boundary to the common RXBIN graph/codec owner. The Level L
# assembler owns parsing, construction, layout and fixups; this provider does
# not link the native assembler or any target-analysis implementation.
include("${CMAKE_SOURCE_DIR}/rxpa/RXPluginFunction.cmake")
add_dynamic_plugin_target(llrxbin_codec native/rxbin_codec.c PROVIDER_ID rxllbincodec)
set_target_properties(llrxbin_codec PROPERTIES
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/providers"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/providers")
add_static_plugin_target(llrxbin_codec native/rxbin_codec.c PROVIDER_ID rxllbincodec)
target_link_libraries(llrxbin_codec PRIVATE rxbin)
target_link_libraries(llrxbin_codec_static PRIVATE rxbin)
target_include_directories(llrxbin_codec PRIVATE "${CMAKE_SOURCE_DIR}/binutils")
target_include_directories(llrxbin_codec_static PRIVATE "${CMAKE_SOURCE_DIR}/binutils")
add_rxpa_provider_package(llrxbin_codec PROVIDER_ID rxllbincodec LINK_TARGETS rxbin INSTALL)
crexx_install_targets(llrxbin_codec llrxbin_codec_static)
set(CREXX_RXAS_GRAMMAR_LEXER_WORKERS "4" CACHE STRING
  "Maintained RXAS grammar lexer shards: 0 serial, or 1/2/4/8 local task workers")
set_property(CACHE CREXX_RXAS_GRAMMAR_LEXER_WORKERS PROPERTY STRINGS 0 1 2 4 8)
if(NOT CREXX_RXAS_GRAMMAR_LEXER_WORKERS MATCHES "^(0|1|2|4|8)$")
  message(FATAL_ERROR "CREXX_RXAS_GRAMMAR_LEXER_WORKERS must be 0, 1, 2, 4 or 8")
endif()

# The prepared L grammar is build input; no parsing request invokes a tool.
set(_grammar "${CMAKE_CURRENT_BINARY_DIR}/llrxasgrammar.rxas")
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
  add_custom_target(llrxasgrammar_source DEPENDS "${_grammar_stamp}")
else()
  # Make-style generators do not rebuild a missing BYPRODUCT when its success
  # stamp remains. The guard is cheap on no-op builds and uses the same owner.
  add_custom_target(llrxasgrammar_source
    COMMAND ${CMAKE_COMMAND} ${_generate_args}
      -P "${CMAKE_SOURCE_DIR}/langtools/cmake/ensure-generated.cmake"
    DEPENDS "${_grammar_stamp}" VERBATIM)
endif()
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/llrxasgrammar.rxbin"
  COMMAND $<TARGET_FILE:rxas> "${CMAKE_CURRENT_BINARY_DIR}/llrxasgrammar"
  DEPENDS rxas "${_grammar}" VERBATIM)
add_custom_target(llrxasgrammar
  DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/llrxasgrammar.rxbin")
add_dependencies(llrxasgrammar llrxasgrammar_source)

crexx_add_import_root(rxfnsl_target_io_imports
  DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/imports" OUTPUT_VARIABLE _imports
  FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsl-target.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsl-analysis.rxbin"
    "${CMAKE_BINARY_DIR}/langtools/common/llrxastext.rxbin"
  DEPENDS library rxfnsl rxfnsl_rxas rxfnsl_target rxfnsl_analysis llrxastext)
set(_flags)
if(CREXX_LEVEL_L_NOOPT)
  list(APPEND _flags -n)
endif()
set(_bins "${CMAKE_CURRENT_BINARY_DIR}/llrxasgrammar.rxbin")
set(_modules llrxasrecords llrxasprojection llrxasinput llrxasoutput llrxasopt llrxaspost)
foreach(_module IN LISTS _modules)
  set(_deps)
  set(_exit_flag -x)
  set(_module_import_path "${CMAKE_CURRENT_BINARY_DIR}/imports;${CMAKE_CURRENT_BINARY_DIR}")
  if(NOT _module STREQUAL "llrxasrecords" AND NOT _module STREQUAL "llrxasprojection")
    list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/llrxasrecords.rxbin")
  endif()
  if(_module STREQUAL "llrxasinput")
    list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/llrxasprojection.rxbin")
  endif()
  if(_module STREQUAL "llrxasopt")
    list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/llrxasinput.rxbin")
  endif()
  if(_module STREQUAL "llrxasopt")
    list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/llrxasoutput.rxbin")
  endif()
  if(_module STREQUAL "llrxaspost")
    list(APPEND _deps "${CMAKE_CURRENT_BINARY_DIR}/llrxasinput.rxbin"
      "${CMAKE_CURRENT_BINARY_DIR}/llrxasoutput.rxbin"
      "${CMAKE_CURRENT_BINARY_DIR}/llrxasopt.rxbin"
      compiler_exit_bin "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin")
    # Only this explicit orchestration adapter uses the certified ADDRESS exit.
    # All other target-I/O modules retain their exit-free owning build.
    set(_exit_flag)
    set(_post_import_root "${CMAKE_CURRENT_BINARY_DIR}/postlink-imports")
    crexx_add_import_root(llrxaspost_module_imports
      DIRECTORY "${_post_import_root}" OUTPUT_VARIABLE _post_import_files
      FILES ${_imports} ${_bins} "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
      DEPENDS rxfnsl_target_io_imports compiler_exit_bin ${_deps})
    list(APPEND _deps llrxaspost_module_imports ${_post_import_files})
    set(_module_import_path "${_post_import_root}")
  endif()
  crexx_add_fixture_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin"
    COMMAND $<TARGET_FILE:rxc> ${_flags} ${_exit_flag} --no-exe-import
      -i "${_module_import_path}"
      -o "${CMAKE_CURRENT_BINARY_DIR}/${_module}"
      "${CMAKE_CURRENT_SOURCE_DIR}/${_module}.crexx"
    COMMAND $<TARGET_FILE:rxas> ${_flags} "${CMAKE_CURRENT_BINARY_DIR}/${_module}"
    DEPENDS rxc rxas rxfnsl_target_io_imports ${_imports} llrxasgrammar ${_deps}
      "${CMAKE_CURRENT_SOURCE_DIR}/${_module}.crexx" VERBATIM)
  list(APPEND _bins "${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin")
endforeach()
set(_control "${CMAKE_CURRENT_BINARY_DIR}/target-io.ctl")
set(_link_root "${CMAKE_CURRENT_BINARY_DIR}/linked")
set(_link_image "${_link_root}/rxfnsl-target-io.rxbin")
set(_publish_image "${CMAKE_BINARY_DIR}/bin/rxfnsl-target-io.rxbin")
set(_publish_temp "${CMAKE_CURRENT_BINARY_DIR}/publish/rxfnsl-target-io.rxbin.tmp")
set(_control_text "INPUT ${CMAKE_CURRENT_BINARY_DIR}/llrxasgrammar.rxbin\n")
foreach(_module IN LISTS _modules)
  string(APPEND _control_text "INPUT ${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin\n")
endforeach()
string(APPEND _control_text "INCLUDE llrxasgrammar\n")
foreach(_module IN LISTS _modules)
  string(APPEND _control_text "INCLUDE ${_module}\n")
endforeach()
string(APPEND _control_text "PRESERVE INLINE\nOUTPUT ${_link_root}/rxfnsl-target-io\n")
file(GENERATE OUTPUT "${_control}" CONTENT "${_control_text}")
crexx_add_fixture_command(OUTPUT "${_link_image}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${_link_root}"
  COMMAND $<TARGET_FILE:rxlink> -c "${_control}"
  DEPENDS rxlink ${_bins} "${_control}" VERBATIM)
add_custom_command(OUTPUT "${_publish_image}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/publish"
  COMMAND ${CMAKE_COMMAND} -E copy "${_link_image}" "${_publish_temp}"
  COMMAND ${CMAKE_COMMAND} -E rename "${_publish_temp}" "${_publish_image}"
  DEPENDS "${_link_image}" VERBATIM)
add_custom_target(rxfnsl_target_io ALL
  DEPENDS "${_publish_image}")
crexx_install_bytecode(rxfnsl_target_io "${_publish_image}")

# Keep the assembler/native-codec boundary out of the existing typed-reader and
# text-optimizer runtime closure. Both images are selected by TARGET_IO, but
# only an assembler consumer imports this separate composition image.
crexx_add_import_root(llrxasassemble_imports
  DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/assembler-imports"
  OUTPUT_VARIABLE _assembler_imports
  FILES ${_imports} "${_publish_image}"
    "${CMAKE_BINARY_DIR}/bin/providers/rxllbincodec.rxplugin"
  DEPENDS rxfnsl_target_io rxfnsl_target_io_imports llrxbin_codec)
set(_assembler_modules llrxasmachine llrxaslegacyproof llrxaslegacy llrxasassemble)
set(_assembler_bins)
foreach(_module IN LISTS _assembler_modules)
  set(_stem "${CMAKE_CURRENT_BINARY_DIR}/${_module}")
  crexx_add_fixture_command(OUTPUT "${_stem}.rxbin"
    BYPRODUCTS "${_stem}.rxas"
    COMMAND $<TARGET_FILE:rxc> ${_flags} -x --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/assembler-imports;${CMAKE_CURRENT_BINARY_DIR}"
      -o "${_stem}" "${CMAKE_CURRENT_SOURCE_DIR}/${_module}.crexx"
    COMMAND $<TARGET_FILE:rxas> ${_flags} "${_stem}"
    DEPENDS rxc rxas llrxasassemble_imports ${_assembler_imports} ${_assembler_bins}
      "${CMAKE_CURRENT_SOURCE_DIR}/${_module}.crexx" VERBATIM)
  list(APPEND _assembler_bins "${_stem}.rxbin")
endforeach()
set(_assembler_control "${CMAKE_CURRENT_BINARY_DIR}/assembler.ctl")
set(_assembler_link "${CMAKE_CURRENT_BINARY_DIR}/assembler-linked/rxfnsl-rxas-assemble.rxbin")
set(_assembler_publish "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas-assemble.rxbin")
set(_assembler_control_text "")
foreach(_module IN LISTS _assembler_modules)
  string(APPEND _assembler_control_text "INPUT ${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin\n")
endforeach()
foreach(_module IN LISTS _assembler_modules)
  string(APPEND _assembler_control_text "INCLUDE ${_module}\n")
endforeach()
string(APPEND _assembler_control_text "PRESERVE INLINE\nOUTPUT ${CMAKE_CURRENT_BINARY_DIR}/assembler-linked/rxfnsl-rxas-assemble\n")
file(GENERATE OUTPUT "${_assembler_control}" CONTENT "${_assembler_control_text}")
crexx_add_fixture_command(OUTPUT "${_assembler_link}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/assembler-linked"
  COMMAND $<TARGET_FILE:rxlink> -c "${_assembler_control}"
  DEPENDS rxlink ${_assembler_bins} "${_assembler_control}" VERBATIM)
add_custom_command(OUTPUT "${_assembler_publish}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/publish"
  COMMAND ${CMAKE_COMMAND} -E copy "${_assembler_link}" "${CMAKE_CURRENT_BINARY_DIR}/publish/assembler.rxbin.tmp"
  COMMAND ${CMAKE_COMMAND} -E rename "${CMAKE_CURRENT_BINARY_DIR}/publish/assembler.rxbin.tmp" "${_assembler_publish}"
  DEPENDS "${_assembler_link}" VERBATIM)
add_custom_target(rxfnsl_rxas_assemble ALL DEPENDS "${_assembler_publish}")
add_dependencies(rxfnsl_rxas_assemble llrxbin_codec_runtime_package)
crexx_install_bytecode(rxfnsl_rxas_assemble "${_assembler_publish}")

if(BUILD_TESTING)
  add_executable(test_llrxbin_codec native/test_rxbin_codec.c)
  target_include_directories(test_llrxbin_codec PRIVATE "${CMAKE_SOURCE_DIR}/binutils")
  target_link_libraries(test_llrxbin_codec PRIVATE rxbin)
  add_test(NAME llrxbin_codec_records COMMAND test_llrxbin_codec)
  set_tests_properties(llrxbin_codec_records PROPERTIES
    TIMEOUT 30 LABELS "unit;level-l;rxbin;native;ownership")
  crexx_register_test_prep_targets(TESTS llrxbin_codec_records TARGETS test_llrxbin_codec)
  crexx_schedule_directory_qa_tier_finalization()
endif()
