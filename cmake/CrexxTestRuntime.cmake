include_guard(GLOBAL)
option(CREXX_NATIVE_QA "Require the hosted native QA toolchain" "$ENV{CREXX_NATIVE_QA}")
# Product and bootstrap targets can be built without the legacy test
# runtime. Keep tests registered so a missing prerequisite cannot turn a
# test selection into an empty success.
macro(crexx_developer_test_runtime)
    if(BUILD_TESTING OR CREXX_NATIVE_QA)
        find_program(CREXX_NODE NAMES node nodejs)
    endif()
endmacro()
crexx_developer_test_runtime()
if(BUILD_TESTING AND NOT CREXX_NODE)
    message(STATUS
        "Node.js was not found. Shared CTest fixture, build, packaging, and QA "
        "contract checks run in pure Rexx; only unmigrated component test "
        "harnesses still use Node.js. See docs/qa-bootstrap.md.")
endif()
