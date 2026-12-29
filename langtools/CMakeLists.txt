cmake_minimum_required(VERSION 3.24)
if(CREXX_DISTRIBUTION_ROOT)
  include("${CMAKE_SOURCE_DIR}/cmake/CrexxDistributionTools.cmake")
  return()
endif()
set(CREXX_LEVEL_L_LEXER_WORKERS "0" CACHE STRING
  "Level L lexer shards: 0 serial, or 1/2/4/8 real local task workers")
set_property(CACHE CREXX_LEVEL_L_LEXER_WORKERS PROPERTY STRINGS 0 1 2 4 8)
if(NOT CREXX_LEVEL_L_LEXER_WORKERS MATCHES "^(0|1|2|4|8)$")
  message(FATAL_ERROR "CREXX_LEVEL_L_LEXER_WORKERS must be 0, 1, 2, 4 or 8")
endif()
set(_ll_flags)
if(CREXX_LEVEL_L_NOOPT)
  list(APPEND _ll_flags -n)
endif()
# Only Stage 1 tools import the private bootstrap packages. The standalone
# generator receives an explicit set of inputs in its own ordinary bin/.
if(CREXX_LEVEL_L_STANDALONE)
  set(_stage_bin "${CMAKE_BINARY_DIR}/bin")
  set(_stage_prefix "")
else()
  set(CREXX_BOOTSTRAP_PRODUCERS ON)
  set(_stage_bin "${CMAKE_BINARY_DIR}/stage0/bin")
  set(_stage_prefix seed_)
endif()
# No dependency on rxvme (which embeds Level G), compiler exits, or classlib.
if(CMAKE_CROSSCOMPILING)
  message(FATAL_ERROR "Level L bootstrap requires a native host-tools build. Cross-target bootstrap is not yet qualified; do not execute target tools during generation.")
endif()
if(TARGET rxtvm)
  set(_ll_vm rxtvm)
else()
  set(_ll_vm rxbvm)
endif()
set(_ll_root "${CMAKE_CURRENT_BINARY_DIR}/bootstrap")
set(_ll_spec "${CMAKE_CURRENT_SOURCE_DIR}/grammar/levell.levell")
set(_ll_front "${CMAKE_CURRENT_SOURCE_DIR}/rexx/llfront.crexx")
set(_ll_seed "${CMAKE_CURRENT_SOURCE_DIR}/bootstrap/seed-reader.inc")
set(_ll_prepare "${CMAKE_CURRENT_SOURCE_DIR}/bootstrap/prepare-front.cmake")
crexx_add_import_root(levell_base_imports
  DIRECTORY "${_ll_root}/imports"
  OUTPUT_VARIABLE _ll_imports
  FILES "${_stage_bin}/library.rxbin" "${_stage_bin}/rxfnsl.rxbin"
  DEPENDS ${_stage_prefix}library ${_stage_prefix}rxfnsl)
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/GeneratorStamp.cmake")
foreach(stage RANGE 0 2)
  set(dir "${_ll_root}/L${stage}")
  file(MAKE_DIRECTORY "${dir}/source")
  set(syntax)
  set(_ll_front_imports "${_ll_root}/imports")
  set(_ll_syntax_import_files)
  set(_ll_syntax_import_target)
  set(_ll_syntax_source_target)
  set(seed OFF)
  if(stage EQUAL 0)
    set(seed ON)
  else()
    math(EXPR previous "${stage} - 1")
    set(_syntax_generate_args
      -DLEVEL_L_VM=$<TARGET_FILE:${_ll_vm}>
      -DLEVEL_L_BYTECODE=${_ll_root}/L${previous}/rxlang-linked.rxbin
      -DSPEC=${_ll_spec} -DOUTPUT=${dir}/llsyntax.rxas -DFORMAT=rxas
      -DLEXER_WORKERS=${CREXX_LEVEL_L_LEXER_WORKERS})
    # The existing audited marker suffix keeps generated RXAS and its success
    # boundary together when runtime QA borrows ordinary producer outputs.
    set(_syntax_stamp "${dir}/llsyntax.generation.qa-output")
    crexx_add_fixture_command(OUTPUT "${_syntax_stamp}"
      BYPRODUCTS "${dir}/llsyntax.rxas"
      COMMAND ${CMAKE_COMMAND} ${_syntax_generate_args}
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/generate.cmake"
      COMMAND ${CMAKE_COMMAND} -E touch "${_syntax_stamp}"
      DEPENDS ${_ll_vm} "${_ll_root}/L${previous}/rxlang-linked.rxbin"
        "${_ll_spec}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/generate.cmake" VERBATIM)
    set(_ll_syntax_source_target levell_syntax_source_${stage})
    if(CMAKE_GENERATOR MATCHES "^Ninja")
      add_custom_target(${_ll_syntax_source_target} DEPENDS "${_syntax_stamp}")
    else()
      add_custom_target(${_ll_syntax_source_target}
        COMMAND ${CMAKE_COMMAND} ${_syntax_generate_args}
          -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ensure-generated.cmake"
        DEPENDS "${_syntax_stamp}" VERBATIM)
    endif()
    crexx_add_fixture_command(OUTPUT "${dir}/llsyntax.rxbin"
      COMMAND $<TARGET_FILE:rxas> ${_ll_flags} "${dir}/llsyntax"
      DEPENDS rxas ${_ll_syntax_source_target} "${dir}/llsyntax.rxas" VERBATIM)
    set(syntax "${dir}/llsyntax.rxbin")
    set(_ll_syntax_import_target levell_syntax_imports_${stage})
    crexx_add_import_root(${_ll_syntax_import_target}
      DIRECTORY "${dir}/syntax-imports"
      OUTPUT_VARIABLE _ll_syntax_import_files
      FILES "${syntax}"
      DEPENDS "${syntax}")
    add_dependencies(${_ll_syntax_import_target} ${_ll_syntax_source_target})
    string(APPEND _ll_front_imports ";${dir}/syntax-imports")
  endif()
  add_custom_command(OUTPUT "${dir}/source/llfront.crexx"
    COMMAND ${CMAKE_COMMAND} -DSOURCE=${_ll_front} -DSEED=${seed}
      -DSEED_SOURCE=${_ll_seed} -DOUTPUT=${dir}/source/llfront.crexx
      -P "${_ll_prepare}"
    DEPENDS "${_ll_front}" "${_ll_seed}" "${_ll_prepare}" VERBATIM)
  crexx_add_fixture_command(OUTPUT "${dir}/llfront.rxbin"
    COMMAND $<TARGET_FILE:rxc> ${_ll_flags} -x --no-exe-import
      -i "${_ll_front_imports}" -o "${dir}/llfront" "${dir}/source/llfront.crexx"
    COMMAND $<TARGET_FILE:rxas> ${_ll_flags} "${dir}/llfront"
    DEPENDS rxc rxas levell_base_imports ${_ll_imports}
      ${_ll_syntax_import_target} ${_ll_syntax_import_files} "${dir}/source/llfront.crexx"
    VERBATIM)
  # Never scan a directory containing an older linked driver for imports.
  # Its embedded metadata can shadow a changed frontend factory signature.
  crexx_add_import_root(levell_driver_imports_${stage}
    DIRECTORY "${dir}/driver-imports"
    OUTPUT_VARIABLE _ll_driver_import_files
    FILES "${dir}/llfront.rxbin" ${syntax}
    DEPENDS "${dir}/llfront.rxbin" ${syntax})
  crexx_add_fixture_command(OUTPUT "${dir}/llgenerate.rxbin"
    COMMAND $<TARGET_FILE:rxc> ${_ll_flags} -x --no-exe-import
      -i "${_ll_root}/imports;${dir}/driver-imports" -o "${dir}/llgenerate" "${_ll_prepared_generator}"
    COMMAND $<TARGET_FILE:rxas> ${_ll_flags} "${dir}/llgenerate"
    DEPENDS rxc rxas levell_generator_source levell_driver_imports_${stage} ${_ll_driver_import_files}
      ${_ll_imports} "${_ll_prepared_generator}" VERBATIM)
  crexx_add_import_root(levell_service_imports_${stage}
    DIRECTORY "${dir}/service-imports" OUTPUT_VARIABLE _ll_service_import_files
    FILES "${dir}/llgenerate.rxbin" DEPENDS "${dir}/llgenerate.rxbin")
  crexx_add_fixture_command(OUTPUT "${dir}/rxlang.rxbin"
    BYPRODUCTS "${dir}/rxlang.rxas"
    COMMAND $<TARGET_FILE:rxc> ${_ll_flags} -x --no-exe-import
      -i "${_ll_root}/imports;${dir}/driver-imports;${dir}/service-imports" -o "${dir}/rxlang" "${CMAKE_CURRENT_SOURCE_DIR}/rxlang.crexx"
    COMMAND $<TARGET_FILE:rxas> ${_ll_flags} "${dir}/rxlang"
    DEPENDS rxc rxas levell_service_imports_${stage} ${_ll_service_import_files}
      levell_driver_imports_${stage} ${_ll_driver_import_files} ${_ll_imports}
      "${CMAKE_CURRENT_SOURCE_DIR}/rxlang.crexx" VERBATIM)
  crexx_add_fixture_command(OUTPUT "${dir}/rxlang-linked.rxbin"
    COMMAND $<TARGET_FILE:rxlink> -s -o "${dir}/rxlang-linked" "${dir}/rxlang"
      "${dir}/llgenerate" "${dir}/llfront" ${syntax} "${_stage_bin}/rxfnsl" "${_stage_bin}/library"
    DEPENDS rxlink "${dir}/rxlang.rxbin" "${dir}/llgenerate.rxbin"
      "${dir}/llfront.rxbin" ${syntax} "${_stage_bin}/rxfnsl.rxbin"
      "${_stage_bin}/library.rxbin" VERBATIM)
endforeach()
add_custom_command(OUTPUT "${_ll_root}/verified.stamp"
  COMMAND ${CMAKE_COMMAND} -E compare_files "${_ll_root}/L1/llsyntax.rxas" "${_ll_root}/L2/llsyntax.rxas"
  COMMAND ${CMAKE_COMMAND} -E touch "${_ll_root}/verified.stamp"
  DEPENDS "${_ll_root}/L1/llsyntax.rxas" "${_ll_root}/L2/llsyntax.rxas"
    "${_ll_root}/L2/rxlang-linked.rxbin" VERBATIM)
add_custom_target(rxlang_bootstrap DEPENDS "${_ll_root}/verified.stamp")
# The callable specification compiler is a tool library, separate from the SDK.
set(_ll_control "${_ll_root}/library.ctl")
file(GENERATE OUTPUT "${_ll_control}" CONTENT
  "INPUT ${_ll_root}/L2/llfront.rxbin\nINPUT ${_ll_root}/L2/llsyntax.rxbin\nINPUT ${_ll_root}/L2/llgenerate.rxbin\nINCLUDE llfront\nINCLUDE llsyntax\nINCLUDE llgenerate\nPRESERVE INLINE\nOUTPUT ${CMAKE_BINARY_DIR}/bin/rxlanglib\n")
crexx_add_fixture_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/rxlanglib.rxbin"
  COMMAND $<TARGET_FILE:rxlink> -c "${_ll_control}"
  DEPENDS rxlink "${_ll_root}/verified.stamp" "${_ll_control}" VERBATIM)
add_custom_target(rxlanglib ALL DEPENDS "${CMAKE_BINARY_DIR}/bin/rxlanglib.rxbin")
# Keep the bootstrap's single owner before downstream Make consumers.
add_dependencies(rxlanglib rxlang_bootstrap)
if(NOT CREXX_LEVEL_L_STANDALONE)
  # rxc-boot reads declarations, while the seed linker runs the plugin.
  # A relocated host must be usable before any target provider is built.
  crexx_resolve_producer(_seed_fs fs)
  if(_seed_fs STREQUAL "crexx-host-fs")
    set(_seed_fs_import "${CMAKE_CURRENT_BINARY_DIR}/seed-contracts/rxfs.rxbin")
    add_custom_command(OUTPUT "${_seed_fs_import}"
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/seed-contracts"
      COMMAND "$<TARGET_FILE:crexx-host-rxpa-contract>" --rxbin --provider rxfs
        "$<TARGET_FILE:crexx-host-fs>" -o "${_seed_fs_import}"
      DEPENDS crexx-host-rxpa-contract crexx-host-fs
        "$<TARGET_FILE:crexx-host-rxpa-contract>" "$<TARGET_FILE:crexx-host-fs>"
      VERBATIM)
    add_custom_target(seed_fs_contract DEPENDS "${_seed_fs_import}")
    set(_seed_fs seed_fs_contract)
  else()
    set(_seed_fs_import "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin")
  endif()
  add_subdirectory(common)
  add_subdirectory(rxlink)
  add_subdirectory(rxas)
  include(cmake/RxbinTool.cmake)
  add_subdirectory(rxdas)
  add_subdirectory(contract)
  include("${CMAKE_SOURCE_DIR}/cmake/CrexxPackExecutable.cmake")
  crexx_add_packed_executable(rxlang
    IMAGE_STEM "${_ll_root}/L2/rxlang-linked"
    STEM "${CMAKE_CURRENT_BINARY_DIR}/rxlang"
    DEPENDS "${_ll_root}/verified.stamp")
  target_link_libraries(rxlang rxvml rxpashim)
  add_dependencies(rxlang rxlanglib)
  crexx_add_staged_subdirectory(compilers/levelb "${CMAKE_CURRENT_BINARY_DIR}/stage1-levelb")
endif()

if(UNIX AND NOT CREXX_LEVEL_L_STANDALONE)
  find_program(_ll_make NAMES gmake make)
  if(_ll_make)

    add_custom_target(rxlang_bootstrap_order_measure
      COMMAND ${qa_check_bootstrap_build}
        --source "${CMAKE_SOURCE_DIR}" --bin "${CMAKE_BINARY_DIR}/bin" --vm $<TARGET_FILE:rxbvm>
        --driver "${CREXX_QA_DRIVERS}/check_bootstrap_build/check_bootstrap_build.rxbin"
        --common "${CREXX_QA_DRIVERS}/qa_common/qa_common.rxbin"
        --cmake "${CMAKE_COMMAND}" --make "${_ll_make}"
      DEPENDS qa-driver-check_bootstrap_build VERBATIM)
    # Expanded stamp/order fixture: isolated Debug 32s. Source-only sanitizer
    # scheduling follows AGENTS.md. Tool stand-ins check ordering separately
    # from real-tool byte identity and execution.
    crexx_add_driver_test(rxlang_bootstrap_build_order check_bootstrap_build
        --source "${CMAKE_SOURCE_DIR}" --bin "${CMAKE_BINARY_DIR}/bin" --vm $<TARGET_FILE:rxbvm>
        --driver "${CREXX_QA_DRIVERS}/check_bootstrap_build/check_bootstrap_build.rxbin"
        --common "${CREXX_QA_DRIVERS}/qa_common/qa_common.rxbin"
        --cmake "${CMAKE_COMMAND}" --make "${_ll_make}")
    set_tests_properties(rxlang_bootstrap_build_order PROPERTIES
      PASS_REGULAR_EXPRESSION "LEVEL_L_BUILD_ORDER[|]PASS"
      RUN_SERIAL TRUE TIMEOUT 0 LABELS "level-l;cmake;optimizer-parity;comprehensive")
    if(NOT CREXX_QA_AUDIT_NATIVE_SOURCES)
      # Private stand-in build; account for its existing --parallel 8 workload.
      set_tests_properties(rxlang_bootstrap_build_order PROPERTIES RUN_SERIAL FALSE PROCESSORS 8)
    endif()
  endif()
endif()

unset(CREXX_BOOTSTRAP_PRODUCERS)
if(NOT CREXX_LEVEL_L_STANDALONE)
  add_subdirectory(compilers)
  if(BUILD_TESTING AND TARGET rxbvm)
    set(_ll_contract_dir "${CMAKE_CURRENT_BINARY_DIR}/contract-projection")
    file(MAKE_DIRECTORY "${_ll_contract_dir}")
    set(_ll_contract_inputs
      "${CMAKE_BINARY_DIR}/bin/library.rxbin"
      "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
      "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas.rxbin"
      "${CMAKE_BINARY_DIR}/langtools/common/llbinmeta.rxbin"
      "${CMAKE_BINARY_DIR}/langtools/common/llcoredecl.rxbin"
      "${CMAKE_BINARY_DIR}/langtools/compilers/common/opt/lltypedimports.rxbin")
    crexx_add_import_root(lltypedimports_projection_imports
      DIRECTORY "${_ll_contract_dir}/imports"
      OUTPUT_VARIABLE _ll_contract_staged
      FILES ${_ll_contract_inputs}
      DEPENDS library rxfnsl rxfnsl_rxas llbinmeta llcoredecl llcomp_common_lltypedimports_opt
        ${_ll_contract_inputs})
    set(_ll_contract_test "${_ll_contract_dir}/projection")
    crexx_add_fixture_command(OUTPUT "${_ll_contract_test}-linked.rxbin"
      COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
        -i "${_ll_contract_dir}/imports"
        -o "${_ll_contract_test}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/contract-projection.crexx"
      COMMAND $<TARGET_FILE:rxas> "${_ll_contract_test}"
      COMMAND $<TARGET_FILE:rxlink> -s -o "${_ll_contract_test}-linked"
        "${_ll_contract_test}" ${_ll_contract_inputs}
      DEPENDS rxc rxas rxlink lltypedimports_projection_imports ${_ll_contract_staged}
        ${_ll_contract_inputs} "${CMAKE_CURRENT_SOURCE_DIR}/tests/contract-projection.crexx"
      VERBATIM)
    add_custom_target(lltypedimports_test DEPENDS "${_ll_contract_test}-linked.rxbin")
    add_dependencies(lltypedimports_test fs _rxpa_objects)
    add_test(NAME lltypedimports_projection
      COMMAND $<TARGET_FILE:rxbvm> --no-autoload "${_ll_contract_test}-linked.rxbin"
        -a $<TARGET_FILE:fs> $<TARGET_FILE:_rxpa_objects> "${_ll_contract_dir}")
    set_tests_properties(lltypedimports_projection PROPERTIES
      PASS_REGULAR_EXPRESSION "CONTRACT_PROJECT[|]checks=[0-9]+[|]failures=0"
      FAIL_REGULAR_EXPRESSION "FAIL[|]|PANIC:"
      LABELS "level-l;metadata;rxpa;smoke"
      TIMEOUT 0
      CREXX_PREP_TARGETS "lltypedimports_test;fs;_rxpa_objects;rxbvm")
  endif()
  # Collect the projection image and its RXPA provider on Windows too.
  # Only the bootstrap build-order test above requires a Unix make.
  if(BUILD_TESTING)
    crexx_schedule_directory_qa_tier_finalization()
  endif()
  add_subdirectory(perf)
  add_subdirectory(examples)
  add_subdirectory(tests)
endif()

# The standalone graph produces bytecode without native product installation.
if(NOT CREXX_LEVEL_L_STANDALONE)
  crexx_install_targets(rxlang)
  crexx_install_bytecode(rxlanglib "${CMAKE_BINARY_DIR}/bin/rxlanglib.rxbin")
endif()
