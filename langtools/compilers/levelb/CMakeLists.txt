cmake_minimum_required(VERSION 3.24)
include("${CMAKE_SOURCE_DIR}/cmake/CrexxPackExecutable.cmake")

if(CREXX_BOOTSTRAP_PRODUCERS)
  # Seed the language compiler and the small public command independently.
  set(_llb_seed_spec "${CMAKE_CURRENT_SOURCE_DIR}/levelb.rxl")
  set_property(DIRECTORY APPEND PROPERTY ADDITIONAL_CLEAN_FILES
    "${CMAKE_CURRENT_BINARY_DIR}/llbgrammar.rxas.lexer"
    "${CMAKE_CURRENT_BINARY_DIR}/llbgrammar.rxas.lexer.manifest"
    "${CMAKE_CURRENT_BINARY_DIR}/llbgrammar.rxas.lexer.lock")
  set(_llb_seed_stamp "${CMAKE_CURRENT_BINARY_DIR}/llbgrammar.generation.qa-output")
  set(_llb_seed_gen_args
    -DLEVEL_L_VM=$<TARGET_FILE:${_ll_vm}>
    -DLEVEL_L_BYTECODE=${_ll_root}/L2/rxlang-linked.rxbin
    -DSPEC=${_llb_seed_spec}
    -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/llbgrammar.rxas
    -DFORMAT=rxas
    -DLEXER_WORKERS=${CREXX_LEVEL_L_LEXER_WORKERS}
    -DGENERATOR_LIMITS=dfa.states=16384
    -DREUSE_LEXER=ON)
  crexx_add_fixture_command(OUTPUT "${_llb_seed_stamp}"
    BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/llbgrammar.rxas"
    COMMAND ${CMAKE_COMMAND} ${_llb_seed_gen_args}
      -P "${CMAKE_SOURCE_DIR}/langtools/cmake/generate.cmake"
    COMMAND ${CMAKE_COMMAND} -E touch "${_llb_seed_stamp}"
    DEPENDS ${_ll_vm} rxlang_bootstrap "${_ll_root}/L2/rxlang-linked.rxbin"
      "${_llb_seed_spec}" "${CMAKE_SOURCE_DIR}/langtools/cmake/generate.cmake"
    VERBATIM)
  add_custom_target(llb_seed_grammar_source DEPENDS "${_llb_seed_stamp}")
  crexx_add_fixture_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/llbgrammar.rxbin"
    COMMAND $<TARGET_FILE:rxas> ${_ll_flags} "${CMAKE_CURRENT_BINARY_DIR}/llbgrammar"
    DEPENDS rxas llb_seed_grammar_source "${CMAKE_CURRENT_BINARY_DIR}/llbgrammar.rxas"
    VERBATIM)
  add_custom_target(llb_seed_llbgrammar_module
    DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/llbgrammar.rxbin")

  function(_llb_seed_compile NAME SOURCE)
    set(_files ${ARGN})
    set(_producers)
    foreach(_file IN LISTS _files)
      get_filename_component(_in_name "${_file}" NAME_WE)
      if(TARGET llb_seed_${_in_name}_module AND
         _file STREQUAL "${CMAKE_CURRENT_BINARY_DIR}/${_in_name}.rxbin")
        list(APPEND _producers llb_seed_${_in_name}_module)
      elseif(_file STREQUAL "${_stage_bin}/library.rxbin")
        list(APPEND _producers ${_stage_prefix}library)
      elseif(_file STREQUAL "${_stage_bin}/rxfnsl.rxbin")
        list(APPEND _producers ${_stage_prefix}rxfnsl)
      elseif(_file STREQUAL "${_stage_bin}/rxfnsl-rxas.rxbin")
        list(APPEND _producers ${_stage_prefix}rxfnsl_rxas)
      elseif(_file STREQUAL "${_stage_bin}/rxfnsl-analysis.rxbin")
        list(APPEND _producers ${_stage_prefix}rxfnsl_analysis)
      elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/langtools/common/llfileoutput.rxbin")
        list(APPEND _producers llfileoutput)
      elseif(_file STREQUAL "${_seed_fs_import}")
        list(APPEND _producers ${_seed_fs})
      endif()
    endforeach()
    list(REMOVE_DUPLICATES _producers)
    string(MAKE_C_IDENTIFIER "llb_seed_${NAME}" _key)
    crexx_add_import_root(${_key}_imports
      DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/imports-${NAME}"
      OUTPUT_VARIABLE _imports
      FILES ${_files}
      DEPENDS ${_files} ${_producers})
    set(_source_deps "${SOURCE}")
    if(SOURCE STREQUAL "${CMAKE_BINARY_DIR}/langtools/common/llcoredecl.crexx")
      list(PREPEND _source_deps llcoredecl_source)
    endif()
    crexx_add_fixture_command(
      OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${NAME}.rxbin"
      BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/${NAME}.rxas"
      COMMAND $<TARGET_FILE:rxc-b> ${_ll_flags} -x --no-exe-import
        -i "${CMAKE_CURRENT_BINARY_DIR}/imports-${NAME}"
        -o "${CMAKE_CURRENT_BINARY_DIR}/${NAME}"
        "${SOURCE}"
      COMMAND $<TARGET_FILE:rxas> ${_ll_flags} "${CMAKE_CURRENT_BINARY_DIR}/${NAME}"
      DEPENDS rxc-b rxas ${_key}_imports ${_imports} ${_source_deps}
      VERBATIM)
    add_custom_target(llb_seed_${NAME}_module
      DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/${NAME}.rxbin")
  endfunction()

  set(_s0_base "${_stage_bin}/library.rxbin" "${_stage_bin}/rxfnsl.rxbin")
  set(_s0_rxas "${_stage_bin}/rxfnsl-rxas.rxbin")
  set(_s0_analysis "${_stage_bin}/rxfnsl-analysis.rxbin")
  set(_s0_io "${CMAKE_BINARY_DIR}/langtools/common/llfileoutput.rxbin")

  _llb_seed_compile(llcoredecl "${CMAKE_BINARY_DIR}/langtools/common/llcoredecl.crexx"
    "${_stage_bin}/library.rxbin")
  _llb_seed_compile(llrxastext "${CMAKE_SOURCE_DIR}/langtools/common/llrxastext.crexx"
    ${_s0_base})
  _llb_seed_compile(llbinmeta "${CMAKE_SOURCE_DIR}/langtools/common/llbinmeta.crexx"
    ${_s0_base})
  _llb_seed_compile(llscalar "${CMAKE_SOURCE_DIR}/langtools/compilers/common/llscalar.crexx"
    ${_s0_base})
  _llb_seed_compile(llsrcmap "${CMAKE_SOURCE_DIR}/langtools/compilers/common/llsrcmap.crexx"
    ${_s0_base})

  _llb_seed_compile(llsymbols "${CMAKE_SOURCE_DIR}/langtools/compilers/common/llsymbols.crexx"
    ${_s0_base} "${_seed_fs_import}"
    "${CMAKE_CURRENT_BINARY_DIR}/llbinmeta.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llcoredecl.rxbin")
  _llb_seed_compile(llbfront "${CMAKE_CURRENT_SOURCE_DIR}/llbfront.crexx"
    ${_s0_base} "${_s0_rxas}" "${_seed_fs_import}"
    "${CMAKE_CURRENT_BINARY_DIR}/llbgrammar.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llsymbols.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llbinmeta.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llrxastext.rxbin")
  _llb_seed_compile(llbemit "${CMAKE_CURRENT_SOURCE_DIR}/llbemit.crexx"
    ${_s0_base} "${_s0_rxas}" "${_s0_analysis}"
    "${CMAKE_CURRENT_BINARY_DIR}/llrxastext.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llsrcmap.rxbin")
  _llb_seed_compile(llbir "${CMAKE_CURRENT_SOURCE_DIR}/llbir.crexx"
    ${_s0_base} "${_s0_rxas}" "${_s0_analysis}"
    "${CMAKE_CURRENT_BINARY_DIR}/llbfront.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llbemit.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llscalar.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llsrcmap.rxbin")
  _llb_seed_compile(llbbody "${CMAKE_CURRENT_SOURCE_DIR}/llbbody.crexx"
    ${_s0_base} "${_s0_rxas}"
    "${CMAKE_CURRENT_BINARY_DIR}/llcoredecl.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llscalar.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llbfront.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llbir.rxbin")
  _llb_seed_compile(llcompile "${CMAKE_SOURCE_DIR}/langtools/compilers/common/llcompile.crexx"
    ${_s0_base}
    "${CMAKE_CURRENT_BINARY_DIR}/llsrcmap.rxbin")
  _llb_seed_compile(llbcompiler "${CMAKE_CURRENT_SOURCE_DIR}/llbcompiler.crexx"
    ${_s0_base}
    "${CMAKE_CURRENT_BINARY_DIR}/llsrcmap.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llcompile.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llbfront.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llbir.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llbbody.rxbin")
  _llb_seed_compile(llprojdeps "${CMAKE_SOURCE_DIR}/langtools/compilers/common/llprojdeps.crexx"
    ${_s0_base})
  _llb_seed_compile(llprojectcli "${CMAKE_SOURCE_DIR}/langtools/compilers/common/llprojectcli.crexx"
    ${_s0_base} "${_s0_io}" "${_seed_fs_import}"
    "${CMAKE_CURRENT_BINARY_DIR}/llprojdeps.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llcompile.rxbin")
  _llb_seed_compile(llbcompilecli "${CMAKE_CURRENT_SOURCE_DIR}/llbcompilecli.crexx"
    ${_s0_base}
    "${CMAKE_CURRENT_BINARY_DIR}/llcompile.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llbcompiler.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llprojectcli.rxbin")
  _llb_seed_compile(rxc-b "${CMAKE_CURRENT_SOURCE_DIR}/rxc-b.crexx"
    "${_stage_bin}/library.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llbcompilecli.rxbin")
  set(_llb_seed_closure
    "${CMAKE_CURRENT_BINARY_DIR}/llprojdeps.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llprojectcli.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llbcompilecli.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llbcompiler.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llcompile.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llbbody.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llbir.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llbemit.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llbfront.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llsymbols.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llbgrammar.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llsrcmap.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llscalar.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llcoredecl.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llbinmeta.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llrxastext.rxbin"
    "${_s0_io}"
    "${_s0_analysis}"
    "${_s0_rxas}"
    "${_stage_bin}/rxfnsl.rxbin"
    "${_stage_bin}/library.rxbin")
  set(_llb_seed_targets
    llb_seed_llprojectcli_module llb_seed_llprojdeps_module
    llb_seed_llbcompilecli_module llb_seed_llbcompiler_module llb_seed_llcompile_module
    llb_seed_llbbody_module llb_seed_llbir_module llb_seed_llbemit_module
    llb_seed_llbfront_module llb_seed_llsymbols_module llb_seed_llbgrammar_module
    llb_seed_llsrcmap_module llb_seed_llscalar_module
    llb_seed_llcoredecl_module llb_seed_llbinmeta_module llb_seed_llrxastext_module
    llfileoutput ${_stage_prefix}rxfnsl_analysis ${_stage_prefix}rxfnsl_rxas
    ${_stage_prefix}rxfnsl ${_stage_prefix}library)

  crexx_add_fixture_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/rxc-b-linked.rxbin"
    COMMAND $<TARGET_FILE:rxlink> -s --no-inline --gc-procs
      -o "${CMAKE_CURRENT_BINARY_DIR}/rxc-b-linked"
      "${CMAKE_CURRENT_BINARY_DIR}/rxc-b.rxbin" ${_llb_seed_closure}
    DEPENDS rxlink llb_seed_rxc-b_module "${CMAKE_CURRENT_BINARY_DIR}/rxc-b.rxbin"
      ${_llb_seed_closure} ${_llb_seed_targets}
    VERBATIM)
  add_custom_target(rxc_b_bytecode DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/rxc-b-linked.rxbin")
  add_custom_target(llcompiler_llrxc-b_opt DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/rxc-b-linked.rxbin")
  add_dependencies(llcompiler_llrxc-b_opt rxc_b_bytecode)

  crexx_add_packed_executable(rxc-b
    FORGE_BY_DEFAULT
    NO_GC_PROCS
    IMAGE_STEM "${CMAKE_CURRENT_BINARY_DIR}/rxc-b-linked"
    STEM "${CMAKE_CURRENT_BINARY_DIR}/rxc-b-launcher")
  add_dependencies(rxc-b rxc_b_bytecode)
  set_target_properties(rxc-b PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
  configure_linker_for_static_lib(rxc-b fs)
  target_link_libraries(rxc-b rxvml rxpashim)
  crexx_install_targets(rxc-b)
  add_executable(llrxc-b ALIAS rxc-b)

  set(_rxc_seed_closure
    "${CMAKE_CURRENT_BINARY_DIR}/llprojectcli.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llprojdeps.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llcompile.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/llsrcmap.rxbin"
    "${_s0_io}"
    "${_stage_bin}/rxfnsl.rxbin"
    "${_stage_bin}/library.rxbin")
  _llb_seed_compile(rxc "${CMAKE_CURRENT_SOURCE_DIR}/rxc.crexx"
    ${_s0_base} "${_seed_fs_import}" "${CMAKE_CURRENT_BINARY_DIR}/llprojectcli.rxbin")
  crexx_add_fixture_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/rxc-linked.rxbin"
    COMMAND $<TARGET_FILE:rxlink> -s --no-inline --gc-procs
      -o "${CMAKE_CURRENT_BINARY_DIR}/rxc-linked"
      "${CMAKE_CURRENT_BINARY_DIR}/rxc.rxbin" ${_rxc_seed_closure}
    DEPENDS rxlink llb_seed_rxc_module llb_seed_llprojectcli_module llb_seed_llprojdeps_module
      llb_seed_llcompile_module llb_seed_llsrcmap_module llfileoutput
      ${_stage_prefix}rxfnsl ${_stage_prefix}library
      "${CMAKE_CURRENT_BINARY_DIR}/rxc.rxbin" ${_rxc_seed_closure}
    VERBATIM)
  add_custom_target(rxc_bytecode DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/rxc-linked.rxbin")
  crexx_add_packed_executable(rxc NO_GC_PROCS
    IMAGE_STEM "${CMAKE_CURRENT_BINARY_DIR}/rxc-linked"
    STEM "${CMAKE_CURRENT_BINARY_DIR}/rxc-launcher")
  add_dependencies(rxc rxc_bytecode rxc-b rxc-g rxc-c)
  configure_linker_for_static_lib(rxc fs)
  target_link_libraries(rxc rxvml rxpashim)
  crexx_install_targets(rxc)

  return()
endif()

# Product-stage reusable Level B compiler service (bin/llbcompiler.rxbin) and
# pure-Rexx promoted smoke/closure checks, built by Stage-1 bin/rxc-b + bin/rxas.
if(BUILD_TESTING)
  include("${CMAKE_SOURCE_DIR}/cmake/CrexxTestModes.cmake")
  include("${CMAKE_SOURCE_DIR}/cmake/CrexxSmokeTests.cmake")
  crexx_schedule_directory_qa_tier_finalization()
endif()

set(_llb_base "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin")
set(_llb_infrastructure "${CMAKE_BINARY_DIR}/bin/rxfnsl-analysis.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas.rxbin")
set(_llb_text "${CMAKE_BINARY_DIR}/langtools/common/llrxastext.rxbin"
  "${CMAKE_BINARY_DIR}/langtools/common/llbinmeta.rxbin"
  "${CMAKE_BINARY_DIR}/langtools/common/llcoredecl.rxbin")
set(_llb_front "${CMAKE_CURRENT_BINARY_DIR}/frontends")
file(MAKE_DIRECTORY "${_llb_front}")

set(_llb_spec "${CMAKE_CURRENT_SOURCE_DIR}/levelb.rxl")
if(TARGET llb_seed_grammar_source)
  crexx_add_tool_command(OUTPUT "${_llb_front}/llbgrammar.rxbin"
    BYPRODUCTS "${_llb_front}/llbgrammar.rxas"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${CMAKE_BINARY_DIR}/langtools/stage1-levelb/llbgrammar.rxas"
      "${_llb_front}/llbgrammar.rxas"
    COMMAND $<TARGET_FILE:rxas> "${_llb_front}/llbgrammar"
    DEPENDS rxas llb_seed_grammar_source
      "${CMAKE_BINARY_DIR}/langtools/stage1-levelb/llbgrammar.rxas"
    VERBATIM)
else()
  set_property(DIRECTORY APPEND PROPERTY ADDITIONAL_CLEAN_FILES
    "${_llb_front}/llbgrammar.rxas.lexer"
    "${_llb_front}/llbgrammar.rxas.lexer.manifest"
    "${_llb_front}/llbgrammar.rxas.lexer.lock")
  crexx_add_tool_command(OUTPUT "${_llb_front}/llbgrammar.rxbin"
    COMMAND ${CMAKE_COMMAND} -DLEVEL_L=$<TARGET_FILE:rxlang> -DSPEC=${_llb_spec}
      -DOUTPUT=${_llb_front}/llbgrammar.rxas -DFORMAT=rxas
      -DLEXER_WORKERS=${CREXX_LEVEL_L_LEXER_WORKERS}
      -DGENERATOR_LIMITS=dfa.states=16384 -DREUSE_LEXER=ON
      -P "${CMAKE_SOURCE_DIR}/langtools/cmake/generate.cmake"
    COMMAND $<TARGET_FILE:rxas> "${_llb_front}/llbgrammar"
    DEPENDS rxlang rxas "${_llb_spec}" "${CMAKE_SOURCE_DIR}/langtools/cmake/generate.cmake"
    VERBATIM)
endif()
add_custom_target(llcompiler_b_grammar DEPENDS "${_llb_front}/llbgrammar.rxbin")

function(_llb_compile NAME SOURCE DIRECTORY)
  set(_files ${ARGN})
  set(_producers)
  foreach(_file IN LISTS _files)
    get_filename_component(_in_dir "${_file}" DIRECTORY)
    get_filename_component(_in_name "${_file}" NAME_WE)
    string(MAKE_C_IDENTIFIER "${_in_dir}_${_in_name}" _in_key)
    if(TARGET ${_in_key}_module)
      list(APPEND _producers ${_in_key}_module)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/bin/library.rxbin")
      list(APPEND _producers library)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin")
      list(APPEND _producers rxfnsl)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/bin/rxfnsl-analysis.rxbin")
      list(APPEND _producers rxfnsl_analysis)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas.rxbin")
      list(APPEND _producers rxfnsl_rxas)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/langtools/common/llrxastext.rxbin")
      list(APPEND _producers llrxastext)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/langtools/common/llbinmeta.rxbin")
      list(APPEND _producers llbinmeta)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/langtools/common/llcoredecl.rxbin")
      list(APPEND _producers llcoredecl)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/langtools/common/llfileoutput.rxbin")
      list(APPEND _producers llfileoutput)
    elseif(CREXX_RXBIN_HOST AND _file STREQUAL "${_seed_fs_import}")
      list(APPEND _producers ${_seed_fs})
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin")
      list(APPEND _producers fs)
    elseif(_file STREQUAL "${_llb_front}/llbgrammar.rxbin")
      list(APPEND _producers llcompiler_b_grammar)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/bin/llbcompiler.rxbin")
      list(APPEND _producers llbcompiler)
    endif()
  endforeach()
  list(REMOVE_DUPLICATES _producers)
  file(MAKE_DIRECTORY "${DIRECTORY}")
  string(MAKE_C_IDENTIFIER "${DIRECTORY}_${NAME}" _key)
  crexx_add_import_root(${_key}_imports DIRECTORY "${DIRECTORY}/imports-${NAME}"
    OUTPUT_VARIABLE _imports FILES ${_files} DEPENDS ${_files} ${_producers})
  crexx_add_tool_command(OUTPUT "${DIRECTORY}/${NAME}.rxbin" "${DIRECTORY}/${NAME}.rxas"
    COMMAND $<TARGET_FILE:rxc-b> -x --no-exe-import -i "${DIRECTORY}/imports-${NAME}"
      -o "${DIRECTORY}/${NAME}" "${SOURCE}"
    COMMAND $<TARGET_FILE:rxas> "${DIRECTORY}/${NAME}"
    DEPENDS rxc-b rxas ${_key}_imports ${_imports} "${SOURCE}"
    VERBATIM)
  add_custom_target(${_key}_module DEPENDS "${DIRECTORY}/${NAME}.rxbin" "${DIRECTORY}/${NAME}.rxas")
  set(_llb_compiled_target ${_key}_module PARENT_SCOPE)
endfunction()

set(_common "${CMAKE_BINARY_DIR}/langtools/compilers/common/opt")
set(_langdir "${CMAKE_CURRENT_BINARY_DIR}/opt")
file(MAKE_DIRECTORY "${_langdir}")

set(_host
  "${_common}/llscalar.rxbin"
  "${_common}/llsrcmap.rxbin"
  "${_common}/llsymbols.rxbin"
  "${_common}/llcompile.rxbin"
  ${_llb_text}
  ${_llb_infrastructure}
  "${_llb_front}/llbgrammar.rxbin")

set(_llb_service_prep llcompiler_b_grammar llcoredecl
  llcomp_common_llscalar_opt llcomp_common_llsrcmap_opt
  llcomp_common_llsymbols_opt llcomp_common_llcompile_opt)
foreach(_part front emit ir body)
  set(_module "llb${_part}")
  set(_native_imports)
  if(CREXX_RXBIN_HOST AND _part STREQUAL "front")
    set(_native_imports "${_seed_fs_import}")
  elseif(_part STREQUAL "front")
    set(_native_imports "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin")
  endif()
  _llb_compile(${_module} "${CMAKE_CURRENT_SOURCE_DIR}/${_module}.crexx" "${_langdir}"
    ${_llb_base} ${_host} ${_native_imports})
  list(APPEND _llb_service_prep ${_llb_compiled_target})
  list(APPEND _host "${_langdir}/${_module}.rxbin")
endforeach()

_llb_compile(llbcompiler "${CMAKE_CURRENT_SOURCE_DIR}/llbcompiler.crexx" "${_langdir}"
  ${_llb_base} ${_host})
set(_service_target ${_llb_compiled_target})
list(APPEND _llb_service_prep ${_service_target})
list(APPEND _host "${_langdir}/llbcompiler.rxbin")

set(_service_ctl "")
foreach(_file IN LISTS _host)
  get_filename_component(_name "${_file}" NAME_WE)
  string(APPEND _service_ctl "INPUT ${_file}\n")
  set(_selectors "${_name}")
  if(_name STREQUAL "rxfnsl-analysis")
    get_property(_selectors GLOBAL PROPERTY RXFNSL_ANALYSIS_SELECTORS)
  elseif(_name STREQUAL "rxfnsl-rxas")
    get_property(_selectors GLOBAL PROPERTY RXFNSL_RXAS_SELECTORS)
  endif()
  foreach(_selector IN LISTS _selectors)
    string(APPEND _service_ctl "INCLUDE ${_selector}\n")
  endforeach()
endforeach()
string(APPEND _service_ctl "PRESERVE INLINE\nOUTPUT ${CMAKE_BINARY_DIR}/bin/llbcompiler\n")
file(GENERATE OUTPUT "${_langdir}/service.ctl" CONTENT "${_service_ctl}")
crexx_add_fixture_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/llbcompiler.rxbin"
  COMMAND $<TARGET_FILE:rxlink> -c "${_langdir}/service.ctl"
  DEPENDS rxlink ${_service_target} ${_host} "${_langdir}/service.ctl"
  VERBATIM)
add_custom_target(llbcompiler ALL DEPENDS "${CMAKE_BINARY_DIR}/bin/llbcompiler.rxbin")
add_custom_target(llbcompiler_service_prep DEPENDS ${_llb_service_prep})
crexx_install_bytecode(llbcompiler "${CMAKE_BINARY_DIR}/bin/llbcompiler.rxbin")

if(BUILD_TESTING AND TARGET rxbvm)
  set(_llb_test_dir "${CMAKE_CURRENT_BINARY_DIR}/tests")
  file(MAKE_DIRECTORY "${_llb_test_dir}")
  set(_llb_test_inputs
    ${_llb_base}
    "${CMAKE_BINARY_DIR}/langtools/compilers/common/tests/bg_test_harness.rxbin"
    "${CMAKE_BINARY_DIR}/bin/llbcompiler.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin")
  _llb_compile(check_levelb_promoted
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_levelb_promoted.crexx"
    "${_llb_test_dir}" ${_llb_test_inputs})
  set(_llb_test_link_inputs ${_llb_test_inputs})
  list(FILTER _llb_test_link_inputs INCLUDE REGEX "\\.rxbin$")
  add_custom_target(levelb_promoted_test_image
    DEPENDS ${_llb_compiled_target} llcomp_common_bg_test_harness_opt llbcompiler library rxfnsl)

  foreach(_vm rxbvm rxtvm)
    if(TARGET ${_vm})
      set(_tname "levelb_promoted_smoke_${_vm}")
      add_test(NAME ${_tname}
        COMMAND $<TARGET_FILE:${_vm}> --no-autoload
          "${_llb_test_dir}/check_levelb_promoted.rxbin"
          ${_llb_test_link_inputs}
          $<TARGET_FILE:fs> -a
          --bin "${CMAKE_BINARY_DIR}/bin"
          --vm "$<TARGET_FILE:${_vm}>"
          --work "${_llb_test_dir}/work-${_vm}")
      set_tests_properties(${_tname} PROPERTIES
        PASS_REGULAR_EXPRESSION "LEVELB_PROMOTED[|]checks=[0-9]+[|]failures=0"
        FAIL_REGULAR_EXPRESSION "FAIL[|]|PANIC:"
        TIMEOUT 0
        LABELS "level-l;levelb;compiler;smoke")
      crexx_label_smoke_tests(${_tname}
        PREP_TARGETS levelb_promoted_test_image rxc-boot rxc-b rxc llbcompiler rxas rxlink
          library rxfnsl rxfnsl_analysis rxfnsl_rxas fs ${_vm})
    endif()
  endforeach()

  add_test(NAME levelb_product_inventory
    COMMAND ${CMAKE_COMMAND}
      -DBUILD=${CMAKE_BINARY_DIR}
      -DSUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
      -DLANGUAGES=b
      -P "${CMAKE_SOURCE_DIR}/langtools/tests/check-products.cmake")
  set_tests_properties(levelb_product_inventory PROPERTIES
    PASS_REGULAR_EXPRESSION "LEVEL_L_PRODUCTS[|]PASS"
    TIMEOUT 0
    LABELS "level-l;levelb;compiler;smoke")
  crexx_label_smoke_tests(levelb_product_inventory
    PREP_TARGETS rxc-b rxc llbcompiler
      rxfnsl rxfnsl_analysis rxfnsl_rxas rxfnsl_rxas_assemble rxfnsl_execute
      rxlang rxlanglib rxlink rxas rxdas crexx-contract llrxastext llfileoutput llbinmeta llcoredecl)

  add_test(NAME levelb_package_closures
    COMMAND ${CMAKE_COMMAND}
      -DROOT=${CMAKE_SOURCE_DIR}
      -DBUILD=${CMAKE_BINARY_DIR}
      "-DSEED_FS_IMPORT=$<TARGET_PROPERTY:llpublish_imports,CREXX_SEED_FS_IMPORT>"
      "-DPROJECTOR=$<$<TARGET_EXISTS:crexx-import-image>:$<TARGET_FILE:crexx-import-image>>"
      -DCONFIG=$<CONFIG>
      -DLANGUAGES=b
      -P "${CMAKE_SOURCE_DIR}/langtools/tests/check_package_closures.cmake")
  set_tests_properties(levelb_package_closures PROPERTIES
    PASS_REGULAR_EXPRESSION "LEVEL_L_PACKAGE_CLOSURES[|]PASS"
    TIMEOUT 0
    LABELS "level-l;levelb;compiler;smoke")
  crexx_label_smoke_tests(levelb_package_closures
    PREP_TARGETS llbcompiler ${_llb_service_prep}
      rxfnsl rxfnsl_core_imports
      rxfnsl_analysis rxfnsl_analysis_members rxfnsl_analysis_imports
      rxfnsl_rxas rxfnsl_rxas_members rxfnsl_rxas_imports
      rxfnsl_rxas_assemble rxfnsl_assemble_members rxfnsl_assemble_imports
      rxfnsl_execute rxfnsl_execute_members rxfnsl_execute_imports
      levell_base_imports llrxastext_imports llfileoutput_imports llbinmeta_imports llcoredecl_imports
      llrxlink_imports crexx-import-image)
endif()
