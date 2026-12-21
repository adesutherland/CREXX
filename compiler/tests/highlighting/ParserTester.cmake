# DSLSH's interactive tester has no option to turn off its per-operation
# deadline or its process-wide alarm. Adapt only the QA executable in the
# build tree. Keep the dependency's editor, transport, editing commands and
# AST printer. Retire this adapter when DSLSH offers completion-based waits.
function(crexx_configure_parser_tester)
    get_target_property(tools parser_tester SOURCE_DIR)
    get_target_property(sources parser_tester SOURCES)
    if(NOT sources STREQUAL "parser_tester.c")
        message(FATAL_ERROR "Review the changed DSLSH parser_tester sources: ${sources}")
    endif()
    set(input "${tools}/parser_tester.c")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${input}")
    file(READ "${input}" source)

    # The editor can supply a placeholder tree when the parser dies. Wait
    # for the worker and check its state before accepting any of that tree.
    set(wait [=[
static int wait_for_parser(CodeBuffer *cb) {
    editor_wait_for_parser_threads();
    if (cb_get_parser_state(cb) == CB_PARSER_ACTIVE) return 1;
    fprintf(stderr, "Parser failed before completing the editor request.\n");
    return 0;
}
]=])
    # Bound each edit to the original function or the two alarm statements.
    # A new helper or additional startup work must never be deleted with them.
    string(FIND "${source}" "static int wait_for_parser(CodeBuffer *cb) {" start)
    if(start LESS 0)
        message(FATAL_ERROR "Review the wait interface in ${input} for cREXX QA")
    endif()
    string(SUBSTRING "${source}" 0 ${start} prefix)
    string(SUBSTRING "${source}" ${start} -1 rest)
    string(FIND "${rest}" "\n}\n" close)
    if(close LESS 0)
        message(FATAL_ERROR "Missing end of wait_for_parser in ${input}")
    endif()
    math(EXPR end "${close} + 3")
    string(SUBSTRING "${rest}" ${end} -1 suffix)
    set(source "${prefix}${wait}${suffix}")

    string(REGEX REPLACE "#ifndef _WIN32\n#include <signal[.]h>\nstatic void watchdog_handler[(]int sig[)] [{][^{}]*}\n#endif" "" source "${source}")
    string(REGEX REPLACE "#ifndef _WIN32\n[ \t]*signal[(]SIGALRM, watchdog_handler[)];\n[ \t]*alarm[(][0-9]+[)];[ \t]*(//[^\n]*)?\n#endif" "" source "${source}")
    # Upstream ignores wait failure in quiet mode and continues with DUMP_AST.
    # Terminate the script on a lost parser, preserving buffer/pipe cleanup.
    set(on_failure [=[if (!wait_for_parser(cb)) {
                destroy_parser_buffer(&cb);
                if (input != stdin) fclose(input);
                if (accumulated_out) {
                    fclose(accumulated_out);
                    remove(temp_filename);
                }
                editor_free();
                return EXIT_FAILURE;
            } else {]=])
    string(REPLACE "if (wait_for_parser(cb)) {" "${on_failure}" source "${source}")
    # The definition and all four calls (INIT, INSERT, DELETE, SYNC) must
    # agree. Reject new, unchecked callers as well as partial substitutions.
    string(REGEX MATCHALL "wait_for_parser[ \t\r\n]*[(]" references "${source}")
    string(REGEX MATCHALL "if [(]!wait_for_parser[(]cb[)][)]" checked "${source}")
    list(LENGTH references nrefs)
    list(LENGTH checked nchecked)
    if(NOT nrefs EQUAL 5 OR NOT nchecked EQUAL 4 OR
       source MATCHES "watchdog_handler|SIGALRM|alarm *[(]|time *[(]")
        message(FATAL_ERROR "Review the DSLSH tester's wait and failure handling in ${input}")
    endif()

    set(output "${CMAKE_CURRENT_BINARY_DIR}/parser_tester.c")
    file(CONFIGURE OUTPUT "${output}" CONTENT "${source}" @ONLY)
    set_property(TARGET parser_tester PROPERTY SOURCES "${output}")
endfunction()
