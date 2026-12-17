# Exercise the Stage 1 commands independently of the installed debugger recipe.
set(_gui "${CMAKE_CURRENT_BINARY_DIR}/gui")
file(MAKE_DIRECTORY "${_gui}")
set(_library "${CMAKE_BINARY_DIR}/bin/library.rxbin")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/empty-client.bin" CONTENT "")

crexx_add_fixture_command(
    OUTPUT "${_gui}/rxdb_gui.rxbin"
    BYPRODUCTS "${_gui}/rxdb_gui.rxas"
    COMMAND $<TARGET_FILE:rxc> --no-exe-import -i "${RXDB_IMPORT_ROOT}"
            -o rxdb_gui "${CMAKE_CURRENT_SOURCE_DIR}/../rxdb_gui.crexx"
    # The debugger fixture checks a register TRACE event in each module.
    # Physical O1 omits these diagnostic events.
    COMMAND $<TARGET_FILE:rxas> -n rxdb_gui.rxas
    DEPENDS rxc rxas debugger_imports ${RXDB_IMPORT_FILES} ../rxdb_gui.crexx
    WORKING_DIRECTORY "${_gui}" VERBATIM)

crexx_add_fixture_command(
    OUTPUT rxdb_stage1.rxbin
    BYPRODUCTS rxdb.rxas rxdb.rxbin
    COMMAND $<TARGET_FILE:rxc> --no-exe-import -i "${RXDB_IMPORT_ROOT}" -i "${_gui}"
            -o rxdb "${CMAKE_CURRENT_SOURCE_DIR}/../rxdb.crexx"
    COMMAND $<TARGET_FILE:rxas> -n rxdb.rxas
    COMMAND $<TARGET_FILE:rxlink> -o rxdb_stage1 rxdb "${_gui}/rxdb_gui" "${_library}"
    DEPENDS rxc rxas rxlink debugger_imports ${RXDB_IMPORT_FILES} library "${_library}"
            "${_gui}/rxdb_gui.rxbin" ../rxdb.crexx
    VERBATIM)

# Compile the client without source inlining so reverse() binds at load time.
foreach(_fixture IN ITEMS client check_stage1)
    crexx_add_fixture_command(
        OUTPUT "${_fixture}.rxbin"
        BYPRODUCTS "${_fixture}.rxas"
        COMMAND $<TARGET_FILE:rxc> -n --no-exe-import -i "${RXDB_IMPORT_ROOT}"
                -o "${_fixture}" "${CMAKE_CURRENT_SOURCE_DIR}/${_fixture}.crexx"
        COMMAND $<TARGET_FILE:rxas> "${_fixture}.rxas"
        DEPENDS rxc rxas debugger_imports ${RXDB_IMPORT_FILES} "${_fixture}.crexx"
        VERBATIM)
endforeach()
add_custom_target(rxdb_stage1_fixtures DEPENDS rxdb_stage1.rxbin client.rxbin check_stage1.rxbin)

add_test(NAME rxdb_stage1
    COMMAND $<TARGET_FILE:rxbvm> check_stage1.rxbin "${_library}" -a
            $<TARGET_FILE:rxdas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxdb> $<TARGET_FILE:fs>)
set_tests_properties(rxdb_stage1 PROPERTIES LABELS "debugger;level-l;component"
    TIMEOUT 90 FAIL_REGULAR_EXPRESSION "PANIC:|RXDB_STAGE1[|]FAIL")
crexx_register_test_prep_targets(TESTS rxdb_stage1 TARGETS rxdb_stage1_fixtures rxdas rxbvm rxdb)
crexx_finalize_directory_qa_tiers()
