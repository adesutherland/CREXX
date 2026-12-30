# cREXX License (MIT)
#
# cREXX Mobile core: rxlean (single-threaded VM) + ANSI terminal + mobile host
# + static rxconsole provider + embedded showcase RXBIN.
#
# Used three ways:
#   1. Host (macOS/Linux): builds the core and runs the CTest qualification.
#        cmake -S ports/mobile -B cmake-build-mobile -G Ninja
#        cmake --build cmake-build-mobile && ctest --test-dir cmake-build-mobile
#   2. Android: included by ports/mobile/android/app/src/main/cpp/CMakeLists.txt
#      (Gradle externalNativeBuild, NDK toolchain).
#   3. iOS: configured per SDK by ports/mobile/ios/build-core-xcframework.sh.
#
# A host cREXX build is always required: it supplies generated headers and the
# rxc/rxas/rxlink tools that compile the showcase (host tools run on the build
# machine even when the VM itself is cross-compiled).
cmake_minimum_required(VERSION 3.22)
project(crexx_mobile C)

get_filename_component(CREXX_SOURCE "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(CREXX_HOST_BUILD_DIR "${CREXX_SOURCE}/cmake-build-release" CACHE PATH
        "Host cREXX build directory (generated/ headers, bin/rxc, bin/rxas, bin/rxlink, bin/library.rxbin, bin/classlib.rxbin)")
if(NOT EXISTS "${CREXX_HOST_BUILD_DIR}/generated/crexx_version.h")
    message(FATAL_ERROR
            "CREXX_HOST_BUILD_DIR (${CREXX_HOST_BUILD_DIR}) is not a built cREXX host tree.\n"
            "Build the host SDK first: cmake --build cmake-build-release --target rxc rxas rxlink library classlib console")
endif()
set(CREXX_GENERATED_DIR "${CREXX_HOST_BUILD_DIR}/generated" CACHE PATH
        "Generated headers from a normal cREXX build" FORCE)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(CREXX_MOBILE_DEMO "Compile and embed the showcase REXX app" ON)
if(CMAKE_CROSSCOMPILING)
    set(_crexx_mobile_tests_default OFF)
else()
    set(_crexx_mobile_tests_default ON)
endif()
option(CREXX_MOBILE_TESTS "Build and register the host CTest qualification" ${_crexx_mobile_tests_default})

# ---- Embedded VM profile -----------------------------------------------------
# Mobile rxlean profile: static-only (no dlopen, no child-process fork/spawn:
# App Store / Play Store compliant), UTF-8, 64-bit integers, exact mc_dec64
# decimals, clock, reflection (METALOAD*), sockets + native OS TLS (Network.framework
# on Apple/iOS, SSLSocket JNI on Android), and in-process pthread concurrency
# (CHAN* local worker pools and byte endpoints).
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(CREXX_BUILD_COMPILER OFF CACHE BOOL "" FORCE)
set(CREXX_VM_CLASSIC_PROVIDERS OFF CACHE BOOL "" FORCE)
set(CREXX_VM_CLASSIC_FULL_PROVIDERS OFF CACHE BOOL "" FORCE)
set(CREXX_VM_CAP_CLOCK ON CACHE BOOL "" FORCE)
set(CREXX_VM_CAP_FS_IO ON CACHE BOOL "" FORCE)
set(CREXX_VM_CAP_REFLECTION ON CACHE BOOL "" FORCE)
set(CREXX_VM_CAP_NET_TLS ON CACHE BOOL "" FORCE)
set(CREXX_VM_CAP_CONCURRENCY ON CACHE BOOL "" FORCE)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../single-threaded" crexx-vm EXCLUDE_FROM_ALL)

find_package(Threads REQUIRED)

# ---- Showcase RXBIN (compiled by the host toolchain) -------------------------
set(_crexx_mobile_demo_dir "${CMAKE_CURRENT_BINARY_DIR}/demo")
set(_crexx_mobile_demo_rxbin "${_crexx_mobile_demo_dir}/crexx_mobile_demo.rxbin")
set(_crexx_mobile_demo_header "${_crexx_mobile_demo_dir}/crexx_mobile_demo_blob.h")
set(CREXX_MOBILE_DEMO_RXBIN "${_crexx_mobile_demo_rxbin}" CACHE INTERNAL "Linked showcase image")
if(CREXX_MOBILE_DEMO)
    set(_host_bin "${CREXX_HOST_BUILD_DIR}/bin")
    set(_host_exe "")
    if(CMAKE_HOST_WIN32)
        set(_host_exe ".exe")
    endif()
    foreach(_tool rxc rxas rxlink)
        if(NOT EXISTS "${_host_bin}/${_tool}${_host_exe}")
            message(FATAL_ERROR "Host tool ${_host_bin}/${_tool}${_host_exe} is missing; build the host SDK first")
        endif()
    endforeach()
    if(NOT EXISTS "${_host_bin}/library.rxbin" OR
       NOT EXISTS "${_host_bin}/classlib.rxbin" OR
       NOT EXISTS "${_host_bin}/rxfnsg.rxbin" OR
       NOT EXISTS "${_host_bin}/rxconsole.rxplugin")
        message(FATAL_ERROR "Host library.rxbin / classlib.rxbin / rxfnsg.rxbin / rxconsole.rxplugin missing; build targets 'library', 'classlib', 'rxfnsg', and 'console'")
    endif()
    set(_showcase "${CMAKE_CURRENT_LIST_DIR}/apps/mobile_showcase.crexx")
    add_custom_command(
            OUTPUT "${_crexx_mobile_demo_rxbin}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${_crexx_mobile_demo_dir}"
            COMMAND "${_host_bin}/rxc${_host_exe}" -i "${_host_bin}" -o mobile_showcase "${_showcase}"
            COMMAND "${_host_bin}/rxas${_host_exe}" -o mobile_showcase mobile_showcase
            COMMAND "${_host_bin}/rxlink${_host_exe}" -o crexx_mobile_demo
                    mobile_showcase.rxbin "${_host_bin}/library.rxbin" "${_host_bin}/classlib.rxbin" "${_host_bin}/rxfnsg.rxbin"
            DEPENDS "${_showcase}" "${_host_bin}/library.rxbin" "${_host_bin}/classlib.rxbin" "${_host_bin}/rxfnsg.rxbin"
            WORKING_DIRECTORY "${_crexx_mobile_demo_dir}"
            COMMENT "Compiling cREXX mobile showcase (rxc -> rxas -> rxlink) ..."
            VERBATIM)
    add_custom_command(
            OUTPUT "${_crexx_mobile_demo_header}"
            COMMAND "${CMAKE_COMMAND}" -DINPUT=${_crexx_mobile_demo_rxbin}
                    -DOUTPUT=${_crexx_mobile_demo_header} -DSYMBOL=crexx_mobile_demo_rxbin
                    -P "${CMAKE_CURRENT_LIST_DIR}/cmake/pack_rxbin.cmake"
            DEPENDS "${_crexx_mobile_demo_rxbin}" "${CMAKE_CURRENT_LIST_DIR}/cmake/pack_rxbin.cmake"
            COMMENT "Embedding crexx_mobile_demo.rxbin ..."
            VERBATIM)
    add_custom_target(crexx_mobile_demo DEPENDS "${_crexx_mobile_demo_header}")
endif()

# ---- Mobile core library -----------------------------------------------------
add_library(crexx_mobile_core STATIC
        common/crexx_ansi_term.c
        common/crexx_mobile_host.c
        common/crexx_mobile_rxconsole.c)
target_include_directories(crexx_mobile_core
        PUBLIC "${CMAKE_CURRENT_LIST_DIR}/common/include"
        PRIVATE "${CMAKE_CURRENT_LIST_DIR}/common" "${_crexx_mobile_demo_dir}")
target_link_libraries(crexx_mobile_core PUBLIC rxlean_lib Threads::Threads)
if(NOT APPLE)
    target_link_libraries(crexx_mobile_core PUBLIC m)
endif()
if(CREXX_MOBILE_DEMO)
    add_dependencies(crexx_mobile_core crexx_mobile_demo)
    target_compile_definitions(crexx_mobile_core PRIVATE CREXX_MOBILE_HAVE_DEMO=1)
endif()
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(crexx_mobile_core PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# ---- Host qualification ------------------------------------------------------
if(CREXX_MOBILE_TESTS)
    enable_testing()
    add_executable(test_crexx_ansi_term tests/test_ansi_term.c)
    target_link_libraries(test_crexx_ansi_term PRIVATE crexx_mobile_core)
    add_test(NAME crexx_mobile_ansi_term COMMAND test_crexx_ansi_term)
    set_tests_properties(crexx_mobile_ansi_term PROPERTIES
            LABELS "mobile;ansi;unit" TIMEOUT 0
            PASS_REGULAR_EXPRESSION "ANSI_TERM_PASS")

    add_executable(test_crexx_mobile_host tests/test_mobile_host.c)
    target_link_libraries(test_crexx_mobile_host PRIVATE crexx_mobile_core)
    add_test(NAME crexx_mobile_host COMMAND test_crexx_mobile_host)
    set_tests_properties(crexx_mobile_host PROPERTIES
            LABELS "mobile;rxlean;rxconsole;integration" TIMEOUT 0
            PASS_REGULAR_EXPRESSION "MOBILE_HOST_PASS")

    # Headless runner: renders a program into the ANSI model and prints the
    # final screen. Useful for debugging RXBIN apps destined for phones.
    add_executable(crexx_mobile_headless tools/crexx_mobile_headless.c)
    target_link_libraries(crexx_mobile_headless PRIVATE crexx_mobile_core)
endif()
