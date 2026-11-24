// Proves the three vendored libraries build and run. The only file allowed to include all three.
#include <cstdint>
#include <string>
#include <string_view>

#include <json.hpp>
#include <lua.hpp>
#include <toml.hpp>

#include "check.hpp"

namespace {

void test_toml() {
    toml::table table = toml::parse(std::string_view("a = 1"));
    const toml::node* a = table.get("a");
    CHECK(a != nullptr);
    if (!a) return;
    CHECK(a->value<std::int64_t>() == std::int64_t{1});
    CHECK_EQ(a->source().begin.line, 1u);
    CHECK_EQ(a->source().begin.column, 5u);
}

void test_lua() {
    // The `lua` target is built with a fixed hash seed of 0 (third_party/VERSIONS.md).
    CHECK_EQ(luaL_makeseed(nullptr), 0u);

    lua_State* L = luaL_newstate();
    CHECK(L != nullptr);
    if (!L) return;
    CHECK_EQ(luaL_loadstring(L, "return 2 + 3"), LUA_OK);
    CHECK_EQ(lua_pcall(L, 0, 1, 0), LUA_OK);
    CHECK(lua_isinteger(L, -1));
    CHECK_EQ(lua_tointeger(L, -1), lua_Integer{5});
    lua_close(L);
}

void test_json() {
    const std::string text = R"({"x":[1,true,"s"]})";
    const nlohmann::json j = nlohmann::json::parse(text);
    CHECK(j.at("x").at(0) == 1);
    CHECK(j.at("x").at(1) == true);
    CHECK(j.at("x").at(2) == "s");
    CHECK_EQ(j.dump(), text);
}

}  // namespace

int main() {
    test_toml();
    test_lua();
    test_json();
    return test_result();
}
