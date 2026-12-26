# Use the same native client as compiler/tests in a package consumer build.
add_executable(stream_recheck EXCLUDE_FROM_ALL compiler/tests/src/test_classic_stream_lifecycle.c)
target_include_directories(stream_recheck PRIVATE interpreter third_party/avl_tree
    platform third_party/utf8 rxpa binutils/include "${CMAKE_BINARY_DIR}/generated")
target_link_libraries(stream_recheck PRIVATE rxvml rxpashim)
set_target_properties(stream_recheck PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
add_executable(stream_probe EXCLUDE_FROM_ALL .github/recheck-handles.c)
target_include_directories(stream_probe PRIVATE $<TARGET_PROPERTY:stream_recheck,INCLUDE_DIRECTORIES>)
target_link_libraries(stream_probe PRIVATE rxvml rxpashim)
set_target_properties(stream_probe PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
