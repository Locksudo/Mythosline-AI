# The tests of a release (BRIEF-S7-16; design section 20). Added after every program has its target.

# cli_version, client_version and relay_version, each with its part's label: `<program> --version` prints
# one line, with the build's ENGINE_VERSION, and exits with 0; with anything else on the command line it is a
# usage error. They are here, as one script, since the client's and the relay's own tests name nothing of
# the source tree's top.
function(version_test name label program line)
    add_test(NAME ${name}
             COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:${program}> -DNAME=${program} "-DLINE=${line}"
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/version.cmake)
    set_tests_properties(${name} PROPERTIES LABELS ${label} TIMEOUT 60)
endfunction()
version_test(cli_version cli mythosline "mythosline ${ENGINE_VERSION} (protocol 3, save format 4)")
version_test(client_version client mythosline-client "mythosline-client ${ENGINE_VERSION}")
version_test(relay_version relay mythosline-relay "mythosline-relay ${ENGINE_VERSION}")

# packaging_archive: packaging/make_archive.cmake makes an archive of this build, and the platform's proving
# script proves it, with --offline. All it writes is in this build directory, and is removed.
add_test(NAME packaging_archive
         COMMAND ${CMAKE_COMMAND} -DBUILD=${CMAKE_BINARY_DIR} -DPACKAGING=${PROJECT_SOURCE_DIR}/packaging
                 -DWORK=${CMAKE_CURRENT_BINARY_DIR}/archive -P ${CMAKE_CURRENT_SOURCE_DIR}/archive.cmake)
set_tests_properties(packaging_archive PROPERTIES LABELS packaging TIMEOUT 300)
