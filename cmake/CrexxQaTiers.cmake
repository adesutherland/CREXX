include_guard(GLOBAL)

# Hand-written tests do not pass through the runtime-matrix helpers that can
# infer their generated artifact and runner prerequisites. Let their owning
# directory declare those producer targets explicitly while the test and the
# producer are still easy to understand together.
function(crexx_register_test_prep_targets)
    cmake_parse_arguments(CREXX "" "" "TESTS;TARGETS" ${ARGN})
    if(CREXX_UNPARSED_ARGUMENTS OR NOT CREXX_TESTS OR NOT CREXX_TARGETS)
        message(FATAL_ERROR
                "crexx_register_test_prep_targets requires TESTS and TARGETS")
    endif()

    foreach(_crexx_test IN LISTS CREXX_TESTS)
        if(TEST "${_crexx_test}")
            set_property(TEST "${_crexx_test}" APPEND PROPERTY
                    CREXX_PREP_TARGETS ${CREXX_TARGETS})
        endif()
    endforeach()
endfunction()

# Some older hand-written test families share one small, well-defined build
# closure rather than declaring a producer for every individual add_test().
# Keep those family dependencies explicit without manufacturing per-test build
# commands or a second build graph.
function(crexx_add_qa_prep_dependencies TIER)
    cmake_parse_arguments(CREXX "" "" "REQUIRED_TARGETS;OPTIONAL_TARGETS" ${ARGN})
    if(CREXX_UNPARSED_ARGUMENTS OR
       (NOT CREXX_REQUIRED_TARGETS AND NOT CREXX_OPTIONAL_TARGETS))
        message(FATAL_ERROR
                "crexx_add_qa_prep_dependencies requires REQUIRED_TARGETS and/or OPTIONAL_TARGETS")
    endif()

    if(TIER STREQUAL "performance-measurement")
        set(_crexx_prep_tier measurement)
    else()
        set(_crexx_prep_tier "${TIER}")
    endif()
    if(NOT _crexx_prep_tier MATCHES
       "^(essential|smoke|comprehensive|qualification|stress|measurement|nightly)$")
        message(FATAL_ERROR "Unknown QA preparation tier: ${TIER}")
    endif()

    set(_crexx_prep_aggregate "qa-prep-${_crexx_prep_tier}")
    if(NOT TARGET "${_crexx_prep_aggregate}")
        message(FATAL_ERROR
                "Missing QA preparation aggregate: ${_crexx_prep_aggregate}")
    endif()
    foreach(_crexx_prep_target IN LISTS CREXX_REQUIRED_TARGETS)
        if(NOT TARGET "${_crexx_prep_target}")
            message(FATAL_ERROR
                    "QA tier ${TIER} requires missing preparation target: ${_crexx_prep_target}")
        endif()
        add_dependencies("${_crexx_prep_aggregate}" "${_crexx_prep_target}")
    endforeach()
    foreach(_crexx_prep_target IN LISTS CREXX_OPTIONAL_TARGETS)
        if(TARGET "${_crexx_prep_target}")
            add_dependencies("${_crexx_prep_aggregate}" "${_crexx_prep_target}")
        endif()
    endforeach()
    # Only the hand-written families share a closure. Matrix images come
    # from the individual selected tests below, never the full aggregate.
    if(TIER STREQUAL "comprehensive" AND TARGET qa-prep-nightly)
        crexx_add_qa_prep_dependencies(nightly ${ARGN})
    endif()
endfunction()

# Shared test helpers use this to request one final pass after the caller's
# CMakeLists has declared all of its direct and generated tests.
function(crexx_schedule_directory_qa_tier_finalization)
    cmake_language(DEFER GET_CALL_IDS _crexx_deferred_call_ids)
    if(NOT "crexx_qa_tier_finalization" IN_LIST _crexx_deferred_call_ids)
        cmake_language(DEFER ID crexx_qa_tier_finalization
                CALL crexx_finalize_directory_qa_tiers)
    endif()
endfunction()

# Finalize the tests declared in the caller's directory.  Existing topical
# labels remain intact; this adds exactly one scheduling tier so CTest
# selections do not have to infer intent from a component or test name.
function(crexx_finalize_directory_qa_tiers)
    # Test properties belong to their defining scope on our CMake 3.24 minimum.
    # Apply sanitizer failure guards here, after the owner's declarations.
    if(COMMAND crexx_apply_sanitizer_failure_guards)
        crexx_apply_sanitizer_failure_guards()
    endif()
    get_property(_crexx_tests DIRECTORY PROPERTY TESTS)
    # CTest's explicit zero disables both per-test and inherited dashboard
    # deadlines. Apply this after local registration so slow preparation,
    # linking or CPU contention cannot become a correctness failure. Checks
    # of timeout semantics own their clocks inside the test itself.
    if(_crexx_tests)
        set_tests_properties(${_crexx_tests} PROPERTIES TIMEOUT 0)
    endif()
    foreach(_crexx_test IN LISTS _crexx_tests)
        get_property(_crexx_labels TEST "${_crexx_test}" PROPERTY LABELS)
        if(NOT _crexx_labels OR _crexx_labels MATCHES "NOTFOUND$")
            set(_crexx_labels)
        endif()

        # Timing work is never part of a broad correctness pool.  A few
        # historical benchmarks carry an explicit smoke label as well as the
        # topical performance label; normalize those tests here instead of
        # allowing the explicit smoke tier to override isolation. Deliberate
        # qualification tests assert correctness without timing thresholds.
        if("performance" IN_LIST _crexx_labels AND
           NOT "qualification" IN_LIST _crexx_labels)
            foreach(_crexx_scheduling_label IN ITEMS
                    essential smoke comprehensive qualification stress
                    performance-measurement)
                list(REMOVE_ITEM _crexx_labels "${_crexx_scheduling_label}")
            endforeach()
            list(APPEND _crexx_labels performance-measurement)
            list(REMOVE_DUPLICATES _crexx_labels)
            set_property(TEST "${_crexx_test}" PROPERTY LABELS
                    "${_crexx_labels}")
            set_property(TEST "${_crexx_test}" PROPERTY RUN_SERIAL TRUE)
        endif()

        set(_crexx_explicit_tiers)
        foreach(_crexx_label IN LISTS _crexx_labels)
            if(_crexx_label STREQUAL "essential" OR
               _crexx_label STREQUAL "smoke" OR
               _crexx_label STREQUAL "comprehensive" OR
               _crexx_label STREQUAL "qualification" OR
               _crexx_label STREQUAL "stress" OR
               _crexx_label STREQUAL "performance-measurement")
                list(APPEND _crexx_explicit_tiers "${_crexx_label}")
            endif()
        endforeach()
        list(REMOVE_DUPLICATES _crexx_explicit_tiers)
        list(LENGTH _crexx_explicit_tiers _crexx_explicit_tier_count)
        if(_crexx_explicit_tier_count GREATER 1)
            message(FATAL_ERROR
                    "Test ${_crexx_test} declares multiple QA tiers: ${_crexx_explicit_tiers}")
        endif()

        if(_crexx_explicit_tier_count EQUAL 1)
            list(GET _crexx_explicit_tiers 0 _crexx_tier)
        else()
            string(TOLOWER "${_crexx_test}" _crexx_test_lower)
            set(_crexx_has_stress_label FALSE)
            foreach(_crexx_label IN LISTS _crexx_labels)
                string(TOLOWER "${_crexx_label}" _crexx_label_lower)
                if(_crexx_label_lower MATCHES "stress")
                    set(_crexx_has_stress_label TRUE)
                endif()
            endforeach()

            if(_crexx_test_lower MATCHES "stress" OR _crexx_has_stress_label)
                set(_crexx_tier stress)
            elseif("smoke" IN_LIST _crexx_labels)
                set(_crexx_tier smoke)
            elseif("performance" IN_LIST _crexx_labels)
                # Timing-oriented comparisons must not share the broad
                # parallel correctness worker pool. Existing tests with the
                # topical performance label therefore default to the isolated
                # serial measurement tier unless they explicitly declare a
                # qualification tier above.
                set(_crexx_tier performance-measurement)
                set_property(TEST "${_crexx_test}" PROPERTY RUN_SERIAL TRUE)
            elseif("qualification" IN_LIST _crexx_labels OR
                   "install" IN_LIST _crexx_labels OR
                   "package" IN_LIST _crexx_labels OR
                   "external-consumer" IN_LIST _crexx_labels OR
                   "reproducibility" IN_LIST _crexx_labels)
                set(_crexx_tier qualification)
            elseif("unit" IN_LIST _crexx_labels OR "contract" IN_LIST _crexx_labels)
                set(_crexx_tier essential)
            else()
                set(_crexx_tier comprehensive)
            endif()
            set_property(TEST "${_crexx_test}" APPEND PROPERTY LABELS "${_crexx_tier}")
        endif()

        # The Mac source build exercises the promoted compilers and representative
        # consumers. Keep both optimisation modes, and use one concrete VM for
        # the nested compiler suites. The wider QA tiers retain their own labels.
        if(_crexx_test MATCHES "^(bg_shared_contracts|level[bg]_promoted_smoke)_rxtvm$" OR
           _crexx_test MATCHES "^(rxc_function_lookup_diagnostic|(ll)?crexx_contract_generation|rxgraph_unit)$" OR
           _crexx_test MATCHES "^optimizer_focused_(O[012]|compiler)$" OR
           _crexx_test MATCHES "^(testrexx0|testObject(Collections|Equality)|test_parse_compiled_patterns)_(noopt|opt)$" OR
           _crexx_test MATCHES "^(testRexxClassicBifCondition|testRexxScript(Compat|Runtime|ArrayExpose)|rexxclassic_parse_relays)_(noopt|opt)$" OR
           _crexx_test MATCHES "^(rxpa_native_payload_funcs_(static|dynamic)|rxpa_mult_test)_(noopt|opt)$" OR
           _crexx_test MATCHES "^(ts_stem|ts_http_server_failures|ts_ll(source|records|prepared|borrowed)|levell_lexical_reuse)_" OR
           _crexx_test MATCHES "^(crexx_driver_output_lock|crexx_rexxscript_smoke|rxlang_lexical_reuse_cli|langtools_perf_toolkit)$" OR
           _crexx_test MATCHES "^benchmark_(awfy_(permute|richards)|rexxcps_levelb|parse_frozen|rexxcps_decimal_register_integrity)")
            set_property(TEST "${_crexx_test}" APPEND PROPERTY LABELS source-regression)
        endif()

        # Delivery can credit a complete functional run for optimizer parity.
        # Keep its selection a superset of qa-optimizer-parity.
        if("optimizer-parity" IN_LIST _crexx_labels AND
           NOT _crexx_tier MATCHES "^(essential|smoke|comprehensive|performance-measurement)$")
            message(FATAL_ERROR "Parity test ${_crexx_test} is outside functional QA")
        endif()
        if(_crexx_tier STREQUAL "performance-measurement")
            get_property(_crexx_run_serial TEST "${_crexx_test}" PROPERTY RUN_SERIAL)
            if(NOT _crexx_run_serial)
                message(FATAL_ERROR
                        "Measurement test ${_crexx_test} must declare RUN_SERIAL")
            endif()
        endif()

        # An isolated -R selection still validates any external ordinary
        # fixtures before it can consume them. In original-producer trees the
        # setup verifies that no external donor is configured.
        if(NOT _crexx_tier STREQUAL "performance-measurement" AND
           NOT _crexx_test STREQUAL "sanitizer_fixture_integrity")
            set_property(TEST "${_crexx_test}" APPEND PROPERTY
                    FIXTURES_REQUIRED qa-fixture-integrity)
        endif()

        # A topical subset of the comprehensive tier. New tests default
        # to nightly. The owner can defer a redundant cell or legacy detail
        # to broad correctness, but never smoke or a named regression.
        set(_crexx_nightly FALSE)
        if(_crexx_tier STREQUAL "comprehensive")
            get_property(_crexx_extended TEST "${_crexx_test}" PROPERTY CREXX_EXTENDED_QA)
            if(_crexx_extended AND NOT "regression" IN_LIST _crexx_labels AND
               NOT "sanitizer" IN_LIST _crexx_labels AND NOT "level-l" IN_LIST _crexx_labels AND
               NOT "levell" IN_LIST _crexx_labels AND NOT "bootstrap" IN_LIST _crexx_labels)
                set_property(TEST "${_crexx_test}" APPEND PROPERTY LABELS
                        extended-qa "${_crexx_extended}")
            else()
                set(_crexx_nightly TRUE)
            endif()
        endif()
        # Owners may set CREXX_PREP_TARGETS after registering the driver.
        get_property(_driver TEST "${_crexx_test}" PROPERTY CREXX_QA_DRIVER)
        if(_driver)
            set_property(TEST "${_crexx_test}" APPEND PROPERTY CREXX_PREP_TARGETS "${_driver}")
        endif()
        get_property(_crexx_prep_targets TEST "${_crexx_test}" PROPERTY
                CREXX_PREP_TARGETS)
        if(_crexx_prep_targets AND
           NOT _crexx_prep_targets MATCHES "NOTFOUND$")
            if(_crexx_nightly)
                set_property(GLOBAL APPEND PROPERTY CREXX_QA_PREP_NIGHTLY_TARGETS
                        ${_crexx_prep_targets})
            elseif(_crexx_tier STREQUAL "comprehensive" AND "legacy-rxc" IN_LIST _crexx_extended)
                set_property(GLOBAL APPEND PROPERTY CREXX_QA_PREP_LEGACY-RXC_TARGETS
                        ${_crexx_prep_targets})
            endif()
            if("optimizer-parity" IN_LIST _crexx_labels)
                set_property(GLOBAL APPEND PROPERTY
                        CREXX_QA_PREP_OPTIMIZER-PARITY_TARGETS
                        ${_crexx_prep_targets})
            endif()
            if(_crexx_tier STREQUAL "performance-measurement")
                set(_crexx_prep_tier measurement)
            else()
                set(_crexx_prep_tier "${_crexx_tier}")
            endif()
            string(TOUPPER "${_crexx_prep_tier}" _crexx_prep_tier_upper)
            set_property(GLOBAL APPEND PROPERTY
                    "CREXX_QA_PREP_${_crexx_prep_tier_upper}_TARGETS"
                    ${_crexx_prep_targets})
        endif()
    endforeach()
endfunction()

# Test directories are configured before every possible producer target exists.
# Resolve and attach the collected names once the complete tree is declared.
function(crexx_finalize_qa_prep_targets)
    foreach(_crexx_prep_tier IN ITEMS
            essential smoke comprehensive qualification stress measurement
            optimizer-parity nightly legacy-rxc)
        if(_crexx_prep_tier MATCHES "^(nightly|legacy-rxc)$" AND NOT TARGET "qa-prep-${_crexx_prep_tier}")
            continue()
        endif()
        string(TOUPPER "${_crexx_prep_tier}" _crexx_prep_tier_upper)
        get_property(_crexx_prep_targets GLOBAL PROPERTY
                "CREXX_QA_PREP_${_crexx_prep_tier_upper}_TARGETS")
        if(NOT _crexx_prep_targets)
            continue()
        endif()
        list(REMOVE_DUPLICATES _crexx_prep_targets)
        set(_crexx_prep_aggregate "qa-prep-${_crexx_prep_tier}")
        if(NOT TARGET "${_crexx_prep_aggregate}")
            message(FATAL_ERROR
                    "Missing QA preparation aggregate: ${_crexx_prep_aggregate}")
        endif()
        foreach(_crexx_prep_target IN LISTS _crexx_prep_targets)
            if(NOT TARGET "${_crexx_prep_target}")
                message(FATAL_ERROR
                        "QA tier ${_crexx_prep_tier} has missing preparation dependency: ${_crexx_prep_target}")
            endif()
            add_dependencies("${_crexx_prep_aggregate}"
                    "${_crexx_prep_target}")
        endforeach()
    endforeach()
endfunction()
