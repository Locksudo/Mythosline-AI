add_library(engine_save STATIC
    files.cpp
    format.cpp
    lock.cpp
    replace_file.cpp
    save.cpp
)
target_link_libraries(engine_save
    PUBLIC engine_common
    PRIVATE engine_warnings nlohmann_json
)
