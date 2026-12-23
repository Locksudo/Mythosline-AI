# What `cmake --install <build directory> --prefix <directory>` installs (BRIEF-S7-16, design section 20):
# the layout of a release's archive, on Linux and on Windows. packaging/make_archive.cmake installs with
# these rules, then adds what only an archive needs.
#
#   bin/                       mythosline, mythosline-client, mythosline-relay
#   share/mythosline/
#     page.html                the relay's page, which it finds from bin/
#     examples/                the three examples, their notice and its logo
#     licences/<name>/         the engine's licence and each vendored library's
#   README.txt                 how to run the programs, from packaging/README.txt
#
# Included last by the top-level CMakeLists.txt, once every program has its target.
set(install_share share/mythosline)

install(TARGETS mythosline mythosline-client mythosline-relay RUNTIME DESTINATION bin)
install(FILES relay/page.html DESTINATION ${install_share})

# Names that begin with a dot are no part of an experience (the engine skips them too): what an editor
# or a file manager leaves behind stays out.
install(DIRECTORY examples/v5_starter examples/v5_sample examples/v5_coterie DESTINATION ${install_share}/examples
        PATTERN ".*" EXCLUDE)
install(FILES examples/NOTICE.md examples/dark-pack-logo.png DESTINATION ${install_share}/examples)

install(FILES LICENSE DESTINATION ${install_share}/licences/mythosline)
install(FILES third_party/tomlplusplus/LICENSE DESTINATION ${install_share}/licences/tomlplusplus)
install(FILES third_party/lua/LICENSE DESTINATION ${install_share}/licences/lua)
install(FILES third_party/nlohmann/LICENSE.MIT DESTINATION ${install_share}/licences/nlohmann-json)
install(FILES third_party/httplib/LICENSE DESTINATION ${install_share}/licences/cpp-httplib)

configure_file(packaging/README.txt ${CMAKE_BINARY_DIR}/packaging/README.txt @ONLY NEWLINE_STYLE LF)
install(FILES ${CMAKE_BINARY_DIR}/packaging/README.txt DESTINATION .)
