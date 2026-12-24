cmake_minimum_required(VERSION 3.24)

foreach(required IN ITEMS RXC RXAS RXVM RXBVM LIBRARY WORK_ROOT)
  if(NOT DEFINED ${required} OR "${${required}}" STREQUAL "")
    message(FATAL_ERROR "Missing required -D${required}=...")
  endif()
endforeach()

file(REMOVE_RECURSE "${WORK_ROOT}")
# Keep the generated provider as the only supplier outside the standard library.
set(runtime "${WORK_ROOT}/runtime")
file(COPY "${LIBRARY}/library.rxbin" DESTINATION "${runtime}")

function(run_checked label)
  execute_process(
    COMMAND ${ARGN}
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err
    RESULT_VARIABLE result
  )
  if(NOT result EQUAL 0)
    message(FATAL_ERROR "${label} failed (${result}):\n${out}${err}")
  endif()
endfunction()

# Retain distinct engines; a compatibility symlink contributes no new VM cell.
set(runtime_vms)
set(runtime_identities)
foreach(vm IN ITEMS "${RXVM}" "${RXBVM}")
  file(REAL_PATH "${vm}" identity)
  list(FIND runtime_identities "${identity}" existing_identity)
  if(existing_identity EQUAL -1)
    list(APPEND runtime_identities "${identity}")
    list(APPEND runtime_vms "${vm}")
  endif()
endforeach()

# Generate a 20-class fluent provider module (exceeding the 16-pass validation
# ceiling) plus an exported factory-like procedure open_chain() so both
# MEMBER_CALL and qualified FACTORY_CALL -> FUNCTION on-demand contract loading
# propagate return types in a single validation pass (#746).
set(chain_count 20)
set(expose_list "open_chain summary collision_helper")
set(provider_classes "")
foreach(i RANGE 1 ${chain_count})
  if(i LESS 10)
    set(cur "step0${i}")
  else()
    set(cur "step${i}")
  endif()
  string(APPEND expose_list " ${cur}")
  if(i LESS ${chain_count})
    math(EXPR next_i "${i} + 1")
    if(next_i LESS 10)
      set(nxt "step0${next_i}")
    else()
      set(nxt "step${next_i}")
    endif()
    string(APPEND provider_classes
"${cur}: class
  _acc = .int
  *: factory
    arg v = .int
    _acc = v
    return
  advance: method = .${nxt}
    arg delta = .int
    return .${nxt}(_acc + delta)
")
  else()
    string(APPEND provider_classes
"${cur}: class
  _acc = .int
  *: factory
    arg v = .int
    _acc = v
    return
  summary: method = .string
    arg tag = .string
    return tag || '|' || _acc
")
  endif()
endforeach()

# The last class has a summary method. The consumer never calls this
# same-named free function or its inline dependency.
set(provider_source
"options levelb
namespace chain_pkg expose ${expose_list}

summary: procedure = .string
  arg tag = .string
  return collision_helper(tag)

collision_helper: procedure = .string
  arg tag = .string
  return tag || tag

open_chain: procedure = .step01
  arg seed = .int
  return .step01(seed)

${provider_classes}")

set(inferred_body "  labels = .string[2]\n  labels[1] = 'SKIP'\n  labels[2] = 'CHAIN20_OK'\n  idx = 2\n  s01 = .chain_pkg..open_chain(1)\n")
set(explicit_decls "")
foreach(i RANGE 1 ${chain_count})
  if(i LESS 10)
    set(cur "0${i}")
  else()
    set(cur "${i}")
  endif()
  string(APPEND explicit_decls "  s${cur} = .chain_pkg..step${cur}\n")
  if(i LESS ${chain_count})
    math(EXPR next_i "${i} + 1")
    if(next_i LESS 10)
      set(nxt "0${next_i}")
    else()
      set(nxt "${next_i}")
    endif()
    string(APPEND inferred_body "  s${nxt} = s${cur}.advance(${next_i})\n")
  endif()
endforeach()
string(APPEND inferred_body "  say s20.summary(labels.idx)\n  return 0\n")

set(inferred_source
"options levelb
import chain_pkg

main: procedure = .int
${inferred_body}")

set(explicit_source
"options levelb
import chain_pkg

main: procedure = .int
${explicit_decls}${inferred_body}")

set(missing_method_source
"options levelb
import chain_pkg

main: procedure = .int
  s01 = .chain_pkg..open_chain(1)
  s02 = s01.advance(2)
  say s02.no_such_method()
  return 0
")

foreach(import_mode IN ITEMS source binary)
  foreach(compile_mode IN ITEMS noopt opt)
    if(compile_mode STREQUAL "noopt")
      set(mode_flag -n)
    else()
      set(mode_flag)
    endif()

    set(work "${WORK_ROOT}/${import_mode}-${compile_mode}")
    file(MAKE_DIRECTORY "${work}")
    file(WRITE "${work}/chain_pkg.crexx" "${provider_source}")
    file(WRITE "${work}/inferred_consumer.crexx" "${inferred_source}")
    file(WRITE "${work}/explicit_consumer.crexx" "${explicit_source}")
    file(WRITE "${work}/missing_method.crexx" "${missing_method_source}")

    if(import_mode STREQUAL "binary")
      run_checked(
        "${import_mode}/${compile_mode} provider compile"
        "${RXC}" ${mode_flag} -x --no-exe-import -i "${runtime}" -o "${work}/chain_pkg"
        "${work}/chain_pkg.crexx"
      )
      run_checked(
        "${import_mode}/${compile_mode} provider assemble"
        "${RXAS}" ${mode_flag} -o "${work}/chain_pkg.rxbin"
        "${work}/chain_pkg"
      )
      file(REMOVE "${work}/chain_pkg.crexx")
    endif()

    foreach(variant IN ITEMS inferred explicit)
      run_checked(
        "${import_mode}/${compile_mode}/${variant} compile"
        "${RXC}" ${mode_flag} -x --no-exe-import -i "${work}" -i "${runtime}"
        -o "${work}/${variant}_consumer"
        "${work}/${variant}_consumer.crexx"
      )
      file(STRINGS "${work}/${variant}_consumer.rxas" stray_imports
           REGEX "chain_pkg[.](summary|collision_helper)[(]")
      if(stray_imports)
        message(FATAL_ERROR "${import_mode}/${compile_mode}/${variant} imported an unrelated callable: ${stray_imports}")
      endif()
      run_checked(
        "${import_mode}/${compile_mode}/${variant} assemble"
        "${RXAS}" ${mode_flag} -o "${work}/${variant}_consumer.rxbin"
        "${work}/${variant}_consumer"
      )
    endforeach()

    if(import_mode STREQUAL "binary" AND compile_mode STREQUAL "opt")
      # Stress-test fixpoint idempotency (-d3) on the 20-class inferred chain
      # and verify missing-method diagnostics still fire without exit 255.
      run_checked(
        "binary/opt/inferred -d3 idempotency compile"
        "${RXC}" -d3 -x --no-exe-import -i "${work}" -i "${runtime}"
        -o "${work}/inferred_d3"
        "${work}/inferred_consumer.crexx"
      )
      execute_process(
        COMMAND "${RXC}" -x --no-exe-import -i "${work}" -i "${runtime}"
                -o "${work}/missing_method" "${work}/missing_method.crexx"
        OUTPUT_VARIABLE bad_out
        ERROR_VARIABLE bad_err
        RESULT_VARIABLE bad_rc
      )
      if(bad_rc EQUAL 0 OR bad_rc EQUAL 255)
        message(FATAL_ERROR "Expected clean compile error for missing method, got rc=${bad_rc}:\n${bad_out}${bad_err}")
      endif()
      string(FIND "${bad_out}${bad_err}" "METHOD_NOT_FOUND" missing_diag)
      if(missing_diag LESS 0)
        message(FATAL_ERROR "Expected METHOD_NOT_FOUND diagnostic, got:\n${bad_out}${bad_err}")
      endif()
    endif()

    if(import_mode STREQUAL "source")
      run_checked(
        "${import_mode}/${compile_mode} provider compile"
        "${RXC}" ${mode_flag} -x --no-exe-import -i "${runtime}" -o "${work}/chain_pkg"
        "${work}/chain_pkg.crexx"
      )
      run_checked(
        "${import_mode}/${compile_mode} provider assemble"
        "${RXAS}" ${mode_flag} -o "${work}/chain_pkg.rxbin"
        "${work}/chain_pkg"
      )
    endif()

    foreach(runner IN LISTS runtime_vms)
      set(cell_outputs)
      foreach(variant IN ITEMS inferred explicit)
        execute_process(
          COMMAND "${runner}" --no-autoload
                  "${work}/${variant}_consumer.rxbin"
                  "${work}/chain_pkg.rxbin"
                  "${runtime}/library.rxbin"
          WORKING_DIRECTORY "${work}"
          OUTPUT_VARIABLE out
          ERROR_VARIABLE err
          RESULT_VARIABLE result
        )
        if(NOT result EQUAL 0)
          message(FATAL_ERROR "${import_mode}/${compile_mode}/${variant} failed on ${runner} (${result}):\n${out}${err}")
        endif()
        string(STRIP "${out}" out_trimmed)
        if(NOT out_trimmed STREQUAL "CHAIN20_OK|210")
          message(FATAL_ERROR "${import_mode}/${compile_mode}/${variant} unexpected output on ${runner}: '${out_trimmed}'")
        endif()
        list(APPEND cell_outputs "${out_trimmed}")
      endforeach()
      list(GET cell_outputs 0 inferred_out)
      list(GET cell_outputs 1 explicit_out)
      if(NOT inferred_out STREQUAL explicit_out)
        message(FATAL_ERROR "Inferred vs explicit output mismatch: '${inferred_out}' vs '${explicit_out}'")
      endif()
    endforeach()
  endforeach()
endforeach()
