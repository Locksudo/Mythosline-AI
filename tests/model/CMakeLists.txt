engine_add_test(model_scripted_backend model scripted_backend_test.cpp LIBS engine_model)

engine_add_test(model_anthropic_json model anthropic_json_test.cpp LIBS engine_model nlohmann_json)

# A tool's input schema (BRIEF-S6-04, D-099): sent as given, or built from its parameters as before.
engine_add_test(model_tool_input_schema model tool_input_schema_test.cpp LIBS engine_model nlohmann_json)

# The stream reader needs no network, so this runs in a build without libcurl too.
engine_add_test(model_anthropic_stream model anthropic_stream_test.cpp LIBS engine_model nlohmann_json)

# Reaches the private helpers in src/model/anthropic_detail.hpp, and knows which backend was built.
engine_add_test(model_anthropic_backend model anthropic_backend_test.cpp LIBS engine_model)
target_include_directories(model_anthropic_backend PRIVATE ${PROJECT_SOURCE_DIR}/src/model)
if(ENGINE_ANTHROPIC)
    target_compile_definitions(model_anthropic_backend PRIVATE ENGINE_TEST_ANTHROPIC=1)
else()
    target_compile_definitions(model_anthropic_backend PRIVATE ENGINE_TEST_ANTHROPIC=0)
endif()

# The second cache point (BRIEF-S6-07, D-079): the end of the window marked in the request body.
engine_add_test(model_anthropic_window_cache model window_cache_test.cpp LIBS engine_model nlohmann_json)

# The session's real request, written by the Anthropic backend, over tests/session/fixtures/made read
# in place (this test runs from tests/model).
engine_add_test(model_session_request_layout model session_request_layout_test.cpp
                LIBS engine_session engine_loader engine_model nlohmann_json)

# The effort (BRIEF-S6-11): AnthropicConfig::effort sent as output_config straight after max_tokens, in
# the whole request and the streamed one, on every request. No libcurl needed.
engine_add_test(model_effort model effort_test.cpp LIBS engine_model nlohmann_json)
