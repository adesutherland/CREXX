# The linker needs atomic publication before a linked library or LLIR exists.
# Keep this small member independent and include it in the public I/O package.
get_target_property(_seed_library library-unlinked CREXX_SEED_INPUTS)
set(_publisher "${CMAKE_CURRENT_BINARY_DIR}/llpublish.rxbin")
crexx_resolve_producer(_seed_fs fs)
if(_seed_fs STREQUAL "crexx-host-fs")
  get_target_property(_seed_plugin ${_seed_fs} IMPORTED_LOCATION)
else()
  set(_seed_plugin "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin")
endif()
crexx_add_import_root(llpublish_imports DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/llpublish-imports"
  OUTPUT_VARIABLE _interfaces FILES "${_seed_library}" "${_seed_plugin}"
  DEPENDS library-unlinked ${_seed_fs})
set_property(TARGET llpublish_imports PROPERTY CREXX_SEED_FS_PLUGIN "${_seed_plugin}")
crexx_add_tool_command(OUTPUT "${_publisher}"
  COMMAND $<TARGET_FILE:rxc> -x --no-exe-import -i "${CMAKE_CURRENT_BINARY_DIR}/llpublish-imports"
    -o llpublish "${CMAKE_CURRENT_SOURCE_DIR}/llpublish.crexx"
  COMMAND $<TARGET_FILE:rxas> llpublish
  DEPENDS rxc rxas llpublish_imports ${_interfaces} llpublish.crexx VERBATIM)
add_custom_target(llpublish DEPENDS "${_publisher}")

# Only the I/O package participates in bringing up the tools. Build
# independent SDK helpers against the actual product with the new assembler.
foreach(_module llfileoutput llrxastext llbinmeta)
  set(_stem "${CMAKE_CURRENT_BINARY_DIR}/${_module}")
  set(_object "${_stem}")
  if(_module STREQUAL "llfileoutput")
    set(CREXX_BOOTSTRAP_PRODUCERS ON)
    set(_deps seed_library seed_rxfnsl llpublish ${_seed_fs})
    set(_files "${_stage_bin}/library.rxbin" "${_stage_bin}/rxfnsl.rxbin"
      "${_publisher}" "${_seed_plugin}")
    set(_object "${CMAKE_CURRENT_BINARY_DIR}/members/llfileoutput")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/members")
    crexx_add_tool_command(OUTPUT "${_stem}.rxbin"
      COMMAND $<TARGET_FILE:rxlink> -i -o "${_stem}" "${_object}.rxbin" "${_publisher}"
      DEPENDS rxlink llpublish "${_object}.rxbin" "${_publisher}" VERBATIM)
  else()
    set(CREXX_BOOTSTRAP_PRODUCERS OFF)
    set(_deps library rxfnsl)
    set(_files "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin")
  endif()
  crexx_add_import_root(${_module}_imports DIRECTORY "${_stem}-imports"
    OUTPUT_VARIABLE _imports FILES ${_files} DEPENDS ${_deps})
  crexx_add_tool_command(OUTPUT "${_object}.rxbin"
    COMMAND $<TARGET_FILE:rxc> -x --no-exe-import -i "${_stem}-imports"
      -o "${_object}" "${CMAKE_CURRENT_SOURCE_DIR}/${_module}.crexx"
    COMMAND $<TARGET_FILE:rxas> "${_object}"
    DEPENDS rxc rxas ${_module}_imports ${_imports} "${_module}.crexx" VERBATIM)
  add_custom_target(${_module} ALL DEPENDS "${_stem}.rxbin")
  install(FILES "${_stem}.rxbin" DESTINATION bin)
endforeach()
