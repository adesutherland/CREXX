cmake_minimum_required(VERSION 3.24)

# Library implementation only; Level L tools, examples and tests are in langtools.
add_subdirectory(rexx)
add_subdirectory(analysis)
add_subdirectory(rxas)
option(CREXX_BUILD_TARGET_IO "Build and install the optional Level L RXAS target services and adapters" OFF)
if(CREXX_BUILD_TARGET_IO)
  add_subdirectory(target)
else()
  add_subdirectory(target EXCLUDE_FROM_ALL)
endif()
add_subdirectory(execute)
crexx_install_bytecode(rxfnsl "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin")
