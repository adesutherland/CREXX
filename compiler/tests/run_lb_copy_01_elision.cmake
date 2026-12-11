foreach(required_var RXC RXAS RXVM RXBVM IMPORT_DIR LIBRARY SOURCE WITNESS WORK)
  if(NOT DEFINED ${required_var})
    message(FATAL_ERROR "Missing required variable: ${required_var}")
  endif()
endforeach()

function(extract_proc_body image header out_var)
  string(FIND "${image}" "${header} .locals=" body_start)
  if(body_start LESS 0)
    message(FATAL_ERROR "Could not locate procedure ${header}")
  endif()
  string(SUBSTRING "${image}" ${body_start} -1 tail)
  string(REGEX MATCH "^[^\n]+\n([ \t]+[^\n]*\n|[a-zA-Z0-9_]+:\n|\n)*" body "${tail}")
  set(${out_var} "${body}" PARENT_SCOPE)
endfunction()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

# 1. Assemble and execute the independent handwritten RXAS target witness.
execute_process(COMMAND "${RXAS}" -o "${WORK}/witness.rxbin" "${WITNESS}"
                OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE res)
if(NOT res EQUAL 0)
  message(FATAL_ERROR "rxas failed on handwritten LB-COPY-01 witness: ${out}${err}")
endif()
execute_process(COMMAND "${RXVM}" "${LIBRARY}" "${WORK}/witness.rxbin"
                OUTPUT_VARIABLE witness_out ERROR_VARIABLE err RESULT_VARIABLE res)
string(REPLACE "\r\n" "\n" witness_out "${witness_out}")
if(NOT res EQUAL 0 OR NOT witness_out STREQUAL "8\n10\n12\n1.25\n51251.25\n")
  message(FATAL_ERROR "Handwritten LB-COPY-01 witness output mismatch (${res}): ${witness_out}${err}")
endif()

# 2. Compile and run both noopt and opt builds on RXVM and RXBVM; outputs must match the witness.
foreach(mode IN ITEMS noopt opt)
  set(flags)
  if(mode STREQUAL "noopt")
    list(APPEND flags -n)
  endif()
  execute_process(COMMAND "${RXC}" ${flags} -i "${IMPORT_DIR}" -o "${WORK}/${mode}" "${SOURCE}"
                  OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE res)
  if(NOT res EQUAL 0)
    message(FATAL_ERROR "rxc (${mode}) failed on lb_copy_01_elision: ${out}${err}")
  endif()
  execute_process(COMMAND "${RXAS}" -o "${WORK}/${mode}.rxbin" "${WORK}/${mode}"
                  OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE res)
  if(NOT res EQUAL 0)
    message(FATAL_ERROR "rxas (${mode}) failed on lb_copy_01_elision: ${out}${err}")
  endif()
  foreach(vm IN ITEMS RXVM RXBVM)
    execute_process(COMMAND "${${vm}}" "${LIBRARY}" "${WORK}/${mode}.rxbin"
                    OUTPUT_VARIABLE run_out ERROR_VARIABLE err RESULT_VARIABLE res)
    string(REPLACE "\r\n" "\n" run_out "${run_out}")
    if(NOT res EQUAL 0 OR NOT run_out STREQUAL "${witness_out}")
      message(FATAL_ERROR "lb_copy_01_elision (${mode}/${vm}) mismatch:\nExpected:\n${witness_out}\nActual:\n${run_out}${err}")
    endif()
  endforeach()
endforeach()

# 3. Verify structural emitted-code quality contracts on opt RXAS against handwritten target expectations.
file(READ "${WORK}/opt.rxas" opt_rxas)

extract_proc_body("${opt_rxas}" "makeVec()" makevec_body)
if(makevec_body MATCHES "(^|\n)[ \t]+copy[ \t]")
  message(FATAL_ERROR "makeVec() retained an unnecessary factory BLOCK_EXPR copy:\n${makevec_body}")
endif()

extract_proc_body("${opt_rxas}" "§lb_copy_01_elision.tree.probeorder()" probe_body)
if(probe_body MATCHES "(^|\n)[ \t]+copy[ \t]+r[0-9]+,a1")
  message(FATAL_ERROR "Tree.probeOrder() copied §this instead of sharing read-only detached-guard receiver:\n${probe_body}")
endif()
if(probe_body MATCHES "call[0-9]*[ \t]+[^\n]*(isred|comparekey)\\(\\)")
  message(FATAL_ERROR "Tree.probeOrder() failed to inline isRed/compareKey:\n${probe_body}")
endif()

extract_proc_body("${opt_rxas}" "§lb_copy_01_elision.detector.measurespan()" span_body)
if(span_body MATCHES "(^|\n)[ \t]+copy[ \t]")
  message(FATAL_ERROR "Detector.measureSpan() retained an unnecessary whole-value copy:\n${span_body}")
endif()
if(NOT span_body MATCHES "(^|\n)[ \t]+attrgetf[ \t]")
  message(FATAL_ERROR "Detector.measureSpan() did not fuse scalar float getters into attrgetf:\n${span_body}")
endif()

# Negative hazard controls MUST retain whole-object copy isolation.
extract_proc_body("${opt_rxas}" "§lb_copy_01_elision.detector.snapshotsurvivesmutation()" snap_body)
if(NOT snap_body MATCHES "(^|\n)[ \t]+copy[ \t]")
  message(FATAL_ERROR "Detector.snapshotSurvivesMutation() unsafely elided required snapshot copy:\n${snap_body}")
endif()

extract_proc_body("${opt_rxas}" "§lb_copy_01_elision.detector.localmutationisolated()" mut_body)
if(NOT mut_body MATCHES "(^|\n)[ \t]+copy[ \t]")
  message(FATAL_ERROR "Detector.localMutationIsolated() unsafely elided required local mutation copy:\n${mut_body}")
endif()
