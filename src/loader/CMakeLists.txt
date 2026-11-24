# The loader (BRIEF-S1-02). toml++ is private: only toml_reader.cpp includes it.
add_library(engine_loader STATIC
    loader.cpp
    path_rules.cpp
    toml_reader.cpp
)
target_link_libraries(engine_loader
    PUBLIC engine_common
    PRIVATE engine_warnings tomlplusplus
)
