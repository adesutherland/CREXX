cmake_minimum_required(VERSION 3.24)
if(NOT VMS)
  message(FATAL_ERROR "Task execution requires a concrete VM")
endif()
file(MAKE_DIRECTORY "${WORK}")

function(run)
  execute_process(COMMAND ${ARGV} WORKING_DIRECTORY "${WORK}"
    RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err
    OUTPUT_STRIP_TRAILING_WHITESPACE)
  if(NOT status STREQUAL "0")
    message(FATAL_ERROR "${ARGV} failed (${status})\n${out}\n${err}")
  endif()
  set(output "${out}" PARENT_SCOPE)
endfunction()

function(check_symbols file)
  cmake_parse_arguments(EXPECT "" "" "KEEP;DROP" ${ARGN})
  file(READ "${WORK}/${file}.rxas" image)
  foreach(symbol IN LISTS EXPECT_KEEP EXPECT_DROP)
    string(FIND "${image}" ".meta \"${symbol}\"=\"b\" " pos)
    if(symbol IN_LIST EXPECT_KEEP AND pos EQUAL -1)
      message(FATAL_ERROR "${file} missing ${symbol}")
    elseif(symbol IN_LIST EXPECT_DROP AND NOT pos EQUAL -1)
      message(FATAL_ERROR "${file} retained ${symbol}")
    endif()
  endforeach()
endfunction()

# Independent RXAS roots. Only the receiver method needs conversions.
# Both ambiguous leaf candidates must survive. The owner-qualified input
# and the built-in channel value must not acquire unrelated factories.
set(codec concurrency.channelvalue_impl.§factory.from_encoded concurrency.channelvalue_impl.encode)
set(context concurrency.taskcontext_impl.§factory.new)
set(typed task.typed task.box.foo task.box.§factory.from_channel
    task.input.§factory.from_channel task.answer.to_channel
    first.item.§factory.from_channel second.item.§factory.from_channel ${codec})
set(decoys other.input.§factory.from_channel concurrency.channelvalue.§factory.from_channel ${context})
run("${RXAS}" -o shape.rxbin "${CMAKE_CURRENT_LIST_DIR}/link-gc-task")
run("${RXLINK}" -s --gc-procs -o primitive shape)
run("${RXDAS}" -o primitive.rxas primitive.rxbin)
check_symbols(primitive KEEP task.procedure DROP ${typed} ${decoys})
file(WRITE "${WORK}/typed.ctl" "KEEP EXPORT \"task.typed\"\n")
run("${RXLINK}" -s --gc-procs -c typed.ctl -o typed shape)
run("${RXDAS}" -o typed.rxas typed.rxbin)
check_symbols(typed KEEP task.procedure ${typed} DROP ${decoys})

# Procedures have no member row. The same relocation now names a task
# whose descriptor alone requires an object argument and typed result.
file(READ "${CMAKE_CURRENT_LIST_DIR}/link-gc-task.rxas" shape)
string(REPLACE "\".int\" primitive() \"n=.int\"" "\".task..answer\" primitive() \"n=.task..input\""
  transfer "${shape}")
file(WRITE "${WORK}/transfer.rxas" "${transfer}")
run("${RXAS}" transfer)
run("${RXLINK}" -s --gc-procs -o procedure transfer)
run("${RXDAS}" -o procedure.rxas procedure.rxbin)
check_symbols(procedure KEEP task.procedure task.input.§factory.from_channel task.answer.to_channel ${codec}
  DROP task.box.foo task.box.§factory.from_channel first.item.§factory.from_channel second.item.§factory.from_channel ${decoys})

# Real taskwork runs through the executor and closes the local pool.
run("${RXC}" --no-exe-import -i "${BIN}" -o worker "${CMAKE_CURRENT_LIST_DIR}/link-gc-taskwork.crexx")
check_symbols(worker KEEP gc_task.unused)
run("${RXAS}" worker)
foreach(mode IN ITEMS plain gc)
  set(flags)
  if(mode STREQUAL "gc")
    set(flags --gc-procs)
  endif()
  run("${RXLINK}" -s ${flags} -o "${mode}" worker "${BIN}/library.rxbin" "${BIN}/classlib.rxbin")
  foreach(vm IN LISTS VMS)
    run("${vm}" --no-autoload "${mode}.rxbin")
    if(NOT output STREQUAL "42")
      message(FATAL_ERROR "${mode} ${vm} taskwork expected 42, got ${output}")
    endif()
  endforeach()
endforeach()
run("${RXDAS}" -o gc.rxas gc.rxbin)
check_symbols(gc KEEP gc_task.imagework.§factory gc_task.imagework.run ${context} ${codec} DROP gc_task.unused)
