# The relay (design section 19): engine-relay, a separate program that will start `engine serve` as
# a child process and let each player play their seat from a web browser over HTTP. Like the client,
# it includes no engine header and links none of the engine's libraries, only the vendored
# nlohmann/json and cpp-httplib, and it sets its own warnings. For now (BRIEF-S5-02) this directory
# holds only the proof that cpp-httplib streams as the relay needs on both target platforms; the
# relay itself comes with BRIEF-S5-06.
add_subdirectory(tests)
