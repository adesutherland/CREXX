cmake_minimum_required(VERSION 3.24)

set(_ll_flags)
if(CREXX_LEVEL_L_NOOPT)
  list(APPEND _ll_flags -n)
endif()

# A primitive tool-only emitter precedes the Level L core it generates. Never
# add it or its receiving build driver to the runtime module inventory below.
set(_ll_kernel_root "${CMAKE_CURRENT_BINARY_DIR}/generator")
set(_ll_kernel_module "${_ll_kernel_root}/lllrgen.rxbin")
set(_ll_kernel_driver "${_ll_kernel_root}/lllr-bootstrap-linked.rxbin")
set(_ll_kernel_source "${_ll_kernel_root}/lllr.crexx")
set(_ll_kernel_stamp "${_ll_kernel_source}.generation.qa-output")
set(_ll_kernel_prepare "${CMAKE_CURRENT_SOURCE_DIR}/generator/prepare-lllr.cmake")
crexx_add_import_root(lllrgen_base_imports
  DIRECTORY "${_ll_kernel_root}/base-imports" OUTPUT_VARIABLE _ll_kernel_base_imports
  FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin" DEPENDS library)
crexx_add_fixture_command(OUTPUT "${_ll_kernel_module}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${_ll_kernel_root}"
  COMMAND $<TARGET_FILE:rxc> ${_ll_flags} -x --no-exe-import
    -i "${_ll_kernel_root}/base-imports" -o "${_ll_kernel_root}/lllrgen"
    "${CMAKE_CURRENT_SOURCE_DIR}/generator/lllrgen.crexx"
  COMMAND $<TARGET_FILE:rxas> ${_ll_flags} "${_ll_kernel_root}/lllrgen"
  DEPENDS rxc rxas lllrgen_base_imports ${_ll_kernel_base_imports}
    "${CMAKE_CURRENT_SOURCE_DIR}/generator/lllrgen.crexx" VERBATIM)
add_custom_target(lllrgen DEPENDS "${_ll_kernel_module}")
set_property(TARGET lllrgen PROPERTY CREXX_BYTECODE_IMAGE "${_ll_kernel_module}")
crexx_add_import_root(lllr_bootstrap_imports
  DIRECTORY "${_ll_kernel_root}/driver-imports" OUTPUT_VARIABLE _ll_kernel_driver_imports
  FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${_ll_kernel_module}"
  DEPENDS library lllrgen)
crexx_add_fixture_command(OUTPUT "${_ll_kernel_driver}"
  COMMAND $<TARGET_FILE:rxc> ${_ll_flags} -x --no-exe-import
    -i "${_ll_kernel_root}/driver-imports" -o "${_ll_kernel_root}/lllr-bootstrap"
    "${CMAKE_CURRENT_SOURCE_DIR}/generator/lllr-bootstrap.crexx"
  COMMAND $<TARGET_FILE:rxas> ${_ll_flags} "${_ll_kernel_root}/lllr-bootstrap"
  COMMAND $<TARGET_FILE:rxlink> -s -o "${_ll_kernel_root}/lllr-bootstrap-linked"
    "${_ll_kernel_root}/lllr-bootstrap" "${_ll_kernel_module}"
    "${CMAKE_BINARY_DIR}/bin/library.rxbin"
  DEPENDS rxc rxas rxlink lllr_bootstrap_imports ${_ll_kernel_driver_imports}
    "${CMAKE_CURRENT_SOURCE_DIR}/generator/lllr-bootstrap.crexx" VERBATIM)
set(_ll_kernel_prepare_args -DVM=$<TARGET_FILE:rxbvm> -DDRIVER=${_ll_kernel_driver}
  -DTEMPLATE=${CMAKE_CURRENT_SOURCE_DIR}/lllr.crexx -DOUTPUT=${_ll_kernel_source})
crexx_add_fixture_command(OUTPUT "${_ll_kernel_stamp}" BYPRODUCTS "${_ll_kernel_source}"
  COMMAND ${CMAKE_COMMAND} ${_ll_kernel_prepare_args} -P "${_ll_kernel_prepare}"
  COMMAND ${CMAKE_COMMAND} -E touch "${_ll_kernel_stamp}"
  DEPENDS rxbvm "${_ll_kernel_driver}" "${CMAKE_CURRENT_SOURCE_DIR}/lllr.crexx" "${_ll_kernel_prepare}"
  VERBATIM)
if(CMAKE_GENERATOR MATCHES "^Ninja")
  add_custom_target(lllr_kernel_source DEPENDS "${_ll_kernel_stamp}")
else()
  add_custom_target(lllr_kernel_source
    COMMAND ${CMAKE_COMMAND} ${_ll_kernel_prepare_args} -DONLY_IF_MISSING=ON
      -P "${_ll_kernel_prepare}"
    DEPENDS "${_ll_kernel_stamp}" VERBATIM)
endif()

set(RXFNSL_REXX_MODULES
  lllimits llprepared lludata llproperties llir llirservices
  llcore llcheck llcap llcfg lllr llmunch llproject llstage llcharset
  lllextransport llregular llcomments llsource llpeg llforest llearley llpratt llregional lllanguage llrecover lltree llast llrecords llannotation llflow
)

set(RXFNSL_REXX_BINS)
set(RXFNSL_REXX_TARGETS)
foreach(_module IN LISTS RXFNSL_REXX_MODULES)
  list(APPEND RXFNSL_REXX_BINS "${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin")
  # Independent Make import roots must wait for one canonical producer.
  add_custom_target(rxfnsl_${_module}
    DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/${_module}.rxbin")
  list(APPEND RXFNSL_REXX_TARGETS rxfnsl_${_module})
endforeach()
add_dependencies(rxfnsl_lllr lllr_kernel_source)

set(_rxfnsl_import_root "${CMAKE_CURRENT_BINARY_DIR}/imports")
crexx_add_import_root(rxfnsl_imports
  DIRECTORY "${_rxfnsl_import_root}"
  OUTPUT_VARIABLE _rxfnsl_import_files
  FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin"
  DEPENDS library
  COMMENT "Staging deterministic Level L imports ...")

include("${CMAKE_CURRENT_SOURCE_DIR}/../unicode/Properties.cmake")

set(RXFNSL_DEPS_llirservices llir)
set(RXFNSL_DEPS_llcore llprepared)
set(RXFNSL_DEPS_llproperties lludata llcharset)
set(RXFNSL_DEPS_llcheck llcore lllimits)
set(RXFNSL_DEPS_llcap llcore llcheck)
set(RXFNSL_DEPS_llcfg llcore llcheck lllimits llprepared)
set(RXFNSL_DEPS_lllr lllimits llcore llcheck llcap llcfg llprepared llast llrecords)
set(RXFNSL_DEPS_llmunch lllimits llcore llprepared)
set(RXFNSL_DEPS_llproject lllimits llcore llprepared)
set(RXFNSL_DEPS_llstage lllimits llcore llprepared)
set(RXFNSL_DEPS_llcharset llcore)
set(RXFNSL_DEPS_llregular llcore llmunch lllimits lllextransport)
set(RXFNSL_DEPS_llpeg lllimits llcore llcheck llcap)
set(RXFNSL_DEPS_llearley lllimits llcore llcfg llcheck llcap llforest)
set(RXFNSL_DEPS_llpratt lllimits llcore llcheck llcap)
set(RXFNSL_DEPS_llregional lllimits llcore llcfg llpratt lllr)
set(RXFNSL_DEPS_lllanguage lllimits llcore llcfg lllr llpeg llearley llforest llpratt llregional llproject llmunch llstage llsource llcomments llast llprepared llrecords)
set(RXFNSL_DEPS_llrecover lllimits llcore lllanguage llmunch llsource llast)
set(RXFNSL_DEPS_llcomments llmunch lllimits llprepared)
set(RXFNSL_DEPS_llsource lllimits llcomments)
set(RXFNSL_DEPS_lltree llcore lllimits)
set(RXFNSL_DEPS_llast llcore lltree lllimits llprepared)
set(RXFNSL_DEPS_llrecords llcfg llast llcore lllimits)
set(RXFNSL_DEPS_llannotation llast)
set(RXFNSL_DEPS_llflow llast llsource)
foreach(_binfile IN LISTS RXFNSL_REXX_BINS)
  get_filename_component(_basename "${_binfile}" NAME_WE)

  # Existing public RXAS task metadata provides the bootstrap-safe sealing
  # boundary. This module has no classlib or source-compiler dependency.
  if(_basename STREQUAL "lllextransport")
    crexx_add_fixture_command(
      OUTPUT "${_binfile}"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/lllextransport.rxas"
        "${CMAKE_CURRENT_BINARY_DIR}/lllextransport.rxas"
      COMMAND $<TARGET_FILE:rxas> ${_ll_flags}
        "${CMAKE_CURRENT_BINARY_DIR}/lllextransport"
      DEPENDS rxas "${CMAKE_CURRENT_SOURCE_DIR}/lllextransport.rxas"
      VERBATIM)
    continue()
  endif()

  set(_module_source "${CMAKE_CURRENT_SOURCE_DIR}/${_basename}.crexx")
  if(_basename STREQUAL "lllr")
    set(_module_source "${_ll_kernel_source}")
  endif()
  if(_basename STREQUAL "lludata")
    set(_module_source "${_ll_data_source}")
  endif()
  set(_source_root "${CMAKE_CURRENT_BINARY_DIR}/source/${_basename}")
  # Imported inline bodies and attribute types can refer to a dependency's
  # own imports. Stage that declared closure, never the active output folder.
  set(_module_dep_names ${RXFNSL_DEPS_${_basename}})
  set(_pending_deps ${_module_dep_names})
  while(_pending_deps)
    list(POP_FRONT _pending_deps _dep)
    foreach(_transitive IN LISTS RXFNSL_DEPS_${_dep})
      if(NOT _transitive IN_LIST _module_dep_names)
        list(APPEND _module_dep_names "${_transitive}")
        list(APPEND _pending_deps "${_transitive}")
      endif()
    endforeach()
  endwhile()
  set(_module_deps)
  set(_module_dep_targets)
  foreach(_dep IN LISTS _module_dep_names)
    list(APPEND _module_deps "${CMAKE_CURRENT_BINARY_DIR}/${_dep}.rxbin")
    list(APPEND _module_dep_targets rxfnsl_${_dep})
  endforeach()
  set(_module_import_root "${CMAKE_CURRENT_BINARY_DIR}/imports/${_basename}")
  crexx_add_import_root(rxfnsl_${_basename}_imports
    DIRECTORY "${_module_import_root}"
    OUTPUT_VARIABLE _module_import_files
    FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin" ${_module_deps}
    DEPENDS library ${_module_dep_targets}
    COMMENT "Staging deterministic Level L imports for ${_basename} ...")
  crexx_add_fixture_command(
    OUTPUT "${_binfile}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_source_root}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${_module_source}" "${_source_root}/${_basename}.crexx"
    COMMAND $<TARGET_FILE:rxc>
            ${_ll_flags} -x
            --no-exe-import
            -i "${_module_import_root}"
            -o "${_basename}"
            "${_source_root}/${_basename}.crexx"
    COMMAND $<TARGET_FILE:rxas> ${_ll_flags} "${_basename}"
    DEPENDS
      "${_module_source}"
      rxfnsl_${_basename}_imports
      ${_module_import_files}
      rxc
      rxas
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    COMMENT "cREXX compile and assemble ${_basename} ..."
    VERBATIM
  )
endforeach()

set(_rxfnsl_link_root "${CMAKE_CURRENT_BINARY_DIR}/linked")
set(_rxfnsl_link_image "${_rxfnsl_link_root}/rxfnsl.rxbin")
set(_rxfnsl_publish_image "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin")
set(_rxfnsl_publish_temp "${CMAKE_CURRENT_BINARY_DIR}/publish/rxfnsl.rxbin.tmp")
set(_rxfnsl_control_file "${CMAKE_CURRENT_BINARY_DIR}/rxfnsl_link_$<CONFIG>.ctl")
string(CONCAT _rxfnsl_control_text
  "* Auto-generated control file for the consolidated cREXX Level L library\n")
foreach(_module_bin IN LISTS RXFNSL_REXX_BINS)
  string(APPEND _rxfnsl_control_text "INPUT ${_module_bin}\n")
endforeach()
foreach(_selector IN LISTS RXFNSL_REXX_MODULES)
  string(APPEND _rxfnsl_control_text "INCLUDE ${_selector}\n")
endforeach()
string(APPEND _rxfnsl_control_text
  "PRESERVE INLINE\n"
  "$<$<NOT:$<CONFIG:Debug>>:STRIP SOURCE\n>"
  "OUTPUT ${_rxfnsl_link_root}/rxfnsl\n")

file(GENERATE OUTPUT "${_rxfnsl_control_file}" CONTENT "${_rxfnsl_control_text}")

crexx_add_fixture_command(
  OUTPUT "${_rxfnsl_link_image}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${_rxfnsl_link_root}"
  COMMAND $<TARGET_FILE:rxlink> -c "${_rxfnsl_control_file}"
  DEPENDS rxlink ${RXFNSL_REXX_BINS} "${_rxfnsl_control_file}"
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
  COMMENT "cREXX Linked Level L Library Image ..."
  VERBATIM
)

add_custom_command(OUTPUT "${_rxfnsl_publish_image}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/publish"
  COMMAND ${CMAKE_COMMAND} -E copy "${_rxfnsl_link_image}" "${_rxfnsl_publish_temp}"
  COMMAND ${CMAKE_COMMAND} -E rename "${_rxfnsl_publish_temp}" "${_rxfnsl_publish_image}"
  DEPENDS "${_rxfnsl_link_image}" VERBATIM)
add_custom_target(rxfnsl ALL
  DEPENDS "${_rxfnsl_publish_image}"
)

add_dependencies(rxfnsl library ${RXFNSL_REXX_TARGETS})
set(RXFNSL_BASE_BINS "${RXFNSL_REXX_BINS}" PARENT_SCOPE)
