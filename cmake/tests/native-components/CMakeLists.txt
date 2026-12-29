cmake_minimum_required(VERSION 3.24)
project(NativePackageChecks NONE)
enable_testing()

# Use an independent list of shipped providers. A missing plugin must fail
# even if the build and install rules both omitted it.
set(providers rx_arrays rx_cipher rx_getpi rx_keyaccess rx_llist rx_map
    rx_recv390 rx_rxtcp rx_stack rx_strings rx_treemap rxconsole rxfloat
    rxglobalv rxid rxplatform rxprecomp rxsqlite rxstats rxvector)
if(APPLE)
    list(APPEND providers rxappleevents)
elseif(WIN32)
    list(APPEND providers rx_rxml rx_fileio rx_matrix)
endif()
if(INSTALLED_SDK)
    list(APPEND providers rxfs rx_hash rxcstream)
    set(bin "${ROOT}/bin")
else()
    set(bin "${ROOT}/native/bin")
endif()
add_test(NAME forge COMMAND "${bin}/rxforge${CMAKE_EXECUTABLE_SUFFIX}" --version)
foreach(provider IN LISTS providers)
    add_test(NAME load-${provider}
        COMMAND "${ROOT}/bin/rxpa-contract${CMAKE_EXECUTABLE_SUFFIX}" --rxbin
            --provider "${provider}" "${bin}/${provider}.rxplugin" -o "${provider}.rxbin")
    add_test(NAME declarations-${provider}
        COMMAND "${CMAKE_COMMAND}" -E compare_files
            "${provider}.rxbin" "${bin}/contracts/${provider}.rxbin")
    set_tests_properties(declarations-${provider} PROPERTIES DEPENDS load-${provider})
endforeach()
