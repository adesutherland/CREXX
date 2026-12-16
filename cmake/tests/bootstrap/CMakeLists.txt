option(CREXX_TEST_BOOTSTRAP "Exercise clean and relocated production builds in CTest" OFF)
if(NOT CREXX_TEST_BOOTSTRAP)
    return()
endif()
if(NOT UNIX OR NOT TARGET rxtvm)
    message(FATAL_ERROR "Bootstrap qualification needs a Unix host with both VMs")
endif()
find_package(Git REQUIRED)
find_program(CREXX_NINJA_EXECUTABLE ninja REQUIRED)
set(CREXX_BOOTSTRAP_TEST_JOBS 6 CACHE STRING "Parallelism within each nested bootstrap build")
add_test(NAME bootstrap_stages_relocation
    COMMAND "${CMAKE_COMMAND}" "-DSOURCE=${CMAKE_SOURCE_DIR}" "-DGIT=${GIT_EXECUTABLE}"
        "-DNINJA=${CREXX_NINJA_EXECUTABLE}" "-DCONFIG=$<CONFIG>"
        "-DJOBS=${CREXX_BOOTSTRAP_TEST_JOBS}" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
set_tests_properties(bootstrap_stages_relocation PROPERTIES
    LABELS "cmake;build-graph;qualification" CREXX_PREP_NONE TRUE RUN_SERIAL TRUE TIMEOUT 7200)
crexx_finalize_directory_qa_tiers()
