# The relay's tests, label relay. relay_stream_proof (BRIEF-S5-02) runs a small cpp-httplib server
# standing for the relay, with fixed keys, and drives it with cpp-httplib's own client: the stream
# of server-sent events, reconnecting, lines, a wrong key, the page, a quiet stream, eight seats
# with two streams each, and stopping with streams open. It uses no network beyond the local
# machine and links nothing but httplib and nlohmann_json.
add_executable(relay_stream_proof stream_proof.cpp)
target_link_libraries(relay_stream_proof PRIVATE httplib nlohmann_json)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(relay_stream_proof PRIVATE -Wall -Wextra)
endif()

add_test(NAME relay_stream_proof COMMAND relay_stream_proof)
# Every check has a timeout of its own; this is the limit for the whole run.
set_tests_properties(relay_stream_proof PROPERTIES LABELS relay TIMEOUT 60)

# DIAGNOSTIC (to be reverted): run the proof during the build, with and without TCP_NODELAY, so its
# timings show in the workflow's build log on both platforms.
add_custom_command(TARGET relay_stream_proof POST_BUILD
                   COMMAND relay_stream_proof
                   COMMAND ${CMAKE_COMMAND} -E env RELAY_PROOF_TCP_NODELAY=1 $<TARGET_FILE:relay_stream_proof>
                   VERBATIM)
