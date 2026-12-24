# Issue #746 regression: inferring the return type of Level L .llir..builder.finish()
# across an inferred builder chain must converge in rxc (both opt and -n) and
# produce the exact same IR graph dump on rxbvm and rxtvm as an explicit
# `graph = .llir..module` declaration.
cmake_minimum_required(VERSION 3.24)

foreach(required IN ITEMS RXC RXAS RXVM RXBVM IMPORTS_DIR LIBRARY_RXBIN RXFNSL_RXBIN WORK_ROOT)
  if(NOT DEFINED ${required} OR "${${required}}" STREQUAL "")
    message(FATAL_ERROR "Missing required -D${required}=...")
  endif()
endforeach()

file(REMOVE_RECURSE "${WORK_ROOT}")
file(MAKE_DIRECTORY "${WORK_ROOT}")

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

set(runtime_vms)
set(runtime_identities)
foreach(vm IN ITEMS "${RXVM}" "${RXBVM}")
  if(EXISTS "${vm}")
    file(REAL_PATH "${vm}" identity)
    list(FIND runtime_identities "${identity}" existing_identity)
    if(existing_identity EQUAL -1)
      list(APPEND runtime_identities "${identity}")
      list(APPEND runtime_vms "${vm}")
    endif()
  endif()
endforeach()

set(inferred_src
"options levelb
import llir

main: procedure = .int
  schema = .llir..schema()
  family = schema.family('toy',1)
  integer = family.type('integer',.llir..intcodec() as .object)
  idop = family.operation('identity')
  call idop.input('x',integer)
  call idop.output('value',integer)
  contract = schema.finish()
  builder = .llir..builder(contract)
  at = builder.synthetic('test')
  fn = builder.function('main',integer)
  entry = fn.block('entry')
  x = entry.constant(integer,'1',at)
  op = entry.operation(idop,at)
  call op.input('x',x)
  produced = op.finish()
  value = produced.namedresult('value')
  call entry.returnvalue(value,at)
  graph = builder.finish()
  say graph.dump()
  return 0
")

string(REPLACE
  "  graph = builder.finish()"
  "  graph = .llir..module\n  graph = builder.finish()"
  explicit_src
  "${inferred_src}"
)

file(WRITE "${WORK_ROOT}/small.crexx" "${inferred_src}")
file(WRITE "${WORK_ROOT}/control.crexx" "${explicit_src}")

set(reference_dump "")
foreach(variant IN ITEMS small control)
  foreach(mode IN ITEMS noopt opt)
    if(mode STREQUAL "noopt")
      set(mode_flag -n)
    else()
      set(mode_flag)
    endif()

    set(stem "${variant}_${mode}")
    run_checked(
      "${stem} rxc"
      "${RXC}" ${mode_flag} -x --no-exe-import
      -i "${IMPORTS_DIR}"
      -o "${WORK_ROOT}/${stem}.rxas"
      "${WORK_ROOT}/${variant}.crexx"
    )
    run_checked(
      "${stem} rxas"
      "${RXAS}" ${mode_flag}
      -o "${WORK_ROOT}/${stem}.rxbin"
      "${WORK_ROOT}/${stem}.rxas"
    )

    foreach(vm IN LISTS runtime_vms)
      execute_process(
        COMMAND "${vm}" --no-autoload
                "${WORK_ROOT}/${stem}.rxbin"
                "${RXFNSL_RXBIN}"
                "${LIBRARY_RXBIN}"
        WORKING_DIRECTORY "${WORK_ROOT}"
        OUTPUT_VARIABLE dump_out
        ERROR_VARIABLE dump_err
        RESULT_VARIABLE dump_rc
      )
      if(NOT dump_rc EQUAL 0)
        message(FATAL_ERROR "${stem} execution failed on ${vm} (${dump_rc}):\n${dump_out}${dump_err}")
      endif()

      foreach(expected_fragment IN ITEMS
          "core.constant 1 : toy.integer @origin:1"
          "%2 = toy.identity %1 @origin:1"
          "core.return %2 @origin:1")
        string(FIND "${dump_out}" "${expected_fragment}" found_pos)
        if(found_pos LESS 0)
          message(FATAL_ERROR "${stem} on ${vm} missing '${expected_fragment}':\n${dump_out}")
        endif()
      endforeach()

      if(reference_dump STREQUAL "")
        set(reference_dump "${dump_out}")
      elseif(NOT dump_out STREQUAL reference_dump)
        message(FATAL_ERROR "Graph dump mismatch for ${stem} on ${vm}:\n--- got ---\n${dump_out}\n--- expected ---\n${reference_dump}")
      endif()
    endforeach()
  endforeach()
endforeach()

message(STATUS "LLIR_INFERRED_BUILDER|PASS")
