cmake_minimum_required(VERSION 3.24)
project(Assembler C)

# The CLI, native compiler imports and CMS source manifest share this owner.
add_library(rxaslib STATIC
        rxas.h rxasassm.h rxas_tokens.h rxas_boot.h
        rxastoke.c rxaseror.c rxasassm.c rxaslib.c ../binutils/rxopmeta.c
        rxas_boot_scan.c rxas_boot_parse.c)
set(rxas_includes . ../platform ../third_party/avl_tree ../third_party/utf8 ../binutils/include)
target_include_directories(rxaslib PRIVATE ${rxas_includes})
target_link_libraries(rxaslib PRIVATE rxbin avl_tree platform)

add_executable(rxas-boot rxasmain.c $<TARGET_OBJECTS:crexx_build_identity>)
target_include_directories(rxas-boot PRIVATE ${rxas_includes})
target_link_libraries(rxas-boot PRIVATE rxaslib)
set_target_properties(rxaslib rxas-boot PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED YES)

if(ENABLE_PARSER_MODE)
    target_sources(rxas-boot PRIVATE rxas_dsl.c)
    target_compile_definitions(rxas-boot PRIVATE ENABLE_PARSER_MODE)
    target_link_libraries(rxas-boot PRIVATE DSLSH::parser)
    add_executable(rxas_test_flatten rxas_test_flatten.c)
    target_link_libraries(rxas_test_flatten PRIVATE DSLSH::parser)
    add_subdirectory(parsingtests)
endif()

crexx_install_targets(rxaslib rxas-boot)
