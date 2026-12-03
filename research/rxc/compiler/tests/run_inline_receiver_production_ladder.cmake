foreach(required_var RXC RXAS RXVM RXBVM IMPORT_DIR LIBRARY SOURCE WORK)
  if(NOT DEFINED ${required_var})
    message(FATAL_ERROR "Missing required variable: ${required_var}")
  endif()
endforeach()

function(extract_body image header next_header out_var)
  string(FIND "${image}" "${header} .locals=" body_start)
  string(FIND "${image}" "${next_header} .locals=" body_end)
  if(body_start LESS 0 OR body_end LESS_EQUAL body_start)
    message(FATAL_ERROR "Could not isolate ${header}")
  endif()
  math(EXPR body_length "${body_end} - ${body_start}")
  string(SUBSTRING "${image}" ${body_start} ${body_length} body)
  set(${out_var} "${body}" PARENT_SCOPE)
endfunction()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
execute_process(
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${SOURCE}"
          "${WORK}/inline_receiver_production_ladder.crexx"
  RESULT_VARIABLE res)
if(NOT res EQUAL 0)
  message(FATAL_ERROR "Failed to stage production receiver-ladder source")
endif()

foreach(mode opt noopt)
  if(mode STREQUAL "noopt")
    set(opt_arg -n)
  else()
    set(opt_arg "")
  endif()
  execute_process(
    COMMAND "${RXC}" ${opt_arg} -i "${IMPORT_DIR}" -o "probe-${mode}"
            inline_receiver_production_ladder.crexx
    WORKING_DIRECTORY "${WORK}"
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err
    RESULT_VARIABLE res)
  if(NOT res EQUAL 0)
    message(FATAL_ERROR "rxc failed on ${mode} production receiver ladder: ${out}${err}")
  endif()
  execute_process(
    COMMAND "${RXAS}" -o "probe-${mode}.rxbin" "probe-${mode}"
    WORKING_DIRECTORY "${WORK}"
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err
    RESULT_VARIABLE res)
  if(NOT res EQUAL 0)
    message(FATAL_ERROR "rxas failed on ${mode} production receiver ladder: ${out}${err}")
  endif()

  foreach(vm RXVM RXBVM)
    execute_process(
      COMMAND "${${vm}}" "${LIBRARY}" "${WORK}/probe-${mode}.rxbin"
      WORKING_DIRECTORY "${WORK}"
      OUTPUT_VARIABLE run_out
      ERROR_VARIABLE err
      RESULT_VARIABLE res)
    string(REPLACE "\r\n" "\n" run_out "${run_out}")
    if(NOT res EQUAL 0 OR NOT run_out STREQUAL "41\n42\n7\n3\n9\n9\n9\n9\n")
      message(FATAL_ERROR
        "${vm} ${mode} production receiver-ladder mismatch: ${run_out}${err}")
    endif()
  endforeach()
endforeach()

file(READ "${WORK}/probe-opt.rxas" image)
set(ns "§inline_receiver_production_ladder.probe.")
extract_body("${image}" "main()"
             "§inline_receiver_production_ladder.box.§factory()" main_body)
extract_body("${image}" "${ns}unusedcaller()" "${ns}formalcaller()" unused_body)
extract_body("${image}" "${ns}formalcaller()" "${ns}referencecaller()" formal_body)
string(FIND "${image}" "${ns}referencecaller() .locals=" reference_start)
if(reference_start LESS 0)
  message(FATAL_ERROR "Could not isolate referenceCaller")
endif()
string(SUBSTRING "${image}" ${reference_start} -1 reference_body)

if(unused_body MATCHES [=[call[0-9]* [^\n]*[.]unused[(][)]]=] OR
   unused_body MATCHES "copy[ \t]+r[0-9]+,a1")
  message(FATAL_ERROR
    "Unused multi-return receiver was not directly placed:\n${unused_body}")
endif()

if(formal_body MATCHES [=[call[0-9]* [^\n]*[.]replace[(][)]]=] OR
   formal_body MATCHES "copy[ \t]+a2,r[0-9]+")
  message(FATAL_ERROR
    "Private by-value formal receiver retained a call/copyback:\n${formal_body}")
endif()
string(REGEX MATCH [=[[.]meta "inline_receiver_production_ladder[.]probe[.]formalcaller[.]item"="b" "[^"]+" (r[0-9]+)]=]
       formal_binding "${formal_body}")
set(formal_register "${CMAKE_MATCH_1}")
if(formal_binding STREQUAL "" OR
   NOT formal_body MATCHES "(copy|swap) ${formal_register},a2" OR
   NOT formal_body MATCHES "assertinitialized ${formal_register}(\n|[ \t])")
  message(FATAL_ERROR "Plain object formal lost its private entry value:\n${formal_body}")
endif()

if(reference_body MATCHES [=[call[0-9]* [^\n]*[.]replace[(][)]]=])
  message(FATAL_ERROR "Reference-formal method unexpectedly retained a call:\n${reference_body}")
endif()
if(reference_body MATCHES "\n[ \t]+copy " OR
   NOT reference_body MATCHES "assertinitialized a2(\n|[ \t])")
  message(FATAL_ERROR
    "EXPOSE receiver was not used as live caller storage:\n${reference_body}")
endif()

# This one indexed EXPOSE call must exercise the inline selected-cell binding,
# rather than pass only because an ordinary referenceCaller call remains.
if(main_body MATCHES [=[call[0-9]* [^\n]*[.]referencecaller[(][)]]=])
  message(FATAL_ERROR "EXPOSE wrapper remained a call in main:\n${main_body}")
endif()
string(FIND "${main_body}" "probe.referenceCaller(items[1])" selected_start)
string(FIND "${main_body}" "items[1].read()" selected_end)
if(selected_start LESS 0 OR selected_end LESS_EQUAL selected_start)
  message(FATAL_ERROR "Indexed EXPOSE source section is missing")
endif()
math(EXPR selected_length "${selected_end} - ${selected_start}")
string(SUBSTRING "${main_body}" ${selected_start} ${selected_length} selected_body)
string(REGEX MATCH "\n[ \t]+link (r[0-9]+),r[0-9]+" selected_binding "${selected_body}")
set(selected_register "${CMAKE_MATCH_1}")
if(selected_binding STREQUAL "" OR
   NOT selected_body MATCHES "\n[ \t]+unlinkn? [^\n]*${selected_register}([^0-9]|$)")
  message(FATAL_ERROR "Indexed EXPOSE binding lost its scoped LINK/UNLINK:\n${selected_body}")
endif()
