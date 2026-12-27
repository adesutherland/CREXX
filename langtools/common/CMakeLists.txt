# The linker needs atomic publication before a linked library or LLIR exists.
# Keep this small member independent and include it in the public I/O package.
get_target_property(_seed_library library-unlinked CREXX_SEED_INPUTS)
set(_publisher "${CMAKE_CURRENT_BINARY_DIR}/llpublish.rxbin")
crexx_add_import_root(llpublish_imports DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/llpublish-imports"
  OUTPUT_VARIABLE _interfaces FILES "${_seed_library}" "${_seed_fs_import}"
  DEPENDS library-unlinked ${_seed_fs})
set_property(TARGET llpublish_imports PROPERTY CREXX_SEED_FS_IMPORT "${_seed_fs_import}")
crexx_add_tool_command(OUTPUT "${_publisher}"
  COMMAND $<TARGET_FILE:rxc-b> -x --no-exe-import -i "${CMAKE_CURRENT_BINARY_DIR}/llpublish-imports"
    -o llpublish "${CMAKE_CURRENT_SOURCE_DIR}/llpublish.crexx"
  COMMAND $<TARGET_FILE:rxas> llpublish
  DEPENDS rxc-b rxas llpublish_imports ${_interfaces} llpublish.crexx VERBATIM)
add_custom_target(llpublish DEPENDS "${_publisher}")

# Single build-dir producer for rxfnsl-rxas-free VM core & signal declarations.
get_property(_coredecl_inputs GLOBAL PROPERTY CREXX_RXAS_CATALOG_INPUTS)
set(_coredecl_source "${CMAKE_CURRENT_BINARY_DIR}/llcoredecl.crexx")
crexx_add_tool_command(OUTPUT "${_coredecl_source}"
  COMMAND $<TARGET_FILE:llrxascataloggen> --core-decl "${_coredecl_source}"
  DEPENDS llrxascataloggen ${_coredecl_inputs} VERBATIM)
add_custom_target(llcoredecl_source DEPENDS "${_coredecl_source}")

# Only the I/O package participates in bringing up the tools. Build
# independent SDK helpers against the actual product with the new assembler.
foreach(_module llfileoutput llrxastext llbinmeta llcoredecl)
  set(_stem "${CMAKE_CURRENT_BINARY_DIR}/${_module}")
  set(_object "${_stem}")
  set(_module_source "${CMAKE_CURRENT_SOURCE_DIR}/${_module}.crexx")
  set(_module_source_deps "${_module}.crexx")
  if(_module STREQUAL "llfileoutput")
    set(CREXX_BOOTSTRAP_PRODUCERS ON)
    set(_deps seed_library seed_rxfnsl llpublish ${_seed_fs})
    set(_files "${_stage_bin}/library.rxbin" "${_stage_bin}/rxfnsl.rxbin"
      "${_publisher}" "${_seed_fs_import}")
    set(_object "${CMAKE_CURRENT_BINARY_DIR}/members/llfileoutput")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/members")
    crexx_add_tool_command(OUTPUT "${_stem}.rxbin"
      COMMAND $<TARGET_FILE:rxlink> -i -o "${_stem}" "${_object}.rxbin" "${_publisher}"
      DEPENDS rxlink llpublish "${_object}.rxbin" "${_publisher}" VERBATIM)
  elseif(_module STREQUAL "llcoredecl")
    set(CREXX_BOOTSTRAP_PRODUCERS OFF)
    set(_deps library)
    set(_files "${CMAKE_BINARY_DIR}/bin/library.rxbin")
    set(_module_source "${_coredecl_source}")
    set(_module_source_deps llcoredecl_source "${_coredecl_source}")
  else()
    set(CREXX_BOOTSTRAP_PRODUCERS OFF)
    set(_deps library rxfnsl)
    set(_files "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin")
  endif()
  crexx_add_import_root(${_module}_imports DIRECTORY "${_stem}-imports"
    OUTPUT_VARIABLE _imports FILES ${_files} DEPENDS ${_deps})
  crexx_add_tool_command(OUTPUT "${_object}.rxbin"
    COMMAND $<TARGET_FILE:rxc-b> -x --no-exe-import -i "${_stem}-imports"
      -o "${_object}" "${_module_source}"
    COMMAND $<TARGET_FILE:rxas> "${_object}"
    DEPENDS rxc-b rxas ${_module}_imports ${_imports} ${_module_source_deps} VERBATIM)
  add_custom_target(${_module} ALL DEPENDS "${_stem}.rxbin")
  install(FILES "${_stem}.rxbin" DESTINATION bin)
endforeach()
