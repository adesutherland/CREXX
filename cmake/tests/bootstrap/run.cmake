cmake_minimum_required(VERSION 3.24)

# Snapshot the working files, including new build rules awaiting commit. A
# normal file copy isolates both timestamp probes from the developer checkout.
execute_process(COMMAND "${GIT}" ls-files -co --exclude-standard -- . ":!research"
    WORKING_DIRECTORY "${SOURCE}" OUTPUT_VARIABLE names COMMAND_ERROR_IS_FATAL ANY)
string(REPLACE "\n" ";" names "${names}")
string(RANDOM LENGTH 16 nonce)
set(work "${CMAKE_CURRENT_BINARY_DIR}/work-${nonce}")
if(EXISTS "${work}" OR IS_SYMLINK "${work}")
    message(FATAL_ERROR "Bootstrap test directory already exists: ${work}")
endif()
message(STATUS "Bootstrap test directory: ${work}")
file(MAKE_DIRECTORY "${work}/source")
foreach(name IN LISTS names)
    if(NOT name STREQUAL "" AND EXISTS "${SOURCE}/${name}")
        get_filename_component(parent "${name}" DIRECTORY)
        file(COPY "${SOURCE}/${name}" DESTINATION "${work}/source/${parent}")
    endif()
endforeach()
file(WRITE "${work}/.bootstrap-test" "${nonce}")
execute_process(COMMAND "${CMAKE_COMMAND}" "-DNINJA=${NINJA}" "-DCONFIG=${CONFIG}"
    "-DJOBS=${JOBS}" -P "${CMAKE_CURRENT_LIST_DIR}/verify.cmake"
    WORKING_DIRECTORY "${work}" COMMAND_ERROR_IS_FATAL ANY)
file(READ "${work}/.bootstrap-test" marker)
if(NOT marker STREQUAL nonce OR IS_SYMLINK "${work}")
    message(FATAL_ERROR "Bootstrap test directory changed: ${work}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E rm -r "${work}" COMMAND_ERROR_IS_FATAL ANY)
