# Reuse the public RXBIN files in a fresh distribution tree. Consumers use
# the ordinary product target names and normal installation destinations.
include("${CMAKE_SOURCE_DIR}/cmake/CrexxClassicUnicode.cmake")
# The C compatibility library in the SDK uses the native case tables from
# this generator even when the Classic runtime image is already available.
crexx_classic_unicode_source("${CMAKE_CURRENT_BINARY_DIR}/generated/RexxClassicUnicodeProperties.crexx")

function(crexx_distribution_library package name)
    string(REPLACE "-" "_" target "${name}")
    set(image "${CMAKE_BINARY_DIR}/bin/${name}.rxbin")
    configure_file("${CREXX_DISTRIBUTION_ROOT}/${package}/lib/${name}.rxbin" "${image}" COPYONLY)
    add_custom_target(${target} DEPENDS "${image}")
    crexx_install_bytecode(${target} "${image}")
endfunction()

foreach(name IN ITEMS library rxfnsl rxfnsl-analysis rxfnsl-rxas rxfnsl-rxas-assemble
        rxfnsl-execute llbcompiler rxlanglib llbinmeta llfileoutput llrxastext llcoredecl)
    crexx_distribution_library(rxbin "${name}")
endforeach()
foreach(name IN ITEMS rxfnsc rxunicode-core llctarget llccompiler llcdynamic llcbrowser)
    crexx_distribution_library(level-c "${name}")
endforeach()
crexx_distribution_library(level-g rxfnsg)
crexx_distribution_library(level-g llgcompiler)
crexx_distribution_library(level-g llgdynamic)
configure_file("${CMAKE_BINARY_DIR}/bin/llfileoutput.rxbin"
    "${CMAKE_BINARY_DIR}/langtools/common/llfileoutput.rxbin" COPYONLY)
configure_file("${CMAKE_BINARY_DIR}/bin/llcoredecl.rxbin"
    "${CMAKE_BINARY_DIR}/langtools/common/llcoredecl.rxbin" COPYONLY)
