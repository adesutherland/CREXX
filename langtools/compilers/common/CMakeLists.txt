cmake_minimum_required(VERSION 3.24)

# Shared pure-Rexx compiler support modules (100% options levelb, zero native plugins).
set(_llcomp_common_modes opt)
if(BUILD_TESTING)
  list(APPEND _llcomp_common_modes noopt)
endif()

set(_llcomp_base "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin")
set(_llcomp_text "${CMAKE_BINARY_DIR}/langtools/common/llrxastext.rxbin"
  "${CMAKE_BINARY_DIR}/langtools/common/llbinmeta.rxbin")

function(_llcomp_compile_common NAME MODE DIRECTORY)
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
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/langtools/common/llrxastext.rxbin")
      list(APPEND _producers llrxastext)
    elseif(_file STREQUAL "${CMAKE_BINARY_DIR}/langtools/common/llbinmeta.rxbin")
      list(APPEND _producers llbinmeta)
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
  crexx_add_tool_command(OUTPUT "${DIRECTORY}/${NAME}.rxbin" "${DIRECTORY}/${NAME}.rxas"
    COMMAND $<TARGET_FILE:rxc-b> ${_flags} -x --no-exe-import -i "${DIRECTORY}/imports-${NAME}"
      -o "${DIRECTORY}/${NAME}" "${CMAKE_CURRENT_SOURCE_DIR}/${NAME}.crexx"
    COMMAND $<TARGET_FILE:rxas> ${_flags} "${DIRECTORY}/${NAME}"
    DEPENDS rxc-b rxas ${_key}_imports ${_imports} "${CMAKE_CURRENT_SOURCE_DIR}/${NAME}.crexx" VERBATIM)
  add_custom_target(${_key}_module DEPENDS "${DIRECTORY}/${NAME}.rxbin" "${DIRECTORY}/${NAME}.rxas")
  add_custom_target(llcomp_common_${NAME}_${MODE} DEPENDS "${DIRECTORY}/${NAME}.rxbin")
  add_dependencies(llcomp_common_${NAME}_${MODE} ${_key}_module)
endfunction()

foreach(_mode IN LISTS _llcomp_common_modes)
  set(_cdir "${CMAKE_CURRENT_BINARY_DIR}/${_mode}")
  _llcomp_compile_common(llscalar ${_mode} "${_cdir}" ${_llcomp_base})
  _llcomp_compile_common(lltypedimports ${_mode} "${_cdir}" ${_llcomp_base} "${CMAKE_BINARY_DIR}/langtools/common/llbinmeta.rxbin")
  _llcomp_compile_common(llsrcmap ${_mode} "${_cdir}" ${_llcomp_base})
  _llcomp_compile_common(llprojdeps ${_mode} "${_cdir}" ${_llcomp_base})
  _llcomp_compile_common(lldynamicbudget ${_mode} "${_cdir}" "${CMAKE_BINARY_DIR}/bin/library.rxbin")
  _llcomp_compile_common(lldynamicobserve ${_mode} "${_cdir}" ${_llcomp_base}
    "${_cdir}/llsrcmap.rxbin" "${_cdir}/lltypedimports.rxbin")
endforeach()
