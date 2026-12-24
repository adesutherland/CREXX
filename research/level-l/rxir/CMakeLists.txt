cmake_minimum_required(VERSION 3.20)

# This directory can be configured alone or selected by the parent research
# option. It does not fetch/build LLVM or modify existing compiler products.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(crexx_rxir LANGUAGES C CXX)
endif()
find_package(MLIR REQUIRED CONFIG)

add_executable(rxir-opt
  native/rxir-opt.cpp
  native/LlirImage.cpp
  native/RxirDialect.cpp)
target_compile_features(rxir-opt PRIVATE cxx_std_17)
# The parent C toolchain adds a generated directory containing a text file
# named "version". Inheriting it would shadow the C++ standard <version> header.
# This component uses only its local headers and the installed MLIR/LLVM API.
set_property(TARGET rxir-opt PROPERTY INCLUDE_DIRECTORIES "")
target_include_directories(rxir-opt SYSTEM PRIVATE ${MLIR_INCLUDE_DIRS} ${LLVM_INCLUDE_DIRS})
separate_arguments(RXIR_LLVM_DEFINITIONS NATIVE_COMMAND "${LLVM_DEFINITIONS}")
target_compile_options(rxir-opt PRIVATE ${RXIR_LLVM_DEFINITIONS})
if(TARGET MLIR)
  target_link_libraries(rxir-opt PRIVATE MLIR LLVM)
else()
  target_link_libraries(rxir-opt PRIVATE MLIRIR MLIRPass MLIRTransforms LLVMSupport)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(rxir-opt PRIVATE -Wall -Wextra -Wpedantic)
endif()

include(ResearchDriver.cmake)
