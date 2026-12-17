cmake_minimum_required(VERSION 3.24)
include("${CMAKE_CURRENT_LIST_DIR}/common.cmake")

# The former native SSA pass is retired. Both assembler front ends must
# still accept the 64-copy input and publish a complete RXBIN 008 header.
foreach(tool IN ITEMS BOOT RXAS)
    run("${${tool}}" -o "${tool}.rxbin" "${CMAKE_CURRENT_LIST_DIR}/copy_growth.rxas")
    file(READ "${root}/boot/${tool}.rxbin" header LIMIT 64 HEX)
    string(LENGTH "${header}" header_digits)
    # Magic, 64-byte header and zero flags, followed by the image length.
    # The module count is one and the section directory starts at byte 64.
    if(NOT header_digits EQUAL 128)
        fail("${tool} wrote a truncated RXBIN header")
    endif()
    string(SUBSTRING "${header}" 56 24 module_directory)
    if(NOT header MATCHES "^63526558783030384000000000000000" OR
       NOT module_directory STREQUAL "010000004000000000000000")
        fail("${tool} did not publish a single-module RXBIN 008 header")
    endif()
endforeach()
file(REMOVE_RECURSE "${root}")
