# Registered from tests/ after the VM and Level L targets have been defined.
set(common "-DSOURCE=${CMAKE_SOURCE_DIR}" "-DBUILD=${CMAKE_BINARY_DIR}"
    "-DRXAS=$<TARGET_FILE:rxas>" "-DBOOT=$<TARGET_FILE:rxas-boot>")
if(CMAKE_GENERATOR STREQUAL "Ninja")
    list(APPEND common "-DNINJA=${CMAKE_MAKE_PROGRAM}")
endif()
add_test(NAME test_rxas_05_boot_diagnostics
    COMMAND "${CMAKE_COMMAND}" ${common} -P "${CMAKE_CURRENT_SOURCE_DIR}/diagnostics.cmake")
add_test(NAME rxas_boot_parity
    COMMAND "${CMAKE_COMMAND}" ${common} "-DRXDAS=$<TARGET_FILE:rxdas>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/parity.cmake")
crexx_register_test_prep_targets(TESTS test_rxas_05_boot_diagnostics TARGETS rxas rxas-boot)
crexx_register_test_prep_targets(TESTS rxas_boot_parity TARGETS rxas rxas-boot rxdas)

set(producers rxas rxas-boot rxlink rxbvm library rxfnsl rxfnsl_rxas rxlanglib)
set(engines "-DVM=$<TARGET_FILE:rxbvm>")
if(TARGET rxtvm)
    list(APPEND producers rxtvm)
    list(APPEND engines "-DVM2=$<TARGET_FILE:rxtvm>")
endif()
add_test(NAME rxas_boot_pipeline
    COMMAND "${CMAKE_COMMAND}" ${common} ${engines} "-DRXLINK=$<TARGET_FILE:rxlink>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/pipeline.cmake")
crexx_register_test_prep_targets(TESTS rxas_boot_pipeline TARGETS ${producers})
set_tests_properties(test_rxas_05_boot_diagnostics rxas_boot_parity rxas_boot_pipeline
    PROPERTIES LABELS "assembler;bootstrap;regression" TIMEOUT 180)
crexx_finalize_directory_qa_tiers()
