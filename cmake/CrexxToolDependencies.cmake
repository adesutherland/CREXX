include_guard(GLOBAL)

# Both the product and the laptop bootstrap inventory need the same VM
# targets. Git Bash can launch MSVC, so the shell cannot identify the kit.
set(CREXX_CONCRETE_VM_TARGETS rxbvm)
set(CREXX_THREADED_VM_SUPPORTED OFF)
if(CMAKE_C_COMPILER_ID MATCHES "^(AppleClang|Clang|GNU)$")
    set(CREXX_THREADED_VM_SUPPORTED ON)
    list(APPEND CREXX_CONCRETE_VM_TARGETS rxtvm)
endif()

# SUBDIRECTORIES lists source paths. Looking one up after configuring it
# twice selects the first build, even below the second (product) parent.
# Record the binary directory at each reused edge, preserving the caller's
# scope for libraries that publish their outputs with PARENT_SCOPE.
macro(crexx_add_staged_subdirectory name)
    add_subdirectory(${ARGV})
    if(${ARGC} GREATER 1)
        set_property(DIRECTORY APPEND PROPERTY CREXX_STAGED_CHILDREN "${ARGV1}")
    else()
        set_property(DIRECTORY APPEND PROPERTY CREXX_STAGED_CHILDREN "${CMAKE_CURRENT_BINARY_DIR}/${name}")
    endif()
endmacro()

function(crexx_build_subdirectories result directory)
    get_property(_children DIRECTORY "${directory}" PROPERTY SUBDIRECTORIES)
    get_property(_staged DIRECTORY "${directory}" PROPERTY CREXX_STAGED_CHILDREN)
    foreach(_binary IN LISTS _staged)
        get_property(_source DIRECTORY "${_binary}" PROPERTY SOURCE_DIR)
        list(REMOVE_ITEM _children "${_source}")
    endforeach()
    set(${result} ${_children} ${_staged} PARENT_SCOPE)
endfunction()

# TARGET_FILE in a command orders the executable build. An executable named
# directly in DEPENDS *also* makes every relink invalidate all its products.
# For bytecode producers depend on the tool's semantic inputs instead. Keep
# the target dependency as well, including for commands launched by a script.
set(_crexx_build_tools rxc rxc-boot rxc-b rxc-g rxc-c rxas rxas-boot rxlink rxdas rxcpack rxbvm rxtvm
    rxvme rxbvme rxforge crexx-contract rxlang rxpp)
set(_crexx_stamp_dir "${CMAKE_BINARY_DIR}/tool-inputs/$<CONFIG>")

# Choose the executor and its invalidation edge together. The Level B and L
# bootstrap scopes precede the product assembler and linker. Installed hosts
# replace only build-time producers, never a target in the delivered product.
function(crexx_resolve_producer result tool)
    if(tool MATCHES "^ll(rxas|rxlink|rxdas|crexx-contract)$")
        set(tool "${CMAKE_MATCH_1}")
    endif()
    if(CREXX_BOOTSTRAP_PRODUCERS AND tool STREQUAL "rxas")
        set(tool rxas-boot)
    endif()
    # Stage 0 cannot use the product compiler it is about to build.
    # The installed seed has the same explicit compiler as a local seed.
    if(CREXX_BOOTSTRAP_PRODUCERS AND tool MATCHES "^rxc(-b)?$")
        set(tool rxc-boot)
    elseif((CREXX_RXBIN_HOST OR CREXX_DISTRIBUTION_B) AND tool STREQUAL "rxc")
        set(tool rxc-b)
    endif()
    # Owner builds can run pure Rexx producers on the ordinary host.
    # Native exporters can load instrumented providers, and Forge emits
    # native code. Keep those producers and the VMs under test local.
    if(CREXX_QA_AUDIT_NATIVE_SOURCES AND NOT CREXX_QA_RXVM_ONLY AND
       NOT (CREXX_QA_OWNERS AND tool MATCHES "^(rxc(-[bgc])?|rxas|rxlink|rxdas|rxlang|crexx-contract|rxpp)$"))
        set(${result} "${tool}" PARENT_SCOPE)
        return()
    endif()
    # Only the unlinked seed VM consumes a host filesystem plugin.
    # Product provider inputs and static registration belong to the target.
    if(TARGET "crexx-host-${tool}" AND (NOT tool STREQUAL "fs" OR CREXX_BOOTSTRAP_PRODUCERS))
        set(tool "crexx-host-${tool}")
    endif()
    set(${result} "${tool}" PARENT_SCOPE)
endfunction()

# Compile the single-file ISO C99 Stage-0 launcher (`tools/bootstrap/crexx_dev_boot.c`)
# for CTest helpers on hosts with no installed cREXX toolchain.
function(crexx_ensure_qa_bootstrap_launcher out_var)
    cmake_path(SET _boot_repo NORMALIZE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/..")
    set(_boot_src "${_boot_repo}/tools/bootstrap/crexx_dev_boot.c")
    set(_boot_dir "${CMAKE_BINARY_DIR}/CMakeFiles/crexx-qa-boot")
    set(_exe_ext "${CMAKE_EXECUTABLE_SUFFIX}")
    if(WIN32 AND "${_exe_ext}" STREQUAL "")
        set(_exe_ext ".exe")
    endif()
    set(_boot_exe "${_boot_dir}/crexx-qa${_exe_ext}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_boot_src}")
    if(NOT EXISTS "${_boot_exe}" OR "${_boot_src}" IS_NEWER_THAN "${_boot_exe}")
        file(MAKE_DIRECTORY "${_boot_dir}")
        set(_cc "${CMAKE_C_COMPILER}")
        if(NOT _cc)
            find_program(_cc NAMES cc clang gcc cl REQUIRED)
        endif()
        if(MSVC OR CMAKE_C_SIMULATE_ID STREQUAL "MSVC" OR _cc MATCHES "(^|[/\\\\])(cl|clang-cl)([.]exe)?$")
            execute_process(
                COMMAND "${_cc}" /nologo /O2 "${_boot_src}"
                        "/Fe:${_boot_exe}" "/Fo:${_boot_dir}/crexx_dev_boot.obj"
                RESULT_VARIABLE _boot_rc
                OUTPUT_VARIABLE _boot_out
                ERROR_VARIABLE _boot_err)
        else()
            execute_process(
                COMMAND "${_cc}" -std=c99 -O2 "${_boot_src}" -o "${_boot_exe}"
                RESULT_VARIABLE _boot_rc
                OUTPUT_VARIABLE _boot_out
                ERROR_VARIABLE _boot_err)
        endif()
        if(NOT _boot_rc EQUAL 0 OR NOT EXISTS "${_boot_exe}")
            message(FATAL_ERROR "Failed compiling C99 Stage-0 QA bootstrap launcher (${_cc}): ${_boot_out}\n${_boot_err}")
        endif()
    endif()
    set(${out_var} "${_boot_exe}" PARENT_SCOPE)
endfunction()

function(crexx_add_tool_command)
    if(CREXX_DISTRIBUTION_ROOT AND CREXX_USE_PORTABLE_TOOLS)
        # A packaged image has already been copied into its owner's output
        # directory. Omit that producer so Ninja cannot rebuild it locally.
        cmake_parse_arguments(PARSE_ARGV 0 pkg "VERBATIM;COMMAND_EXPAND_LISTS;USES_TERMINAL"
            "WORKING_DIRECTORY;COMMENT;JOB_POOL;DEPFILE" "OUTPUT;BYPRODUCTS;DEPENDS;COMMAND")
        list(GET pkg_OUTPUT 0 first)
        get_filename_component(first "${first}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_BINARY_DIR}")
        file(RELATIVE_PATH relative "${CMAKE_BINARY_DIR}" "${first}")
        if(relative IN_LIST CREXX_DISTRIBUTION_IMAGES)
            return()
        endif()
    endif()
    set(_args)
    set(_deps FALSE)
    set(_command FALSE)
    math(EXPR _last "${ARGC} - 1")
    foreach(_i RANGE 0 ${_last})
        set(_arg "${ARGV${_i}}")
        if(CREXX_LEVEL_PACKAGE AND _arg STREQUAL "-DLEVEL_L=$<TARGET_FILE:rxlang>")
            list(APPEND _args "-DLEVEL_L_VM=$<TARGET_FILE:rxbvm>" "-DLEVEL_L_BYTECODE=$<TARGET_FILE:rxlang>")
            continue()
        endif()
        if((CREXX_RXBIN_HOST OR CREXX_LEVEL_PACKAGE) AND _command AND _arg MATCHES "^[$]<TARGET_FILE:([^>]+)>$")
            crexx_resolve_producer(_tool "${CMAKE_MATCH_1}")
            if(DEFINED _rxbin_${_tool})
                list(APPEND _args "$<TARGET_FILE:crexx-host-rxbvm>" --no-autoload
                    "${_rxbin_${_tool}}" "$<TARGET_FILE:crexx-host-fs>" -a)
                set(_command FALSE)
                continue()
            endif()
        endif()
        if(_command OR _deps)
            if(_arg IN_LIST _crexx_build_tools OR _arg IN_LIST CREXX_BOOTSTRAP_TOOLS OR _arg STREQUAL "rxvm_jit_orc" OR _arg STREQUAL "fs")
                crexx_resolve_producer(_arg "${_arg}")
            endif()
        endif()
        set(_command FALSE)
        # Exit modules invoke the compiler after cmake -E env RXCP_DISABLE_EXIT=1.
        if(_arg STREQUAL "COMMAND" OR (CREXX_RXBIN_HOST AND _arg STREQUAL "RXCP_DISABLE_EXIT=1"))
            set(_command TRUE)
        endif()
        if(_arg STREQUAL "DEPENDS")
            set(_deps TRUE)
        elseif(_arg MATCHES "^(COMMAND|OUTPUT|BYPRODUCTS|COMMENT|VERBATIM|WORKING_DIRECTORY|JOB_POOL|DEPFILE|COMMAND_EXPAND_LISTS|USES_TERMINAL)$")
            set(_deps FALSE)
        elseif(_deps AND _arg IN_LIST _crexx_build_tools AND TARGET crexx_build_identity AND NOT CREXX_LEVEL_PACKAGE)
            if(DEFINED _rxbin_${_arg})
                list(APPEND _args ${_rxbin_target_${_arg}} "${_rxbin_${_arg}}"
                    crexx-host-rxbvm crexx-host-fs)
                continue()
            endif()
            list(APPEND _args "crexx-ready-${_arg}" "${_crexx_stamp_dir}/${_arg}.stamp")
            continue()
        endif()
        # Include tools passed through a script argument such as -DVM=...
        if(_arg MATCHES "[$]<TARGET_FILE:([^>]+)>")
            set(_name "${CMAKE_MATCH_1}")
            crexx_resolve_producer(_producer "${_name}")
            string(REPLACE "$<TARGET_FILE:${_name}>" "$<TARGET_FILE:${_producer}>" _arg "${_arg}")
        endif()
        # An import path containing semicolons is still one CLI argument.
        string(REPLACE ";" "\\;" _escaped "${_arg}")
        list(APPEND _args "${_escaped}")
    endforeach()
    if(COMMAND crexx_portable_rule AND CMAKE_BUILD_TYPE STREQUAL "Release" AND NOT CREXX_QA_FIXTURE_TREE)
        crexx_portable_rule(_copied ${_args})
        if(_copied)
            return()
        endif()
    endif()
    add_custom_command(${_args})
endfunction()

# Resolve the native closure after all subdirectories have declared their
# targets. Use actual compiled objects so included headers, generated scanners,
# definitions and per-source flags follow the compiler's own dependency graph.
# Archives containing the identity object must also be traversed this way.
function(crexx_define_tool_stamp tool)
    if(NOT TARGET "${tool}")
        return()
    endif()
    set(_pending "${tool}")
    set(_visited)
    set(_inputs)
    set(_configuration "$<CONFIG>\n${CMAKE_EXE_LINKER_FLAGS}\n")
    foreach(_cfg IN ITEMS Debug Release RelWithDebInfo MinSizeRel)
        string(TOUPPER "${_cfg}" _upper)
        string(APPEND _configuration "$<$<CONFIG:${_cfg}>:${CMAKE_EXE_LINKER_FLAGS_${_upper}}>\n")
    endforeach()
    while(NOT "${_pending}" STREQUAL "")
        list(POP_FRONT _pending _part)
        if(_part IN_LIST _visited OR _part STREQUAL "crexx_build_identity" OR NOT TARGET "${_part}")
            continue()
        endif()
        list(APPEND _visited "${_part}")
        get_target_property(_type "${_part}" TYPE)
        get_target_property(_imported "${_part}" IMPORTED)
        if(_type STREQUAL "INTERFACE_LIBRARY" OR _type STREQUAL "UTILITY")
            continue()
        endif()
        if(_imported)
            list(APPEND _inputs "$<TARGET_FILE:${_part}>")
            continue()
        endif()
        get_property(_links TARGET "${_part}" PROPERTY LINK_LIBRARIES)
        get_target_property(_sources "${_part}" SOURCES)
        foreach(_source IN LISTS _sources)
            if(_source MATCHES "^\\$<TARGET_OBJECTS:([^>]+)>$")
                list(APPEND _pending "${CMAKE_MATCH_1}")
            endif()
        endforeach()
        list(APPEND _pending ${_links})
        list(APPEND _inputs "$<TARGET_OBJECTS:${_part}>")
        string(APPEND _configuration "${_part} ${_links} $<TARGET_PROPERTY:${_part},LINK_OPTIONS>\n")
    endwhile()
    get_property(_image TARGET "${tool}" PROPERTY CREXX_PACK_INPUT)
    # The public rxc dispatcher can stay byte-identical when a compiler
    # changes. Its callers depend on every dialect it can select at runtime.
    if(tool STREQUAL "rxc")
        foreach(_compiler IN ITEMS rxc-b rxc-g rxc-c)
            if(TARGET "${_compiler}")
                list(APPEND _inputs "${_crexx_stamp_dir}/${_compiler}.stamp")
            endif()
        endforeach()
    endif()
    set(_stem "${_crexx_stamp_dir}/${tool}")
    file(GENERATE OUTPUT "${_stem}.config" CONTENT "${_configuration}")
    add_custom_command(OUTPUT "${_stem}.stamp"
        COMMAND "${CMAKE_COMMAND}" -E touch "${_stem}.stamp"
        DEPENDS "${_stem}.config" ${_inputs} ${_image}
        VERBATIM)
    add_custom_target(crexx-ready-${tool} DEPENDS "${_stem}.stamp")
    add_dependencies(crexx-ready-${tool} "${tool}")
endfunction()

# Product recipes (including -i, plugin discovery and the VM alias) address
# bin/ directly. Keep that contract on multi-config generators. Only collapse
# the implicit configuration suffix of targets already publishing there.
# Other output directories and explicit per-configuration overrides survive.
function(crexx_shared_product_directory directory)
    get_property(_targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
    foreach(_target IN LISTS _targets)
        foreach(_kind RUNTIME LIBRARY ARCHIVE)
            set(_property "${_kind}_OUTPUT_DIRECTORY")
            get_property(_dir TARGET "${_target}" PROPERTY "${_property}")
            if(_dir STREQUAL "${CMAKE_BINARY_DIR}/bin")
                set_property(TARGET "${_target}" PROPERTY "${_property}" "${_dir}$<0:>")
            endif()
        endforeach()
    endforeach()
    crexx_build_subdirectories(_children "${directory}")
    foreach(_child IN LISTS _children)
        crexx_shared_product_directory("${_child}")
    endforeach()
endfunction()
