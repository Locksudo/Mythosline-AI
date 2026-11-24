add_library(engine_common STATIC
    doc.cpp
    hash.cpp
    problem.cpp
    schema.cpp
    value.cpp
)
target_include_directories(engine_common PUBLIC ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(engine_common PRIVATE engine_warnings)
