cmake_minimum_required(VERSION 3.24)
project(crexx_bootstrap_launcher C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

get_filename_component(_crexx_repo_root "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
string(REPLACE "\\" "/" _crexx_repo_root_slash "${_crexx_repo_root}")

add_executable(crexx-dev crexx_dev_boot.c)
set_target_properties(crexx-dev PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
target_compile_definitions(crexx-dev PRIVATE
    "CREXX_DEFAULT_REPO_ROOT=\"${_crexx_repo_root_slash}\"")
if(MSVC)
    target_compile_options(crexx-dev PRIVATE /W4)
else()
    target_compile_options(crexx-dev PRIVATE -Wall -Wextra -pedantic)
endif()
