# The promoted libraries supply RXI1, while the C compiler can import only
# I6/I7 bodies. Give a shape test the real C templates for the modules it
# exercises. Keep them out of the product and of the runtime library list.
function(crexx_legacy_inline_imports output)
  cmake_parse_arguments(PARSE_ARGV 1 fixture "" "" "MODULES;LIBRARIES")
  if(NOT WORK OR NOT fixture_MODULES)
    message(FATAL_ERROR "C inline fixtures require a private work directory and modules")
  endif()
  set(templates "${WORK}/templates")
  set(imports "${templates}")
  file(MAKE_DIRECTORY "${templates}")
  if(fixture_LIBRARIES)
    file(MAKE_DIRECTORY "${WORK}/runtime")
    foreach(library IN LISTS fixture_LIBRARIES)
      get_filename_component(name "${library}" NAME)
      file(COPY_FILE "${library}" "${WORK}/runtime/${name}" ONLY_IF_DIFFERENT)
    endforeach()
    list(APPEND imports "${WORK}/runtime")
  endif()

  # Compile in dependency order. A wrapper's effect summary is computed
  # when its own body is compiled, before the consumer imports it.
  foreach(module IN LISTS fixture_MODULES)
    get_filename_component(name "${module}" NAME)
    set(stem "${templates}/${name}")
    execute_process(
      COMMAND "${RXC}" -x --no-exe-import -i "${imports}" -o "${stem}"
              "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../lib/${module}.crexx"
      WORKING_DIRECTORY "${templates}"
      COMMAND_ERROR_IS_FATAL ANY)
    execute_process(
      COMMAND "${RXAS}" "${stem}"
      WORKING_DIRECTORY "${templates}"
      COMMAND_ERROR_IS_FATAL ANY)
  endforeach()
  set(${output} "${imports}" PARENT_SCOPE)
endfunction()
