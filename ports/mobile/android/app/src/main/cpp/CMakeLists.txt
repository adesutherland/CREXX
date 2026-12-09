# cREXX License (MIT)
#
# Android native build: the shared mobile core (rxlean + ANSI terminal + mobile
# host + static rxconsole + embedded showcase) plus a thin JNI bridge.
# CREXX_HOST_BUILD_DIR is passed in by app/build.gradle.kts.
cmake_minimum_required(VERSION 3.22)
project(crexx_mobile_android C)

get_filename_component(CREXX_MOBILE_PORT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../../.." ABSOLUTE)
if(NOT EXISTS "${CREXX_MOBILE_PORT_DIR}/common/include/crexx_mobile_host.h")
    message(FATAL_ERROR "ports/mobile not found at ${CREXX_MOBILE_PORT_DIR}")
endif()

add_subdirectory("${CREXX_MOBILE_PORT_DIR}" crexx-mobile)

add_library(crexxmobile SHARED crexx_mobile_jni.c)
target_link_libraries(crexxmobile PRIVATE crexx_mobile_core android log)
target_compile_options(crexxmobile PRIVATE -Wall -Wextra -Wno-unused-parameter)
# 16 KB page-size compatibility (required for Android 15+ devices).
target_link_options(crexxmobile PRIVATE "-Wl,-z,max-page-size=16384")
