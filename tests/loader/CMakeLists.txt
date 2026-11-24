# Loader tests (BRIEF-S1-02). Each runs from this directory, so fixtures are at fixtures/<name>.
engine_add_test(loader_path_rules loader path_rules_test.cpp LIBS engine_loader)
engine_add_test(loader_parse_toml loader toml_reader_test.cpp LIBS engine_loader)
engine_add_test(loader_load_experience loader load_experience_test.cpp LIBS engine_loader)

# Files that need \r\n or a byte-order mark are written at run time here, never in the source tree.
target_compile_definitions(loader_load_experience PRIVATE
    LOADER_SCRATCH_DIR="${CMAKE_CURRENT_BINARY_DIR}/scratch")
