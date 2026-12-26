cmake_minimum_required(VERSION 3.24)

add_subdirectory(common)
# Stage 1 also configures levelb. Register this binary directory separately
# so QA and tool dependency traversal visit the product targets exactly once.
crexx_add_staged_subdirectory(levelb)
add_subdirectory(levelc)
add_subdirectory(levelg)
