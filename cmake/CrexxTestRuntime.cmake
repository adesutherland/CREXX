include_guard(GLOBAL)
option(CREXX_NATIVE_QA "Require the hosted native and Node QA toolchain" "$ENV{CREXX_NATIVE_QA}")
# Node is a harness dependency. An ordinary consumer that disables testing and
# does not opt into package import needs neither a registry nor these tools.
macro(crexx_developer_test_runtime)
    if(BUILD_TESTING OR CREXX_NATIVE_QA)
        find_program(CREXX_NODE NAMES node REQUIRED)
    endif()
endmacro()
crexx_developer_test_runtime()
