cmake_minimum_required(VERSION 3.24)

project(Assembler C)

set(CMAKE_C_STANDARD 90)

add_custom_command(
        COMMAND $<TARGET_FILE:lemon> -q -c -d${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/rxasgrmr.y
        DEPENDS rxasgrmr.y lemon
        OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/rxasgrmr.c ${CMAKE_CURRENT_BINARY_DIR}/rxasgrmr.h
        COMMENT "Create REXX ASSEMBLER Parser..."
)

add_custom_command(
        COMMAND $<TARGET_FILE:re2c> -I ${CMAKE_CURRENT_SOURCE_DIR}/../platform -8 -o ${CMAKE_CURRENT_BINARY_DIR}/rxasscan.c ${CMAKE_CURRENT_SOURCE_DIR}/rxasscan.re
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/../platform/encoding.re ${CMAKE_CURRENT_SOURCE_DIR}/rxasscan.re ${CMAKE_CURRENT_BINARY_DIR}/rxasgrmr.h re2c
        OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/rxasscan.c
        COMMENT "Create REXX ASSEMBLER Lexer..."
)

# The bootstrap closure must be buildable without generating any scanner,
# parser or token header. Only the existing assembler owns optimization.
set(rxas_core_sources
        rxastoke.c rxaseror.c rxasassm.c rxaslib.c ../binutils/rxopmeta.c
        rxas.h rxasassm.h rxas_tokens.h)
set(rxas_core_includes . ../platform ../third_party/avl_tree ../third_party/utf8 ../binutils/include)
add_library(rxas_boot_lib STATIC ${rxas_core_sources}
        rxas_boot.h rxas_boot_scan.c rxas_boot_parse.c rxas_boot_emit.c)
target_include_directories(rxas_boot_lib PRIVATE ${rxas_core_includes})
target_compile_definitions(rxas_boot_lib PRIVATE RXAS_BOOT)
target_link_libraries(rxas_boot_lib PRIVATE rxbin avl_tree platform)
add_executable(rxas-boot rxasmain.c $<TARGET_OBJECTS:crexx_build_identity>)
target_compile_definitions(rxas-boot PRIVATE RXAS_BOOT)
target_include_directories(rxas-boot PRIVATE ${rxas_core_includes})
target_link_libraries(rxas-boot PRIVATE rxas_boot_lib)
set_target_properties(rxas_boot_lib rxas-boot PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED YES)

# RXAS Library
add_library(rxaslib STATIC ${rxas_core_sources} ${CMAKE_CURRENT_BINARY_DIR}/rxasscan.c rxas_opt.c rxas_flow.c
        rxas_flow_batch.c rxas_flow_batch.h
        rxas_flow_pass.c rxas_flow_pass.h
        rxas_flow_graph.c rxas_flow_graph.h rxas_flow_policy_view.c
        rxas_flow_graph_internal.h rxas_flow_analysis.c rxas_flow_analysis.h
        rxas_flow_rewrite.c rxas_flow_rewrite.h
        rxas_flow_signal.c rxas_flow_signal.h
        rxas_flow_ssa.c rxas_flow_ssa.h
        rxas_flow_use.c rxas_flow_use.h
        rxas_flow_proof.c rxas_flow_proof.h
        ${CMAKE_CURRENT_BINARY_DIR}/rxasgrmr.c ${CMAKE_CURRENT_BINARY_DIR}/rxasgrmr.h
        ../third_party/avl_tree/rxastree.h
        ../third_party/utf8/utf.h ../binutils/include/rxbin.h ../binutils/include/rxopeffects.h
        rxas_dsl.c)
add_dependencies(rxaslib re2c lemon avl_tree platform)
target_include_directories(rxaslib PRIVATE ${rxas_core_includes} ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(rxaslib rxbin)

if (ENABLE_PARSER_MODE)
    target_link_libraries(rxaslib DSLSH::parser)
    target_compile_definitions(rxaslib PRIVATE ENABLE_PARSER_MODE)
endif()

# RXAS Exec
add_executable(rxas rxasmain.c $<TARGET_OBJECTS:crexx_build_identity>)
target_link_libraries(rxas rxaslib avl_tree platform)
add_dependencies(rxas rxaslib avl_tree platform)
target_include_directories(rxas PRIVATE . ${CMAKE_CURRENT_BINARY_DIR} ../platform ../binutils/include)

if (ENABLE_PARSER_MODE)
    target_compile_definitions(rxas PRIVATE ENABLE_PARSER_MODE)
    add_executable(rxas_test_flatten rxas_test_flatten.c)
    target_link_libraries(rxas_test_flatten DSLSH::parser)
    add_subdirectory(parsingtests)
endif()

# Published products owned by this component.
crexx_install_targets(rxas rxaslib rxas-boot)
