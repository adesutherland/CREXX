cmake_minimum_required(VERSION 3.24)

# Research extends the target constraints. The production package owns the
# catalogue, codec, resolved graph and capsule modules used by both packages.
set(_production "${CMAKE_BINARY_DIR}/lib/rxfnsl/rxas")
set(_imports "${CMAKE_CURRENT_BINARY_DIR}/imports")
crexx_add_import_root(rrxas_constraints_imports DIRECTORY "${_imports}"
  OUTPUT_VARIABLE _import_files FILES
    "${CMAKE_BINARY_DIR}/bin/library.rxbin"
    "${CMAKE_BINARY_DIR}/lib/rxfnsl/rexx/lllimits.rxbin"
    "${_production}/llrxascatalog.rxbin"
  DEPENDS library rxfnsl_lllimits rxfnsl_rxas)
set(_flags)
if(CREXX_LEVEL_L_NOOPT)
  list(APPEND _flags -n)
endif()
set(_constraints "${CMAKE_CURRENT_BINARY_DIR}/llrxas.rxbin")
crexx_add_fixture_command(OUTPUT "${_constraints}"
  COMMAND $<TARGET_FILE:rxc> ${_flags} -x --no-exe-import -i "${_imports}" -o llrxas
    "${CMAKE_CURRENT_SOURCE_DIR}/llrxas.crexx"
  COMMAND $<TARGET_FILE:rxas> ${_flags} llrxas
  DEPENDS rxc rxas rrxas_constraints_imports ${_import_files}
    "${CMAKE_CURRENT_SOURCE_DIR}/llrxas.crexx"
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
set(_bins "${_constraints}")
foreach(_module llrxascatalog llrxbin llrxgraph llrxi1capsule llrxi1splice)
  list(APPEND _bins "${_production}/${_module}.rxbin")
endforeach()
rrxas_link_package(rrxas_constraints rxfnsl-research-rxas ${_bins})
