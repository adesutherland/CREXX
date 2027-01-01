cmake_minimum_required(VERSION 3.24)
include("${CMAKE_SOURCE_DIR}/cmake/CrexxPackExecutable.cmake")
if(BUILD_TESTING)
  include("${CMAKE_SOURCE_DIR}/cmake/CrexxTestModes.cmake")
  include("${CMAKE_SOURCE_DIR}/cmake/CrexxSmokeTests.cmake")
  crexx_schedule_directory_qa_tier_finalization()
endif()

set(_llg_modes opt)
if(BUILD_TESTING)
  list(APPEND _llg_modes noopt)
endif()

set(_llg_base "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin")
set(_llg_infrastructure "${CMAKE_BINARY_DIR}/bin/rxfnsl-analysis.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas.rxbin")
set(_llg_text "${CMAKE_BINARY_DIR}/langtools/common/llrxastext.rxbin"
  "${CMAKE_BINARY_DIR}/langtools/common/llbinmeta.rxbin"
  "${CMAKE_BINARY_DIR}/langtools/common/llcoredecl.rxbin")
set(_llg_io "${CMAKE_BINARY_DIR}/langtools/common/llfileoutput.rxbin")
set(_llg_front "${CMAKE_CURRENT_BINARY_DIR}/frontends")
file(MAKE_DIRECTORY "${_llg_front}")

# Build-time generated Level G grammar (Level L LFP1 packed Unicode 17 XID DFA + LR(1) tables).
set(_llg_spec "${CMAKE_CURRENT_SOURCE_DIR}/levelg.rxl")
set_property(DIRECTORY APPEND PROPERTY ADDITIONAL_CLEAN_FILES
  "${_llg_front}/llggrammar.rxas.lexer"
  "${_llg_front}/llggrammar.rxas.lexer.manifest"
  "${_llg_front}/llggrammar.rxas.lexer.lock")
crexx_add_fixture_command(OUTPUT "${_llg_front}/llggrammar.rxbin"
  BYPRODUCTS "${_llg_front}/llggrammar.rxas"
  ${CREXX_GRAMMAR_POOL_ARGS}
  COMMAND ${CMAKE_COMMAND} -DLEVEL_L=$<TARGET_FILE:rxlang> -DSPEC=${_llg_spec}
    -DOUTPUT=${_llg_front}/llggrammar.rxas -DFORMAT=rxas
    -DLEXER_WORKERS=${CREXX_LEVEL_L_LEXER_WORKERS}
    -DGENERATOR_LIMITS=dfa.states=16384 -DREUSE_LEXER=ON
    -P "${CMAKE_SOURCE_DIR}/langtools/cmake/generate.cmake"
  COMMAND $<TARGET_FILE:rxas> "${_llg_front}/llggrammar"
  DEPENDS rxlang rxas "${_llg_spec}" "${CMAKE_SOURCE_DIR}/langtools/cmake/generate.cmake"
  VERBATIM)
add_custom_target(llcompiler_g_grammar DEPENDS "${_llg_front}/llggrammar.rxbin")

function(_llg_compile NAME SOURCE MODE DIRECTORY)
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
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/bin/rxfnsl-execute.rxbin")
      list(APPEND _producers rxfnsl_execute)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/bin/classlib.rxbin")
      list(APPEND _producers classlib)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/bin/rxunicode-core.rxbin")
      list(APPEND _producers rxunicode_core)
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
    elseif(_file STREQUAL "${_llg_front}/llggrammar.rxbin")
      list(APPEND _producers llcompiler_g_grammar)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/bin/llgcompiler.rxbin")
      list(APPEND _producers llgcompiler)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/bin/llgdynamic.rxbin")
      list(APPEND _producers llgdynamic)
    endif()
  endforeach()
  list(REMOVE_DUPLICATES _producers)
  file(MAKE_DIRECTORY "${DIRECTORY}")
  string(MAKE_C_IDENTIFIER "${DIRECTORY}_${NAME}" _key)
  crexx_add_import_root(${_key}_imports DIRECTORY "${DIRECTORY}/imports-${NAME}"
    OUTPUT_VARIABLE _imports FILES ${_files} DEPENDS ${_files} ${_producers})
  set(_flags)
  if(MODE STREQUAL "noopt")
    set(_flags -n)
  endif()
  crexx_add_fixture_command(OUTPUT "${DIRECTORY}/${NAME}.rxbin" "${DIRECTORY}/${NAME}.rxas"
    COMMAND $<TARGET_FILE:rxc-b> ${_flags} -x --no-exe-import -i "${DIRECTORY}/imports-${NAME}"
      -o "${DIRECTORY}/${NAME}" "${SOURCE}"
    COMMAND $<TARGET_FILE:rxas> ${_flags} "${DIRECTORY}/${NAME}"
    DEPENDS rxc-b rxas ${_key}_imports ${_imports} "${SOURCE}"
    VERBATIM)
  add_custom_target(${_key}_module DEPENDS "${DIRECTORY}/${NAME}.rxbin" "${DIRECTORY}/${NAME}.rxas")
  set(_llg_compiled_target ${_key}_module PARENT_SCOPE)
endfunction()

set(_llg_fs_import "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin")
if(CREXX_RXBIN_HOST AND DEFINED _seed_fs_import AND NOT _seed_fs_import STREQUAL "")
  set(_llg_fs_import "${_seed_fs_import}")
endif()

foreach(_mode IN LISTS _llg_modes)
  set(_common "${CMAKE_BINARY_DIR}/langtools/compilers/common/${_mode}")
  set(_langdir "${CMAKE_CURRENT_BINARY_DIR}/${_mode}")
  set(_dir "${CMAKE_CURRENT_BINARY_DIR}/backend/${_mode}")
  set(_dynamic_dir "${CMAKE_CURRENT_BINARY_DIR}/dynamic/${_mode}")
  file(MAKE_DIRECTORY "${_langdir}" "${_dir}" "${_dynamic_dir}")

  set(_host
    "${_common}/llscalar.rxbin"
    "${_common}/lltypedimports.rxbin"
    "${_common}/llsrcmap.rxbin"
    "${_common}/llprojdeps.rxbin"
    "${_common}/llsymbols.rxbin"
    ${_llg_text}
    "${CMAKE_BINARY_DIR}/bin/rxfnsl-analysis.rxbin"
    "${_llg_front}/llggrammar.rxbin")

  set(_mode_service_prep llcompiler_g_grammar llcoredecl
    llcomp_common_llscalar_${_mode}
    llcomp_common_lltypedimports_${_mode}
    llcomp_common_llsrcmap_${_mode}
    llcomp_common_llprojdeps_${_mode}
    llcomp_common_llsymbols_${_mode})

  foreach(_part parse exits front graph task body)
    set(_module "llg${_part}")
    set(_native_imports)
    if(_part STREQUAL "front" OR _part STREQUAL "exits")
      set(_native_imports "${_llg_fs_import}")
    endif()
    _llg_compile(${_module} "${CMAKE_CURRENT_SOURCE_DIR}/${_module}.crexx" ${_mode} "${_langdir}"
      ${_llg_base} ${_host} ${_native_imports})
    list(APPEND _mode_service_prep ${_llg_compiled_target})
    list(APPEND _host "${_langdir}/${_module}.rxbin")
  endforeach()
  set(_g_frontend_host ${_host})

  list(APPEND _host
    "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas.rxbin"
    "${_common}/llcompile.rxbin")
  list(APPEND _mode_service_prep
    llcomp_common_llcompile_${_mode})

  _llg_compile(llgemit "${CMAKE_CURRENT_SOURCE_DIR}/llgemit.crexx" ${_mode} "${_langdir}"
    ${_llg_base} ${_host})
  list(APPEND _mode_service_prep ${_llg_compiled_target})
  list(APPEND _host "${_langdir}/llgemit.rxbin")

  _llg_compile(llgcompiler "${CMAKE_CURRENT_SOURCE_DIR}/llgcompiler.crexx" ${_mode} "${_langdir}"
    ${_llg_base} ${_host})
  set(_service_target ${_llg_compiled_target})
  list(APPEND _mode_service_prep ${_service_target})
  list(APPEND _host "${_langdir}/llgcompiler.rxbin")

  _llg_compile(llgcompilecli "${CMAKE_CURRENT_SOURCE_DIR}/llgcompilecli.crexx" ${_mode} "${_langdir}"
    ${_llg_base} ${_host} "${_common}/llprojectcli.rxbin")
  set(_cli_target ${_llg_compiled_target})

  # Direct Level G semantic-IR interpreter closure (zero rxfnsl-rxas / assembler / linker).
  set(_dynamic_inputs ${_llg_base} ${_g_frontend_host}
    "${CMAKE_BINARY_DIR}/bin/rxfnsl-execute.rxbin"
    "${_common}/lldynamicbudget.rxbin"
    "${_common}/lldynamicobserve.rxbin")

  # The seed rxfs.rxbin is a declaration, just like the native rxfs.rxplugin
  # import. Only compilers need it. Keep it out of both runtime link lists.
  _llg_compile(llgdynamic "${CMAKE_CURRENT_SOURCE_DIR}/llgdynamic.crexx" ${_mode} "${_dynamic_dir}"
    ${_dynamic_inputs} "${_llg_fs_import}")
  set(_dynamic_target ${_llg_compiled_target})
  list(APPEND _dynamic_inputs "${_dynamic_dir}/llgdynamic.rxbin")

  _llg_compile(llgruncli "${CMAKE_CURRENT_SOURCE_DIR}/llgruncli.crexx" ${_mode} "${_dynamic_dir}"
    ${_dynamic_inputs} "${_llg_fs_import}")
  set(_run_cli_target ${_llg_compiled_target})

  add_custom_target(llcompiler_g_dynamic_${_mode} DEPENDS "${_dynamic_dir}/llgdynamic.rxbin")
  add_dependencies(llcompiler_g_dynamic_${_mode} ${_dynamic_target})

  set(_g_cli_host ${_host} "${_common}/llprojectcli.rxbin" "${_langdir}/llgcompilecli.rxbin" "${_dynamic_dir}/llgruncli.rxbin")
  foreach(_rt_in IN LISTS _dynamic_inputs)
    if(NOT _rt_in IN_LIST _g_cli_host AND NOT _rt_in IN_LIST _llg_base)
      list(APPEND _g_cli_host "${_rt_in}")
    endif()
  endforeach()

  _llg_compile(rxc-g "${CMAKE_CURRENT_SOURCE_DIR}/rxc-g.crexx" ${_mode} "${_dir}"
    ${_llg_base} ${_g_cli_host} "${_llg_io}" "${_llg_fs_import}")
  set(_rxc_g_target ${_llg_compiled_target})

  crexx_add_tool_command(OUTPUT "${_dir}/llrxc-g-linked.rxbin"
    COMMAND $<TARGET_FILE:rxlink> -s --gc-procs -o "${_dir}/llrxc-g-linked"
      "${_dir}/rxc-g.rxbin" ${_g_cli_host} "${_llg_io}" ${_llg_base}
    DEPENDS rxlink ${_rxc_g_target} ${_cli_target} ${_run_cli_target} ${_dynamic_target}
      llcomp_common_llprojdeps_${_mode} llcomp_common_llprojectcli_${_mode}
      llcomp_common_llcompile_${_mode} llcomp_common_llsymbols_${_mode}
      llcomp_common_lldynamicbudget_${_mode} llcomp_common_lldynamicobserve_${_mode}
      "${_dir}/rxc-g.rxbin" ${_g_cli_host} "${_llg_io}" ${_llg_base}
    VERBATIM)
  add_custom_target(llcompiler_llrxc-g_${_mode} DEPENDS "${_dir}/llrxc-g-linked.rxbin")

  if(_mode STREQUAL "opt")
    set(_llg_service_prep ${_mode_service_prep})

    # Reusable Level G compiler service package bin/llgcompiler.rxbin.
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
    string(APPEND _service_ctl "PRESERVE INLINE\nOUTPUT ${CMAKE_BINARY_DIR}/bin/llgcompiler\n")
    file(GENERATE OUTPUT "${_langdir}/service.ctl" CONTENT "${_service_ctl}")
    crexx_add_fixture_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/llgcompiler.rxbin"
      COMMAND $<TARGET_FILE:rxlink> -c "${_langdir}/service.ctl"
      DEPENDS rxlink ${_service_target} ${_host} "${_langdir}/service.ctl"
      VERBATIM)
    add_custom_target(llgcompiler ALL DEPENDS "${CMAKE_BINARY_DIR}/bin/llgcompiler.rxbin")
    add_custom_target(llgcompiler_service_prep DEPENDS ${_llg_service_prep})
    crexx_install_bytecode(llgcompiler "${CMAKE_BINARY_DIR}/bin/llgcompiler.rxbin")

    # Reusable Level G direct IR execution service package bin/llgdynamic.rxbin (zero RXAS/assembler/linker).
    set(_dynamic_ctl "")
    foreach(_file IN LISTS _dynamic_inputs)
      get_filename_component(_name "${_file}" NAME_WE)
      if(_name STREQUAL "library")
        continue()
      endif()
      string(APPEND _dynamic_ctl "INPUT ${_file}\n")
      set(_selectors "${_name}")
      if(_name STREQUAL "rxfnsl-analysis")
        get_property(_selectors GLOBAL PROPERTY RXFNSL_ANALYSIS_SELECTORS)
      elseif(_name STREQUAL "rxfnsl-execute")
        get_property(_selectors GLOBAL PROPERTY RXFNSL_EXECUTE_SELECTORS)
      elseif(_name STREQUAL "rxfnsl")
        continue()
      endif()
      foreach(_selector IN LISTS _selectors)
        string(APPEND _dynamic_ctl "INCLUDE ${_selector}\n")
      endforeach()
    endforeach()
    string(APPEND _dynamic_ctl "PRESERVE INLINE\nOUTPUT ${CMAKE_BINARY_DIR}/bin/llgdynamic\n")
    file(GENERATE OUTPUT "${_dynamic_dir}/dynamic.ctl" CONTENT "${_dynamic_ctl}")
    crexx_add_fixture_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/llgdynamic.rxbin"
      COMMAND $<TARGET_FILE:rxlink> -c "${_dynamic_dir}/dynamic.ctl"
      DEPENDS rxlink ${_dynamic_target} ${_dynamic_inputs} "${_dynamic_dir}/dynamic.ctl"
      VERBATIM)
    add_custom_target(llgdynamic ALL DEPENDS "${CMAKE_BINARY_DIR}/bin/llgdynamic.rxbin")
    crexx_install_bytecode(llgdynamic "${CMAKE_BINARY_DIR}/bin/llgdynamic.rxbin")

    add_custom_target(rxc_g_bytecode DEPENDS "${_dir}/llrxc-g-linked.rxbin")
    add_dependencies(rxc_g_bytecode llcompiler_llrxc-g_opt)

    if(NOT CREXX_LEVEL_PACKAGE)
      crexx_add_packed_executable(rxc-g
        NO_GC_PROCS
        IMAGE_STEM "${_dir}/llrxc-g-linked"
        STEM "${_dir}/rxc-g-launcher")
      add_dependencies(rxc-g rxc_g_bytecode)
      set_target_properties(rxc-g PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
      configure_linker_for_static_lib(rxc-g fs)
      # Direct execution can load RexxScript's Classic stream dependency.
      configure_linker_for_static_lib(rxc-g cstream)
      target_link_libraries(rxc-g rxvml rxpashim)
      crexx_install_targets(rxc-g)
      add_executable(llrxc-g ALIAS rxc-g)
    endif()
  endif()
endforeach()

if(BUILD_TESTING AND TARGET rxbvm)
  set(_llg_test_dir "${CMAKE_CURRENT_BINARY_DIR}/tests")
  file(MAKE_DIRECTORY "${_llg_test_dir}")
  set(_llg_test_inputs
    ${_llg_base}
    "${CMAKE_BINARY_DIR}/langtools/compilers/common/tests/bg_test_harness.rxbin"
    "${CMAKE_BINARY_DIR}/bin/llgcompiler.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin")
  _llg_compile(check_levelg_promoted
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_levelg_promoted.crexx"
    opt "${_llg_test_dir}" ${_llg_test_inputs})
  set(_llg_test_link_inputs ${_llg_test_inputs})
  list(FILTER _llg_test_link_inputs INCLUDE REGEX "\\.rxbin$")
  add_custom_target(levelg_promoted_test_image
    DEPENDS ${_llg_compiled_target} llcomp_common_bg_test_harness_opt llgcompiler library rxfnsl)

  _llg_compile(check_levelg_corpus
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_levelg_corpus.crexx"
    opt "${_llg_test_dir}" "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin")
  add_custom_target(levelg_corpus_test_image
    DEPENDS ${_llg_compiled_target} library fs)

  set(_llg_dyn_test_inputs
    ${_llg_base}
    "${CMAKE_BINARY_DIR}/bin/llgdynamic.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin")
  _llg_compile(check_levelg_dynamic
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_levelg_dynamic.crexx"
    opt "${_llg_test_dir}" ${_llg_dyn_test_inputs})
  set(_llg_dyn_test_link_inputs ${_llg_dyn_test_inputs})
  list(FILTER _llg_dyn_test_link_inputs INCLUDE REGEX "\\.rxbin$")
  add_custom_target(levelg_dynamic_test_image
    DEPENDS ${_llg_compiled_target} llgdynamic library rxfnsl)

  foreach(_vm rxbvm rxtvm)
    if(TARGET ${_vm})
      set(_tname "levelg_promoted_smoke_${_vm}")
      add_test(NAME ${_tname}
        COMMAND $<TARGET_FILE:${_vm}> --no-autoload
          "${_llg_test_dir}/check_levelg_promoted.rxbin"
          ${_llg_test_link_inputs}
          $<TARGET_FILE:fs> -a
          --bin "${CMAKE_BINARY_DIR}/bin"
          --root "${CMAKE_SOURCE_DIR}"
          --vm "$<TARGET_FILE:${_vm}>"
          --work "${_llg_test_dir}/work-${_vm}")
      set_tests_properties(${_tname} PROPERTIES
        PASS_REGULAR_EXPRESSION "LEVELG_PROMOTED[|]checks=[0-9]+[|]failures=0"
        FAIL_REGULAR_EXPRESSION "FAIL[|]|PANIC:"
        TIMEOUT 0
        LABELS "level-l;levelg;compiler;smoke")
      crexx_label_smoke_tests(${_tname}
        PREP_TARGETS levelg_promoted_test_image rxc-b rxc-g llgcompiler rxas rxlink
          library classlib compiler_exit_bin rxfnsc rexxscript rxunicode_core rxfnsl rxfnsl_analysis rxfnsl_rxas fs ${_vm})

      set(_ctname "levelg_corpus_${_vm}")
      add_test(NAME ${_ctname}
        COMMAND $<TARGET_FILE:${_vm}> --no-autoload
          "${_llg_test_dir}/check_levelg_corpus.rxbin"
          "${CMAKE_BINARY_DIR}/bin/library.rxbin"
          $<TARGET_FILE:fs> -a
          --bin "${CMAKE_BINARY_DIR}/bin"
          --root "${CMAKE_SOURCE_DIR}"
          --vm "$<TARGET_FILE:${_vm}>"
          --cmake "${CMAKE_COMMAND}"
          --work "${_llg_test_dir}/corpus-${_vm}")
      set_tests_properties(${_ctname} PROPERTIES
        PASS_REGULAR_EXPRESSION "LEVELG_CORPUS[|]checks=[0-9]+[|]failures=0"
        FAIL_REGULAR_EXPRESSION "FAIL[|]|PANIC:"
        TIMEOUT 0
        LABELS "level-l;levelg;compiler")

      set(_dtname "levelg_dynamic_${_vm}")
      add_test(NAME ${_dtname}
        COMMAND $<TARGET_FILE:${_vm}> --no-autoload
          "${_llg_test_dir}/check_levelg_dynamic.rxbin"
          ${_llg_dyn_test_link_inputs}
          $<TARGET_FILE:fs> -a
          --bin "${CMAKE_BINARY_DIR}/bin"
          --root "${CMAKE_SOURCE_DIR}"
          --vm "$<TARGET_FILE:${_vm}>"
          --work "${_llg_test_dir}/dynamic-${_vm}")
      set_tests_properties(${_dtname} PROPERTIES
        PASS_REGULAR_EXPRESSION "LEVELG_DYNAMIC[|]checks=[0-9]+[|]failures=0"
        FAIL_REGULAR_EXPRESSION "FAIL[|]|PANIC:"
        TIMEOUT 0
        LABELS "level-l;levelg;compiler;dynamic;smoke")
      crexx_label_smoke_tests(${_dtname}
        PREP_TARGETS levelg_dynamic_test_image rxc-g llgdynamic rxas rxlink
          library classlib rxfnsg rxfnsc compiler_exit_bin rxunicode_core rxfnsl rxfnsl_execute fs ${_vm})
    endif()
  endforeach()

  add_test(NAME levelg_run_rexxscript
    COMMAND $<TARGET_FILE:rxc-g> --run "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_rexxscript.crexx")
  set_tests_properties(levelg_run_rexxscript PROPERTIES LABELS "level-l;levelg;compiler;dynamic")
  crexx_label_smoke_tests(levelg_run_rexxscript
    PREP_TARGETS rxc-g library classlib rxunicode_core rxfnsc rexxscript)

  add_test(NAME levelg_product_inventory
    COMMAND ${CMAKE_COMMAND}
      -DBUILD=${CMAKE_BINARY_DIR}
      -DSUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
      -DLANGUAGES=g
      -P "${CMAKE_SOURCE_DIR}/langtools/tests/check-products.cmake")
  set_tests_properties(levelg_product_inventory PROPERTIES
    PASS_REGULAR_EXPRESSION "LEVEL_L_PRODUCTS[|]PASS"
    TIMEOUT 0
    LABELS "level-l;levelg;compiler;smoke")
  crexx_label_smoke_tests(levelg_product_inventory
    PREP_TARGETS rxc-g llgcompiler llgdynamic
      rxfnsl rxfnsl_analysis rxfnsl_rxas rxfnsl_rxas_assemble rxfnsl_execute
      rxlang rxlanglib rxlink rxas rxdas crexx-contract llrxastext llfileoutput llbinmeta llcoredecl)

  add_test(NAME levelg_package_closures
    COMMAND ${CMAKE_COMMAND}
      -DROOT=${CMAKE_SOURCE_DIR}
      -DBUILD=${CMAKE_BINARY_DIR}
      "-DSEED_FS_IMPORT=$<TARGET_PROPERTY:llpublish_imports,CREXX_SEED_FS_IMPORT>"
      "-DPROJECTOR=$<$<TARGET_EXISTS:crexx-import-image>:$<TARGET_FILE:crexx-import-image>>"
      -DCONFIG=$<CONFIG>
      -DLANGUAGES=g
      -P "${CMAKE_SOURCE_DIR}/langtools/tests/check_package_closures.cmake")
  set_tests_properties(levelg_package_closures PROPERTIES
    PASS_REGULAR_EXPRESSION "LEVEL_L_PACKAGE_CLOSURES[|]PASS"
    TIMEOUT 0
    LABELS "level-l;levelg;compiler;smoke")
  crexx_label_smoke_tests(levelg_package_closures
    PREP_TARGETS llgcompiler llgdynamic llgcompiler_service_prep
      rxfnsl rxfnsl_core_imports
      rxfnsl_analysis rxfnsl_analysis_members rxfnsl_analysis_imports
      rxfnsl_rxas rxfnsl_rxas_members rxfnsl_rxas_imports
      rxfnsl_rxas_assemble rxfnsl_assemble_members rxfnsl_assemble_imports
      rxfnsl_execute rxfnsl_execute_members rxfnsl_execute_imports
      levell_base_imports llrxastext_imports llfileoutput_imports llbinmeta_imports llcoredecl_imports
      llrxlink_imports crexx-import-image)
endif()
