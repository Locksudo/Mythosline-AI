add_library(engine_store STATIC
    store.cpp
)
target_link_libraries(engine_store PUBLIC engine_common PRIVATE engine_warnings)
