# Only a fresh launcher's marked task directory is disposable.
if(NOT DEFINED WORK OR NOT EXISTS "${WORK}/.opt-verify-owned")
  message(FATAL_ERROR "Refusing unowned opt_verify cleanup")
endif()
get_filename_component(name "${WORK}" NAME)
if(NOT name MATCHES "^crexx-opt-verify-run[.]")
  message(FATAL_ERROR "Refusing unexpected opt_verify scratch name")
endif()
file(REMOVE_RECURSE "${WORK}")
