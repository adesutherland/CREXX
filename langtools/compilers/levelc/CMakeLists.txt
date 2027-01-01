cmake_minimum_required(VERSION 3.24)
include("${CMAKE_SOURCE_DIR}/cmake/CrexxPackExecutable.cmake")
if(BUILD_TESTING)
  include("${CMAKE_SOURCE_DIR}/cmake/CrexxTestModes.cmake")
  include("${CMAKE_SOURCE_DIR}/cmake/CrexxSmokeTests.cmake")
  crexx_schedule_directory_qa_tier_finalization()
endif()

set(_llc_modes opt)
if(BUILD_TESTING)
  list(APPEND _llc_modes noopt)
endif()

set(_llc_base "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin")
set(_llc_text "${CMAKE_BINARY_DIR}/langtools/common/llrxastext.rxbin"
  "${CMAKE_BINARY_DIR}/langtools/common/llbinmeta.rxbin")
set(_llc_io "${CMAKE_BINARY_DIR}/langtools/common/llfileoutput.rxbin")
set(_llc_classic_names "${CMAKE_BINARY_DIR}/lib/rxfnsc/members/RexxClassicUnicodeProperties/RexxClassicUnicodeProperties.rxbin")
set(_llc_front "${CMAKE_CURRENT_BINARY_DIR}/frontends")
file(MAKE_DIRECTORY "${_llc_front}")

# Build-time generated Classic Rexx grammar (Level L LFP1 packed DFA/LR tables).
set(_llc_spec "${CMAKE_CURRENT_SOURCE_DIR}/levelc.rxl")
set_property(DIRECTORY APPEND PROPERTY ADDITIONAL_CLEAN_FILES
  "${_llc_front}/llcgrammar.rxas.lexer"
  "${_llc_front}/llcgrammar.rxas.lexer.manifest"
  "${_llc_front}/llcgrammar.rxas.lexer.lock")
crexx_add_fixture_command(OUTPUT "${_llc_front}/llcgrammar.rxbin"
  ${CREXX_GRAMMAR_POOL_ARGS}
  COMMAND ${CMAKE_COMMAND} -DLEVEL_L=$<TARGET_FILE:rxlang> -DSPEC=${_llc_spec}
    -DOUTPUT=${_llc_front}/llcgrammar.rxas -DFORMAT=rxas
    -DLEXER_WORKERS=${CREXX_LEVEL_L_LEXER_WORKERS}
    "-DGENERATOR_LIMITS=dfa.states=16384;grammar.clauses=1024" -DREUSE_LEXER=ON
    -P "${CMAKE_SOURCE_DIR}/langtools/cmake/generate.cmake"
  COMMAND $<TARGET_FILE:rxas> "${_llc_front}/llcgrammar"
  DEPENDS rxlang rxas "${_llc_spec}" "${CMAKE_SOURCE_DIR}/langtools/cmake/generate.cmake" VERBATIM)
add_custom_target(llcompiler_c_grammar DEPENDS "${_llc_front}/llcgrammar.rxbin")

function(_llc_compile NAME SOURCE MODE DIRECTORY)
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
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/bin/rxfnsc.rxbin")
      list(APPEND _producers rxfnsc)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/bin/classlib.rxbin")
      list(APPEND _producers classlib)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/bin/rxunicode-core.rxbin")
      list(APPEND _producers rxunicode_core)
    elseif(_file STREQUAL "${_llc_classic_names}")
      list(APPEND _producers rxfnsc_unicode_properties_member)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/langtools/common/llrxastext.rxbin")
      list(APPEND _producers llrxastext)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/langtools/common/llbinmeta.rxbin")
      list(APPEND _producers llbinmeta)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/langtools/common/llfileoutput.rxbin")
      list(APPEND _producers llfileoutput)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin")
      list(APPEND _producers fs)
    elseif(_file STREQUAL "${_llc_front}/llcgrammar.rxbin")
      list(APPEND _producers llcompiler_c_grammar)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/bin/llcbrowser.rxbin")
      list(APPEND _producers llcbrowser)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/bin/llccompiler.rxbin")
      list(APPEND _producers llccompiler)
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
    DEPENDS rxc-b rxas ${_key}_imports ${_imports} "${SOURCE}" VERBATIM)
  add_custom_target(${_key}_module DEPENDS "${DIRECTORY}/${NAME}.rxbin" "${DIRECTORY}/${NAME}.rxas")
  set(_llc_compiled_target ${_key}_module PARENT_SCOPE)
endfunction()

foreach(_mode IN LISTS _llc_modes)
  set(_common "${CMAKE_BINARY_DIR}/langtools/compilers/common/${_mode}")
  set(_langdir "${CMAKE_CURRENT_BINARY_DIR}/${_mode}")
  set(_dir "${CMAKE_CURRENT_BINARY_DIR}/backend/${_mode}")
  set(_dynamic_dir "${CMAKE_CURRENT_BINARY_DIR}/dynamic/${_mode}")
  file(MAKE_DIRECTORY "${_langdir}" "${_dir}" "${_dynamic_dir}")

  set(_host "${_common}/llscalar.rxbin" "${_common}/lltypedimports.rxbin"
    "${_common}/llsrcmap.rxbin" ${_llc_text}
    "${_llc_front}/llcgrammar.rxbin" "${_llc_classic_names}")

  set(_parts ir language symbols bifs bindings diagnostics parseprogram procedureprotocol
    signalprotocol doprotocol clauseprotocol commandprotocol parse frontend graph
    traceemit callemit effects rxas)

  foreach(_part IN LISTS _parts)
    if(_part STREQUAL "procedureprotocol")
      list(APPEND _host "${CMAKE_BINARY_DIR}/bin/rxfnsl-analysis.rxbin")
    elseif(_part STREQUAL "traceemit")
      list(APPEND _host "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas.rxbin")
    endif()
    set(_module "llc${_part}")
    _llc_compile(${_module} "${CMAKE_CURRENT_SOURCE_DIR}/${_module}.crexx" ${_mode} "${_langdir}"
      ${_llc_base} ${_host})
    list(APPEND _host "${_langdir}/${_module}.rxbin")
    if(_part STREQUAL "graph")
      set(_c_frontend_host ${_host})
    endif()
  endforeach()

  _llc_compile(llccompiler "${CMAKE_CURRENT_SOURCE_DIR}/llccompiler.crexx" ${_mode} "${_langdir}"
    ${_llc_base} ${_host})
  set(_service_target ${_llc_compiled_target})
  list(APPEND _host "${_langdir}/llccompiler.rxbin")

  _llc_compile(llccompilecli "${CMAKE_CURRENT_SOURCE_DIR}/llccompilecli.crexx" ${_mode} "${_langdir}"
    ${_llc_base} ${_host} "${_llc_io}" "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin")
  set(_c_compiler_host ${_host} "${_langdir}/llccompilecli.rxbin")

  # Lean compiler-only bytecode image for internal compilation/worker consumers.
  _llc_compile(llrxc-c "${CMAKE_CURRENT_SOURCE_DIR}/llrxc-c.crexx" ${_mode} "${_dir}"
    ${_llc_base} ${_c_compiler_host} "${_llc_io}" "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin")
  crexx_add_tool_command(OUTPUT "${_dir}/llrxc-c-linked.rxbin"
    COMMAND $<TARGET_FILE:rxlink> -s -o "${_dir}/llrxc-c-linked"
      "${_dir}/llrxc-c" ${_llc_base} ${_c_compiler_host} "${_llc_io}"
    DEPENDS rxlink ${_llc_compiled_target} "${_dir}/llrxc-c.rxbin" ${_llc_base} ${_c_compiler_host} "${_llc_io}" VERBATIM)
  add_custom_target(llcompiler_llrxc-c_${_mode} DEPENDS "${_dir}/llrxc-c-linked.rxbin")

  # Classic target runtime adapter.
  _llc_compile(llctarget "${CMAKE_CURRENT_SOURCE_DIR}/runtime/llctarget.crexx" ${_mode} "${_dir}"
    "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/rxfnsc.rxbin")
  add_custom_target(llcompiler_target_${_mode} DEPENDS "${_dir}/llctarget.rxbin")
  add_dependencies(llcompiler_target_${_mode} ${_llc_compiled_target})

  # Dynamic IR interpreter and source-call runtime closure (zero RXAS/assembler/linker).
  set(_dynamic_inputs ${_llc_base} ${_c_frontend_host}
    "${CMAKE_BINARY_DIR}/bin/rxfnsl-execute.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsc.rxbin"
    "${_dir}/llctarget.rxbin"
    "${_langdir}/llceffects.rxbin"
    "${_common}/lldynamicbudget.rxbin"
    "${_common}/lldynamicobserve.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin")
  list(REMOVE_ITEM _dynamic_inputs "${_llc_classic_names}")

  _llc_compile(llcsource "${CMAKE_CURRENT_SOURCE_DIR}/dynamic/llcsource.crexx" ${_mode} "${_dynamic_dir}"
    "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${_llc_classic_names}" "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin")
  list(APPEND _dynamic_inputs "${_dynamic_dir}/llcsource.rxbin")

  _llc_compile(llcdynamicbifs "${CMAKE_CURRENT_SOURCE_DIR}/dynamic/llcdynamicbifs.crexx" ${_mode} "${_dynamic_dir}"
    ${_dynamic_inputs})
  list(APPEND _dynamic_inputs "${_dynamic_dir}/llcdynamicbifs.rxbin")

  _llc_compile(llcdynamic "${CMAKE_CURRENT_SOURCE_DIR}/dynamic/llcdynamic.crexx" ${_mode} "${_dynamic_dir}"
    ${_dynamic_inputs})
  set(_dynamic_target ${_llc_compiled_target})
  list(APPEND _dynamic_inputs "${_dynamic_dir}/llcdynamic.rxbin")

  set(_dynamic_runtime ${_dynamic_inputs}
    "${CMAKE_BINARY_DIR}/bin/classlib.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxunicode-core.rxbin")
  list(FILTER _dynamic_runtime INCLUDE REGEX "\\.rxbin$")
  list(REMOVE_DUPLICATES _dynamic_runtime)

  _llc_compile(llcruncli "${CMAKE_CURRENT_SOURCE_DIR}/llcruncli.crexx" ${_mode} "${_dynamic_dir}"
    ${_dynamic_inputs})

  add_custom_target(llcompiler_dynamic_${_mode} DEPENDS "${_dynamic_dir}/llcdynamic.rxbin")
  add_dependencies(llcompiler_dynamic_${_mode} ${_dynamic_target})

  if(_mode STREQUAL "opt")
    # The libraries package carries the five installed images and the
    # private rxc-c launcher input. The closure test also reads the actual
    # service members named in service.ctl, even with a restored image.
    set(_llc_service_prep ${_service_target})
    crexx_add_fixture_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/llctarget.rxbin"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${_dir}/llctarget.rxbin" "${CMAKE_BINARY_DIR}/bin/llctarget.rxbin"
      DEPENDS llcompiler_target_opt "${_dir}/llctarget.rxbin" VERBATIM)
    add_custom_target(llctarget ALL DEPENDS "${CMAKE_BINARY_DIR}/bin/llctarget.rxbin")
    crexx_install_bytecode(llctarget "${CMAKE_BINARY_DIR}/bin/llctarget.rxbin")

    # Reusable Level C compiler service package bin/llccompiler.rxbin.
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
    string(APPEND _service_ctl "PRESERVE INLINE\nOUTPUT ${CMAKE_BINARY_DIR}/bin/llccompiler\n")
    file(GENERATE OUTPUT "${_langdir}/service.ctl" CONTENT "${_service_ctl}")
    crexx_add_fixture_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/llccompiler.rxbin"
      COMMAND $<TARGET_FILE:rxlink> -c "${_langdir}/service.ctl"
      DEPENDS rxlink ${_service_target} ${_host} "${_langdir}/service.ctl" VERBATIM)
    add_custom_target(llccompiler ALL DEPENDS "${CMAKE_BINARY_DIR}/bin/llccompiler.rxbin")
    crexx_install_bytecode(llccompiler "${CMAKE_BINARY_DIR}/bin/llccompiler.rxbin")

    # Reusable Level C dynamic execution service package bin/llcdynamic.rxbin.
    set(_dynamic_ctl "")
    foreach(_file IN LISTS _dynamic_inputs)
      if(_file MATCHES "rxplugin$")
        continue()
      endif()
      get_filename_component(_name "${_file}" NAME_WE)
      if(_name STREQUAL "library" OR _name STREQUAL "rxfnsc" OR _name STREQUAL "llctarget")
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
    string(APPEND _dynamic_ctl "PRESERVE INLINE\nOUTPUT ${CMAKE_BINARY_DIR}/bin/llcdynamic\n")
    file(GENERATE OUTPUT "${_dynamic_dir}/dynamic.ctl" CONTENT "${_dynamic_ctl}")
    crexx_add_fixture_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/llcdynamic.rxbin"
      COMMAND $<TARGET_FILE:rxlink> -c "${_dynamic_dir}/dynamic.ctl"
      DEPENDS rxlink ${_dynamic_target} ${_dynamic_inputs} "${_dynamic_dir}/dynamic.ctl" VERBATIM)
    add_custom_target(llcdynamic ALL DEPENDS "${CMAKE_BINARY_DIR}/bin/llcdynamic.rxbin")
    crexx_install_bytecode(llcdynamic "${CMAKE_BINARY_DIR}/bin/llcdynamic.rxbin")

    # Production bin/rxc-c packed command (supports compilation and --run).
    set(_c_command_inputs ${_llc_base} ${_c_compiler_host} "${_llc_io}")
    list(REMOVE_ITEM _c_command_inputs "${_llc_classic_names}")
    foreach(_runtime_input IN LISTS _dynamic_runtime)
      if(NOT _runtime_input IN_LIST _c_command_inputs)
        list(APPEND _c_command_inputs "${_runtime_input}")
      endif()
    endforeach()
    list(APPEND _c_command_inputs "${_dynamic_dir}/llcruncli.rxbin")
    _llc_compile(llccommand "${CMAKE_CURRENT_SOURCE_DIR}/llccommand.crexx" opt "${_dir}"
      ${_c_command_inputs})
    crexx_add_fixture_command(OUTPUT "${_dir}/rxc-c-command-linked.rxbin"
      COMMAND $<TARGET_FILE:rxlink> -s -o "${_dir}/rxc-c-command-linked"
        "${_dir}/llccommand.rxbin" ${_c_command_inputs}
      DEPENDS rxlink ${_llc_compiled_target} "${_dir}/llccommand.rxbin" ${_c_command_inputs} VERBATIM)
    add_custom_target(rxc_c_bytecode DEPENDS "${_dir}/rxc-c-command-linked.rxbin")
    if(NOT CREXX_LEVEL_PACKAGE)
      crexx_add_packed_executable(rxc-c
        NO_GC_PROCS
        IMAGE_STEM "${_dir}/rxc-c-command-linked"
        STEM "${_dir}/rxc-c-launcher")
      set_target_properties(rxc-c PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
      configure_linker_for_static_lib(rxc-c fs)
      configure_linker_for_static_lib(rxc-c cstream)
      target_link_libraries(rxc-c rxvml rxpashim)
      add_dependencies(rxc-c llctarget)
      crexx_install_targets(rxc-c)
    endif()

    # Production standalone Classic COMMAND interpreter bin/llrexx and bin/llrexx.rxbin.
    _llc_compile(llrexx "${CMAKE_CURRENT_SOURCE_DIR}/llrexx.crexx" opt "${_dynamic_dir}"
      ${_dynamic_inputs} "${_dynamic_dir}/llcruncli.rxbin")
    set(_interpreter_ctl "INPUT ${_dynamic_dir}/llrexx.rxbin\nINPUT ${_dynamic_dir}/llcruncli.rxbin\n")
    foreach(_runtime_input IN LISTS _dynamic_runtime)
      string(APPEND _interpreter_ctl "INPUT ${_runtime_input}\n")
    endforeach()
    string(APPEND _interpreter_ctl "ROOT llrexx\nOUTPUT ${CMAKE_BINARY_DIR}/bin/llrexx\n")
    file(GENERATE OUTPUT "${_dynamic_dir}/interpreter.ctl" CONTENT "${_interpreter_ctl}")
    crexx_add_fixture_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/llrexx.rxbin"
      COMMAND $<TARGET_FILE:rxlink> -s -c "${_dynamic_dir}/interpreter.ctl"
      DEPENDS rxlink classlib rxunicode_core ${_llc_compiled_target}
        "${_dynamic_dir}/llrexx.rxbin" "${_dynamic_dir}/llcruncli.rxbin"
        ${_dynamic_runtime} "${_dynamic_dir}/interpreter.ctl" VERBATIM)
    add_custom_target(llrexx_bytecode ALL DEPENDS "${CMAKE_BINARY_DIR}/bin/llrexx.rxbin")
    crexx_install_bytecode(llrexx_bytecode "${CMAKE_BINARY_DIR}/bin/llrexx.rxbin")

    if(NOT CREXX_LEVEL_PACKAGE)
      crexx_add_packed_executable(llrexx
        NO_GC_PROCS
        IMAGE_STEM "${CMAKE_BINARY_DIR}/bin/llrexx"
        STEM "${_dynamic_dir}/llrexx-launcher")
      add_dependencies(llrexx llrexx_bytecode)
      set_target_properties(llrexx PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
      configure_linker_for_static_lib(llrexx fs)
      configure_linker_for_static_lib(llrexx cstream)
      target_link_libraries(llrexx rxvml rxpashim)
      crexx_install_targets(llrexx)
    endif()

    # Prepared embedded browser Classic source interpreter entry bin/llcbrowser.rxbin.
    _llc_compile(llcbrowser "${CMAKE_CURRENT_SOURCE_DIR}/llcbrowser.crexx" opt "${_dynamic_dir}"
      ${_dynamic_inputs})
    set(_browser_ctl "INPUT ${_dynamic_dir}/llcbrowser.rxbin\n")
    foreach(_runtime_input IN LISTS _dynamic_runtime)
      string(APPEND _browser_ctl "INPUT ${_runtime_input}\n")
    endforeach()
    string(APPEND _browser_ctl "ROOT llcbrowser\nOUTPUT ${CMAKE_BINARY_DIR}/bin/llcbrowser\n")
    file(GENERATE OUTPUT "${_dynamic_dir}/browser.ctl" CONTENT "${_browser_ctl}")
    crexx_add_fixture_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/llcbrowser.rxbin"
      COMMAND $<TARGET_FILE:rxlink> -s -c "${_dynamic_dir}/browser.ctl"
      DEPENDS rxlink classlib rxunicode_core ${_llc_compiled_target}
        "${_dynamic_dir}/llcbrowser.rxbin" ${_dynamic_runtime} "${_dynamic_dir}/browser.ctl" VERBATIM)
    add_custom_target(llcbrowser ALL DEPENDS "${CMAKE_BINARY_DIR}/bin/llcbrowser.rxbin")
    crexx_install_bytecode(llcbrowser "${CMAKE_BINARY_DIR}/bin/llcbrowser.rxbin")
  endif()
endforeach()

if(BUILD_TESTING AND TARGET rxbvm)
  set(_llc_test_dir "${CMAKE_CURRENT_BINARY_DIR}/tests")
  file(MAKE_DIRECTORY "${_llc_test_dir}")
  _llc_compile(check_llcbrowser
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_llcbrowser.crexx"
    opt "${_llc_test_dir}" "${CMAKE_BINARY_DIR}/bin/llcbrowser.rxbin")
  crexx_add_tool_command(OUTPUT "${_llc_test_dir}/check_llcbrowser-linked.rxbin"
    COMMAND $<TARGET_FILE:rxlink> -s -o "${_llc_test_dir}/check_llcbrowser-linked"
      "${_llc_test_dir}/check_llcbrowser.rxbin" "${CMAKE_BINARY_DIR}/bin/llcbrowser.rxbin"
    DEPENDS rxlink ${_llc_compiled_target} "${_llc_test_dir}/check_llcbrowser.rxbin"
      "${CMAKE_BINARY_DIR}/bin/llcbrowser.rxbin" llcbrowser VERBATIM)

  set(_llc_test_inputs
    ${_llc_base}
    "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin"
    "${_llc_front}/llcgrammar.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/opt/llclanguage.rxbin"
    "${CMAKE_BINARY_DIR}/langtools/compilers/common/opt/llsrcmap.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/opt/llcparse.rxbin"
    "${_llc_classic_names}")
  _llc_compile(check_levelc_promoted
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_levelc_promoted.crexx"
    opt "${_llc_test_dir}" ${_llc_test_inputs})
  set(_llc_test_link_inputs ${_llc_test_inputs})
  list(FILTER _llc_test_link_inputs INCLUDE REGEX "\\.rxbin$")
  crexx_add_tool_command(OUTPUT "${_llc_test_dir}/check_levelc_promoted-linked.rxbin"
    COMMAND $<TARGET_FILE:rxlink> -s -o "${_llc_test_dir}/check_levelc_promoted-linked"
      "${_llc_test_dir}/check_levelc_promoted.rxbin" ${_llc_test_link_inputs}
    DEPENDS rxlink ${_llc_compiled_target} "${_llc_test_dir}/check_levelc_promoted.rxbin"
      ${_llc_test_link_inputs} VERBATIM)
  add_custom_target(levelc_promoted_test_image
    DEPENDS "${_llc_test_dir}/check_levelc_promoted-linked.rxbin"
      "${_llc_test_dir}/check_llcbrowser-linked.rxbin")

  foreach(_vm rxbvm rxtvm)
    if(TARGET ${_vm})
      set(_tname "levelc_promoted_smoke_${_vm}")
      add_test(NAME ${_tname}
        COMMAND $<TARGET_FILE:${_vm}> "${_llc_test_dir}/check_levelc_promoted-linked.rxbin"
          $<TARGET_FILE:fs> -a
          --bin "${CMAKE_BINARY_DIR}/bin"
          --vm "$<TARGET_FILE:${_vm}>"
          --browser-check "${_llc_test_dir}/check_llcbrowser-linked.rxbin"
          --work "${_llc_test_dir}/work-${_vm}")
      set_tests_properties(${_tname} PROPERTIES
        PASS_REGULAR_EXPRESSION "LEVELC_PROMOTED[|]checks=[0-9]+[|]failures=0"
        FAIL_REGULAR_EXPRESSION "FAIL[|]|PANIC:"
        TIMEOUT 0
        LABELS "level-l;levelc;compiler;smoke")
      crexx_label_smoke_tests(${_tname}
        PREP_TARGETS levelc_promoted_test_image rxc rxc-c llrexx llrexx_bytecode llctarget llcbrowser
          llccompiler llcdynamic rxas rxlink library classlib rxfnsc rxunicode_core fs cstream _hash ${_vm})
    endif()
  endforeach()

  add_test(NAME levelc_product_inventory
    COMMAND ${CMAKE_COMMAND}
      -DBUILD=${CMAKE_BINARY_DIR}
      -DSUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
      -DLANGUAGES=c
      -P "${CMAKE_SOURCE_DIR}/langtools/tests/check-products.cmake")
  set_tests_properties(levelc_product_inventory PROPERTIES
    PASS_REGULAR_EXPRESSION "LEVEL_L_PRODUCTS[|]PASS"
    TIMEOUT 0
    LABELS "level-l;levelc;compiler;smoke")
  crexx_label_smoke_tests(levelc_product_inventory
    PREP_TARGETS rxc-c llrexx llrexx_bytecode llctarget llcbrowser llccompiler llcdynamic
      rxfnsl rxfnsl_analysis rxfnsl_rxas rxfnsl_rxas_assemble rxfnsl_execute
      rxlang rxlanglib rxlink rxas rxdas crexx-contract llrxastext llfileoutput llbinmeta)

  add_test(NAME levelc_package_closures
    COMMAND ${CMAKE_COMMAND}
      -DROOT=${CMAKE_SOURCE_DIR}
      -DBUILD=${CMAKE_BINARY_DIR}
      "-DSEED_FS_IMPORT=$<TARGET_PROPERTY:llpublish_imports,CREXX_SEED_FS_IMPORT>"
      "-DPROJECTOR=$<$<TARGET_EXISTS:crexx-import-image>:$<TARGET_FILE:crexx-import-image>>"
      -DCONFIG=$<CONFIG>
      -DLANGUAGES=c
      -P "${CMAKE_SOURCE_DIR}/langtools/tests/check_package_closures.cmake")
  set_tests_properties(levelc_package_closures PROPERTIES
    PASS_REGULAR_EXPRESSION "LEVEL_L_PACKAGE_CLOSURES[|]PASS"
    TIMEOUT 0
    LABELS "level-l;levelc;compiler;smoke")
  crexx_label_smoke_tests(levelc_package_closures
    PREP_TARGETS llccompiler llctarget llcompiler_target_opt ${_llc_service_prep}
      rxfnsl rxfnsl_core_imports
      rxfnsl_analysis rxfnsl_analysis_members rxfnsl_analysis_imports
      rxfnsl_rxas rxfnsl_rxas_members rxfnsl_rxas_imports
      rxfnsl_rxas_assemble rxfnsl_assemble_members rxfnsl_assemble_imports
      rxfnsl_execute rxfnsl_execute_members rxfnsl_execute_imports
      levell_base_imports llrxastext_imports llfileoutput_imports llbinmeta_imports
      llrxlink_imports crexx-import-image)
endif()
