cmake_minimum_required(VERSION 3.24)

# Library implementation only; Level L tools, examples and tests are in langtools.
crexx_add_staged_subdirectory(rexx)
crexx_add_staged_subdirectory(rxas)
crexx_add_staged_subdirectory(assemble)
crexx_add_staged_subdirectory(analysis)
if(NOT CREXX_BOOTSTRAP_PRODUCERS)
  add_subdirectory(execute)
  crexx_install_bytecode(rxfnsl "${_stage_bin}/rxfnsl.rxbin")
endif()
