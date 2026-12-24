# Detached research adapter for the historical native metadata and recipe interfaces.
add_executable(rrxaspost-image EXCLUDE_FROM_ALL linker/rxlink_post_image.c linker/rxdadism.c)
target_link_libraries(rrxaspost-image PRIVATE rxaslib rxbin avl_tree platform)
target_include_directories(rrxaspost-image PRIVATE
        "${CMAKE_SOURCE_DIR}/assembler"
        "${CMAKE_SOURCE_DIR}/binutils/include")
set_target_properties(rrxaspost-image PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/research/level-l/native-tools")
