# The relay's tests, label relay. No test uses the network beyond the local machine, and none needs
# an API key.
#
# relay_stream_proof (BRIEF-S5-02) runs a small cpp-httplib server standing for the relay, with
# fixed keys, and drives it with cpp-httplib's own client: the stream of server-sent events,
# reconnecting, lines, a wrong key, the page, a quiet stream, eight seats with two streams each, and
# stopping with streams open. It uses no network beyond the local machine and links nothing but
# httplib and nlohmann_json.
add_executable(relay_stream_proof stream_proof.cpp)
target_link_libraries(relay_stream_proof PRIVATE httplib nlohmann_json)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(relay_stream_proof PRIVATE -Wall -Wextra)
endif()

add_test(NAME relay_stream_proof COMMAND relay_stream_proof)
# Every check has a timeout of its own; this is the limit for the whole run.
set_tests_properties(relay_stream_proof PROPERTIES LABELS relay TIMEOUT 60)

# The relay itself (BRIEF-S5-06, two more from BRIEF-S6-16, two from BRIEF-S7-14 and one
# from BRIEF-S7-16). relay_independent checks that
# relay/ stands alone. The others are C++ programs that start mythosline-relay as a child process through
# client_platform and speak HTTP to it with cpp-httplib's own client; they share support.cpp. As a
# front-end's test runs the real engine, as the acceptance tests do, relay_plays_coterie is given the
# engine, the acceptance helper acceptance_player_lines and the two-player example from the source
# tree, relay_plays_corrections the engine and the example, and relay_plays_put_back the engine and the
# relay's own experience experiences/night_ferry; relay_endings, relay_within_budget,
# relay_close_and_flags, relay_retry_refusals and relay_installed_page the client's stand-in engine,
# which plays the scripts under scripts/ or one the test writes. Each waits with limits of its own;
# 120 seconds is the limit for the whole run.
function(relay_test_program name source)
    add_executable(${name} ${source} support.cpp)
    target_link_libraries(${name} PRIVATE client_platform nlohmann_json httplib)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${name} PRIVATE -Wall -Wextra)
    endif()
endfunction()

# 1. relay/ includes no engine header, links nothing of the engine's and adds no include directory
#    outside itself.
add_test(NAME relay_independent COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/independent.cmake)

# 2. The two-player example's scripted test case played through the relay over HTTP.
relay_test_program(relay_plays_coterie plays_coterie.cpp)
add_test(NAME relay_plays_coterie
         COMMAND relay_plays_coterie $<TARGET_FILE:mythosline> $<TARGET_FILE:mythosline-relay>
                 $<TARGET_FILE:acceptance_player_lines> ${PROJECT_SOURCE_DIR}/examples/v5_coterie
                 $<TARGET_FILE_DIR:mythosline-relay>/page.html ${CMAKE_CURRENT_BINARY_DIR}/plays_coterie)

# 3. How a session ends, how lines are refused and paired with the engine's refusals, and the
#    command line, against the stand-in engine.
relay_test_program(relay_endings endings.cpp)
add_test(NAME relay_endings
         COMMAND relay_endings $<TARGET_FILE:mythosline-relay> $<TARGET_FILE:client_fake_engine>
                 ${CMAKE_CURRENT_SOURCE_DIR}/scripts ${CMAKE_CURRENT_BINARY_DIR}/endings)

# 4. Eight players with two streams each through twenty turns, within the relay's memory budget.
relay_test_program(relay_within_budget within_budget.cpp)
add_test(NAME relay_within_budget
         COMMAND relay_within_budget $<TARGET_FILE:mythosline-relay> $<TARGET_FILE:client_fake_engine>
                 ${CMAKE_CURRENT_BINARY_DIR}/within_budget)

# 5. From BRIEF-S6-16: the two-player example's test case of corrections and a close,
#    scenes/tests/corrections.toml, played through the relay over HTTP, each correction posted to the
#    seat's correct path and the session closed from the relay's standard input.
relay_test_program(relay_plays_corrections plays_corrections.cpp)
add_test(NAME relay_plays_corrections
         COMMAND relay_plays_corrections $<TARGET_FILE:mythosline> $<TARGET_FILE:mythosline-relay>
                 ${PROJECT_SOURCE_DIR}/examples/v5_coterie ${CMAKE_CURRENT_BINARY_DIR}/plays_corrections)

# 6. From BRIEF-S6-16: /close, the pairing of protocol 3's new answers with the queue of lines, and
#    narration flags, against the stand-in engine.
relay_test_program(relay_close_and_flags close_and_flags.cpp)
add_test(NAME relay_close_and_flags
         COMMAND relay_close_and_flags $<TARGET_FILE:mythosline-relay> $<TARGET_FILE:client_fake_engine>
                 ${CMAKE_CURRENT_SOURCE_DIR}/scripts ${CMAKE_CURRENT_BINARY_DIR}/close_and_flags)

# 7. From BRIEF-S7-14: the relay's own test experience, whose opening, a player's turn and closing are
#    each put back once, and asked for again through a seat's retry path and by the host.
relay_test_program(relay_plays_put_back plays_put_back.cpp)
add_test(NAME relay_plays_put_back
         COMMAND relay_plays_put_back $<TARGET_FILE:mythosline> $<TARGET_FILE:mythosline-relay>
                 ${CMAKE_CURRENT_SOURCE_DIR}/experiences/night_ferry ${CMAKE_CURRENT_BINARY_DIR}/plays_put_back)

# 8. From BRIEF-S7-14: the place each answer to a retry takes in the queue of lines, and every refusal of a
#    retry, against the stand-in engine.
relay_test_program(relay_retry_refusals retry_refusals.cpp)
add_test(NAME relay_retry_refusals
         COMMAND relay_retry_refusals $<TARGET_FILE:mythosline-relay> $<TARGET_FILE:client_fake_engine>
                 ${CMAKE_CURRENT_SOURCE_DIR}/scripts ${CMAKE_CURRENT_BINARY_DIR}/retry_refusals)

# 9. From BRIEF-S7-16: the relay in a bin/ finds its page in the share/mythosline/ beside it, started from
#    another directory, against the stand-in engine.
relay_test_program(relay_installed_page installed_page.cpp)
add_test(NAME relay_installed_page
         COMMAND relay_installed_page $<TARGET_FILE:mythosline-relay> $<TARGET_FILE:client_fake_engine>
                 ${CMAKE_CURRENT_SOURCE_DIR}/scripts ${CMAKE_CURRENT_BINARY_DIR}/installed_page)

set_tests_properties(relay_independent relay_plays_coterie relay_endings relay_within_budget
                     relay_plays_corrections relay_close_and_flags relay_plays_put_back
                     relay_retry_refusals relay_installed_page
                     PROPERTIES LABELS relay TIMEOUT 120)
