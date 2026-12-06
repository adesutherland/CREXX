# Optional research-only image adapter; never installed with the main tools.
add_executable(llrxaspost-image EXCLUDE_FROM_ALL linker/rxlink_post_image.c)
target_link_libraries(llrxaspost-image PRIVATE rxdaslib)
target_include_directories(llrxaspost-image PRIVATE
        "${CMAKE_SOURCE_DIR}/disassembler"
        "${CMAKE_SOURCE_DIR}/binutils/include")
set_target_properties(llrxaspost-image PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/research/level-l/native-tools")
