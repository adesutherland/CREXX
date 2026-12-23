# Serialize the installed and relocated compile, VM and native scenarios.
# CI also invokes this harness once against its final signed/staged payload.
crexx_ensure_qa_bootstrap_launcher(_llama_smoke_qa_boot)
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/tests/release-smoke-default-vm.txt"
    CONTENT "${CREXX_DEFAULT_VM_TARGET}\n")
set(_llama_smoke_vms rxbvm)
if(TARGET rxtvm)
    list(APPEND _llama_smoke_vms rxtvm)
endif()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/tests/release-smoke-vms.txt"
    CONTENT "${_llama_smoke_vms}\n")
add_executable(rxllama_release_engine_smoke "${CMAKE_SOURCE_DIR}/tests/native-inference/release_engine_smoke.cpp")
target_compile_features(rxllama_release_engine_smoke PRIVATE cxx_std_17)
target_include_directories(rxllama_release_engine_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(rxllama_release_engine_smoke PRIVATE crexx_llama_bridge llama ggml ggml-base Threads::Threads)
set_target_properties(rxllama_release_engine_smoke PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/tests"
    BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "${_llama_origin}")
set(_llama_smoke_backends cpu)
foreach(_backend METAL CUDA VULKAN)
    if(CREXX_LLAMA_${_backend})
        string(TOLOWER "${_backend}" _backend_name)
        string(APPEND _llama_smoke_backends ",${_backend_name}")
    endif()
endforeach()
set(_llama_release_smoke_command
    "${CMAKE_COMMAND}" -E env
        "CREXX_STAGE0_BUILD_DIR=${CMAKE_BINARY_DIR}"
        "CREXX_REPO_ROOT=${CMAKE_SOURCE_DIR}"
        -- "${_llama_smoke_qa_boot}" "${CMAKE_SOURCE_DIR}/tests/native-inference/release_smoke.crexx"
        --build "${CMAKE_BINARY_DIR}" --source "${CMAKE_SOURCE_DIR}"
        --helper $<TARGET_FILE:rxllama_release_engine_smoke>
        --backends "${_llama_smoke_backends}"
        --output-root "${CMAKE_CURRENT_BINARY_DIR}/tests/release-smoke")
add_custom_target(rxllama_release_smoke_prerequisites
    DEPENDS rxllama_release_engine_smoke llama_provider_runtime_package
        crexx-provider-package stage-c1-toolchain stage-product stage-optional
        rxc-boot rxas-boot rxpa-contract library-unlinked fs _hash
        rxc rxas rxlink ${_llama_smoke_vms} library classlib rxfnsg
    VERBATIM)
add_custom_target(rxllama_release_smoke_measure
    COMMAND ${_llama_release_smoke_command}
    DEPENDS rxllama_release_smoke_prerequisites VERBATIM)
add_test(NAME rxllama_release_package_smoke COMMAND ${_llama_release_smoke_command})
set_tests_properties(rxllama_release_package_smoke PROPERTIES
    LABELS "library;rxpa;llama;qualification" RUN_SERIAL TRUE TIMEOUT 0)
crexx_register_test_prep_targets(TESTS rxllama_release_package_smoke
    TARGETS rxllama_release_smoke_prerequisites)
