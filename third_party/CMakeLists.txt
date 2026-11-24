# Vendored third-party code. Versions, sources and hashes are in VERSIONS.md.
# Include directories are SYSTEM so their headers raise no warnings in engine code.

add_library(tomlplusplus INTERFACE)
target_include_directories(tomlplusplus SYSTEM INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/tomlplusplus)

add_library(nlohmann_json INTERFACE)
target_include_directories(nlohmann_json SYSTEM INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/nlohmann)

# Lua, compiled as C from every .c file in lua/src except the stand-alone programs
# and any single-file amalgamation.
file(GLOB lua_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/lua/src/*.c)
list(FILTER lua_sources EXCLUDE REGEX "/(lua|luac|onelua)\\.c$")
add_library(lua STATIC ${lua_sources})
set_target_properties(lua PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS ON)
target_include_directories(lua SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/lua/src)
target_compile_options(lua PRIVATE -w)

# Fixed string-hash seed of 0, so table iteration order is the same on every run, no
# addresses in printed text, and hexadecimal numerals read with strtod on every platform.
# lua.h includes LUA_USER_H when it is defined; lua_config/lua_user.h defines
# luai_makeseed(), lua_pointer2str and lua_strx2number. See VERSIONS.md for what this reaches.
target_include_directories(lua PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/lua_config)
target_compile_definitions(lua PRIVATE LUA_USER_H="lua_user.h")

if(NOT WIN32)
    target_link_libraries(lua PUBLIC m)
endif()
