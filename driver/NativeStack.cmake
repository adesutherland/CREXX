# Synchronous calls from Forge into interpreted code nest native dispatchers.
# Reserve room for the same depth as on the VM workers. Let Windows grow
# committed memory on demand and respect explicit reserve/commit settings.
function(crexx_default_native_stack)
    if(NOT WIN32)
        return()
    endif()
    string(TOLOWER "${CREXX_NATIVE_C_FLAGS_TEXT} ${CREXX_NATIVE_EXE_LINKER_FLAGS_TEXT}" flags)
    if(flags MATCHES "(^|[ \t,\"])([-/]stack:|--stack([=, \t\"]|$))")
        return()
    endif()
    if(CREXX_NATIVE_COMPILER_STYLE STREQUAL "MSVC")
        set(option "/STACK:8388608")
    else()
        set(option "-Wl,--stack,8388608")
    endif()
    set(CREXX_NATIVE_EXE_LINKER_FLAGS_TEXT "${CREXX_NATIVE_EXE_LINKER_FLAGS_TEXT} ${option}" PARENT_SCOPE)
endfunction()
