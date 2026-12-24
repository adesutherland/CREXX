# Stage the DLLs imported by this build's LLVM backend for the adjacent loader.
cmake_minimum_required(VERSION 3.24)
include("${CMAKE_CURRENT_LIST_DIR}/../../rxpa/RuntimePackagePaths.cmake" NO_POLICY_SCOPE)
set(CMAKE_GET_RUNTIME_DEPENDENCIES_PLATFORM "windows+pe")
set(CMAKE_GET_RUNTIME_DEPENDENCIES_TOOL objdump)
set(CMAKE_GET_RUNTIME_DEPENDENCIES_COMMAND "${objdump}")
get_filename_component(bin "${backend}" DIRECTORY)
# A failed rescan must not leave a previous install inventory available.
file(REMOVE "${inventory}")
file(GET_RUNTIME_DEPENDENCIES MODULES "${backend}"
    DIRECTORIES "${bin}" "${compiler_bin}" "${llvm_bin}"
    PRE_EXCLUDE_REGEXES "^api-ms-" "^ext-ms-"
    POST_EXCLUDE_REGEXES "${crexx_windows_system_dll_regex}"
    RESOLVED_DEPENDENCIES_VAR runtime_dlls)

set(staged "")
foreach(dll IN LISTS runtime_dlls)
    get_filename_component(name "${dll}" NAME)
    file(COPY_FILE "${dll}" "${bin}/${name}" ONLY_IF_DIFFERENT)
    string(APPEND staged "${bin}/${name}\n")
endforeach()
file(WRITE "${inventory}" "${staged}")
