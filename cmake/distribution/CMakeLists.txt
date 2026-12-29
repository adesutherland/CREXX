cmake_minimum_required(VERSION 3.24)
project(Distribution NONE)

# Each install starts from a tested, extracted SDK and the shared examples.
# Both the Core ZIP and the native installer take the same directory.
set(source "${CMAKE_CURRENT_LIST_DIR}/../..")
install(DIRECTORY "${ROOT}/bin" "${ROOT}/examples" "${ROOT}/share"
    DESTINATION CREXX USE_SOURCE_PERMISSIONS)
install(FILES "${ROOT}/BUILDINFO" "${ROOT}/VERSION" "${source}/LICENSE"
    "${source}/README.md" "${source}/SECURITY.md" "${source}/INSTALL-RUN.md"
    DESTINATION CREXX)
if(WITH_SDK)
    install(DIRECTORY "${ROOT}/include" "${ROOT}/lib" DESTINATION CREXX USE_SOURCE_PERMISSIONS)
else()
    # Nano-Forge compiles generated C90 against this header in the user's Core install.
    install(FILES "${ROOT}/include/rxnano_forge_rt.h" DESTINATION CREXX/include)
endif()
