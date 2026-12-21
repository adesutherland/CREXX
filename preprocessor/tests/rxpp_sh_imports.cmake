# The editor indexes bytecode beside the parser for every new document.
# These fixtures need the standard runtime and its exits. Keep the actual
# RXPP executable and maclib lookup unchanged, including default lookup.
get_filename_component(_bin "${RXPP_SH_BIN}" DIRECTORY)
get_filename_component(_name "${RXPP_SH_BIN}" NAME)
file(MAKE_DIRECTORY "${WORK}/parser")
foreach(_file IN ITEMS "${_name}" library.rxbin rxcexits.rxbin)
    file(COPY_FILE "${_bin}/${_file}" "${WORK}/parser/${_file}" ONLY_IF_DIFFERENT)
endforeach()
set(RXPP_SH_BIN "${WORK}/parser/${_name}")
