cmake_minimum_required(VERSION 3.24)
project(RxcBoot C)

# Hand-written zero-lemon / zero-re2c ISO C99 Stage-0 Level B seed compiler.
add_library(rxc_boot_lib STATIC
        rxc_boot.h
        rxc_boot_util.c
        rxc_boot_scan.c
        rxc_boot_import.c
        rxc_boot_bind.c
        rxc_boot_body.c)

set(_rxc_boot_includes
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/platform
        ${CMAKE_SOURCE_DIR}/binutils/include
        ${CMAKE_SOURCE_DIR}/interpreter)

target_include_directories(rxc_boot_lib PRIVATE ${_rxc_boot_includes})
target_link_libraries(rxc_boot_lib PUBLIC rxbin platform)

add_executable(rxc-boot rxc_boot_main.c $<TARGET_OBJECTS:crexx_build_identity>)
target_include_directories(rxc-boot PRIVATE ${_rxc_boot_includes})
target_link_libraries(rxc-boot PRIVATE rxc_boot_lib)

set_target_properties(rxc_boot_lib rxc-boot PROPERTIES
        C_STANDARD 99
        C_STANDARD_REQUIRED YES)

if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(rxc_boot_lib PRIVATE -Wall -Wextra -Wno-unused-parameter)
    target_compile_options(rxc-boot PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
