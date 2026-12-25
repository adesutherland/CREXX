add_executable(rxllama_model_compatibility "${CMAKE_SOURCE_DIR}/tests/native-inference/model_compatibility.cpp")
target_compile_features(rxllama_model_compatibility PRIVATE cxx_std_17)
target_include_directories(rxllama_model_compatibility PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(rxllama_model_compatibility PRIVATE crexx_llama_bridge llama ggml ggml-base Threads::Threads)
set_target_properties(rxllama_model_compatibility PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/tests")
add_custom_target(rxllama_common_prerequisites
    DEPENDS rxllama_model_compatibility rxc rxas rxlink rxbvm library classlib rxfnsg
        llama_provider_runtime_package crexx-provider-package
    VERBATIM)
if(TARGET rxtvm)
    add_dependencies(rxllama_common_prerequisites rxtvm)
endif()
