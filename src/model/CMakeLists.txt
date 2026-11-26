# The model interface's two backends (BRIEF-S1-04). The JSON translation and the stream reader are
# always built, so their tests run even without libcurl; only the HTTP call depends on ENGINE_ANTHROPIC.
add_library(engine_model STATIC
    scripted_backend.cpp
    anthropic_json.cpp
    anthropic_stream.cpp
)

if(ENGINE_ANTHROPIC)
    find_package(CURL REQUIRED)
    target_sources(engine_model PRIVATE anthropic_backend.cpp)
    target_link_libraries(engine_model PRIVATE CURL::libcurl)
else()
    target_sources(engine_model PRIVATE anthropic_backend_off.cpp)
endif()

target_include_directories(engine_model PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(engine_model PUBLIC engine_common PRIVATE engine_warnings nlohmann_json)
