# Native tools share one display string. Independent source builds and external
# SDK consumers keep the literal macros in generated/crexx_version.h.
add_compile_definitions(CREXX_LINKED_BUILD_IDENTITY)
add_library(crexx_build_identity OBJECT platform/crexx_build_identity.c)
set_target_properties(crexx_build_identity PROPERTIES POSITION_INDEPENDENT_CODE ON)
