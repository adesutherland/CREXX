cmake_minimum_required(VERSION 3.24)

# Shared pure-Rexx compiler support modules (100% options levelb).
set(_llcomp_common_modes opt)
if(BUILD_TESTING)
  list(APPEND _llcomp_common_modes noopt)
endif()

set(_llcomp_base "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin")
set(_llcomp_io "${CMAKE_BINARY_DIR}/langtools/common/llfileoutput.rxbin")
set(_llcomp_text "${CMAKE_BINARY_DIR}/langtools/common/llrxastext.rxbin"
  "${CMAKE_BINARY_DIR}/langtools/common/llbinmeta.rxbin"
  "${CMAKE_BINARY_DIR}/langtools/common/llcoredecl.rxbin")

set(_llcomp_fs_import "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin")
if(CREXX_RXBIN_HOST AND DEFINED _seed_fs_import AND NOT _seed_fs_import STREQUAL "")
  set(_llcomp_fs_import "${_seed_fs_import}")
endif()

function(_llcomp_compile_common NAME SOURCE MODE DIRECTORY)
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
  add_custom_target(llcomp_common_${NAME}_${MODE} DEPENDS "${DIRECTORY}/${NAME}.rxbin")
  add_dependencies(llcomp_common_${NAME}_${MODE} ${_key}_module)
endfunction()

foreach(_mode IN LISTS _llcomp_common_modes)
  set(_cdir "${CMAKE_CURRENT_BINARY_DIR}/${_mode}")
  _llcomp_compile_common(llscalar "${CMAKE_CURRENT_SOURCE_DIR}/llscalar.crexx" ${_mode} "${_cdir}" ${_llcomp_base})
  _llcomp_compile_common(lltypedimports "${CMAKE_CURRENT_SOURCE_DIR}/lltypedimports.crexx" ${_mode} "${_cdir}"
    ${_llcomp_base} "${CMAKE_BINARY_DIR}/langtools/common/llbinmeta.rxbin")
  _llcomp_compile_common(llsrcmap "${CMAKE_CURRENT_SOURCE_DIR}/llsrcmap.crexx" ${_mode} "${_cdir}" ${_llcomp_base})
  _llcomp_compile_common(llprojdeps "${CMAKE_CURRENT_SOURCE_DIR}/llprojdeps.crexx" ${_mode} "${_cdir}" ${_llcomp_base})
  _llcomp_compile_common(llsymbols "${CMAKE_CURRENT_SOURCE_DIR}/llsymbols.crexx" ${_mode} "${_cdir}"
    ${_llcomp_base} "${CMAKE_BINARY_DIR}/langtools/common/llbinmeta.rxbin"
    "${CMAKE_BINARY_DIR}/langtools/common/llcoredecl.rxbin" "${_llcomp_fs_import}")
  _llcomp_compile_common(llcompile "${CMAKE_CURRENT_SOURCE_DIR}/llcompile.crexx" ${_mode} "${_cdir}"
    ${_llcomp_base} "${_cdir}/llsrcmap.rxbin")
  _llcomp_compile_common(llprojectcli "${CMAKE_CURRENT_SOURCE_DIR}/llprojectcli.crexx" ${_mode} "${_cdir}"
    ${_llcomp_base} "${_llcomp_io}" "${_llcomp_fs_import}" "${_cdir}/llprojdeps.rxbin" "${_cdir}/llcompile.rxbin")
  _llcomp_compile_common(lldynamicbudget "${CMAKE_CURRENT_SOURCE_DIR}/lldynamicbudget.crexx" ${_mode} "${_cdir}"
    "${CMAKE_BINARY_DIR}/bin/library.rxbin")
  _llcomp_compile_common(lldynamicobserve "${CMAKE_CURRENT_SOURCE_DIR}/lldynamicobserve.crexx" ${_mode} "${_cdir}"
    ${_llcomp_base} "${_cdir}/llsrcmap.rxbin" "${_cdir}/lltypedimports.rxbin")
endforeach()

if(BUILD_TESTING)
  _llcomp_compile_common(bg_test_harness
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/bg_test_harness.crexx"
    opt "${CMAKE_CURRENT_BINARY_DIR}/tests"
    "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${_llcomp_fs_import}")
endif()
