// classify_path: role, kind and ID from a relative path, and every path-rule error.
#include <string>
#include <string_view>

#include "check.hpp"
#include "engine/loader.hpp"

namespace {

using engine::FileRole;
using engine::PathInfo;
using engine::classify_path;

const std::string bad_name = "names must use lower-case letters, digits and underscores, starting with a letter: ";

void expect_entity(std::string_view path, std::string_view kind, std::string_view id) {
    const PathInfo info = classify_path(path);
    CHECK_EQ(info.error, std::string());
    CHECK(info.role == FileRole::Entity);
    CHECK_EQ(info.kind, std::string(kind));
    CHECK_EQ(info.id, std::string(id));
}

void expect_test_case(std::string_view path) {
    const PathInfo info = classify_path(path);
    CHECK_EQ(info.error, std::string());
    CHECK(info.role == FileRole::TestCase);
    CHECK_EQ(info.kind, std::string());
    CHECK_EQ(info.id, std::string());
}

void expect_error(std::string_view path, const std::string& error) {
    CHECK_EQ(classify_path(path).error, error);
}

void test_examples_from_the_brief() {
    expect_entity("scenes/elysium_gate.toml", "scene", "scene.elysium_gate");
    expect_entity("setting/facts/prince.toml", "fact", "fact.prince");
    expect_entity("rules/attributes/charisma.toml", "attribute", "attribute.charisma");
    expect_entity("rules/actions/check.toml", "action", "action.check");
    expect_entity("rules/schema/character.toml", "schema", "schema.character");
}

void test_experience_file() {
    const PathInfo info = classify_path("experience.toml");
    CHECK_EQ(info.error, std::string());
    CHECK(info.role == FileRole::Experience);
    CHECK_EQ(info.kind, std::string());
    CHECK_EQ(info.id, std::string());

    // Only at the top level: deeper down it is an ordinary entity.
    expect_entity("scenes/experience.toml", "scene", "scene.experience");
}

void test_top_level_files() {
    const std::string top =
        "files at the top level must be experience.toml or lint.toml; put content in a domain directory";
    expect_error("notes.toml", top);
    expect_error("tests.toml", top);
    expect_error("Experience.toml", top);
}

void test_test_cases() {
    expect_test_case("scenes/tests/gate_guard.toml");
    expect_test_case("rules/tests/check.toml");
    expect_test_case("tests/smoke.toml");
    expect_test_case("scenes/tests/deeper/case.toml");
    // A file named "tests" is not a directory named "tests".
    expect_entity("scenes/tests.toml", "scene", "scene.tests");
    // Test cases still follow the naming rule.
    expect_error("scenes/tests/Gate.toml", bad_name + "'Gate'");
}

void test_kinds() {
    // A single-letter directory keeps its 's'.
    expect_entity("s/x.toml", "s", "s.x");
    // Only one trailing 's' is removed.
    expect_entity("bosses/x.toml", "bosse", "bosse.x");
    expect_entity("ss/x.toml", "s", "s.x");
    expect_entity("bosss/x.toml", "boss", "boss.x");
    expect_entity("glass/x.toml", "glas", "glas.x");
    // The kind is the directory that directly contains the file.
    expect_entity("rules/traits/attributes/strength.toml", "attribute", "attribute.strength");
    expect_entity("rules/lore/charisma.toml", "lore", "lore.charisma");
    expect_entity("a1/b_2.toml", "a1", "a1.b_2");
}

void test_bad_names() {
    expect_error("scenes/Elysium.toml", bad_name + "'Elysium'");
    expect_error("Scenes/elysium.toml", bad_name + "'Scenes'");
    expect_error("scenes/2nd_act.toml", bad_name + "'2nd_act'");
    expect_error("scenes/my-scene.toml", bad_name + "'my-scene'");
    expect_error("scenes/_private.toml", bad_name + "'_private'");
    expect_error("scenes/two.dots.toml", bad_name + "'two.dots'");
    expect_error("my scenes/x.toml", bad_name + "'my scenes'");
    // The first bad name is reported, directories before the file.
    expect_error("Rules/Bad/x.toml", bad_name + "'Rules'");
    expect_error("rules/Bad/X.toml", bad_name + "'Bad'");
    // Empty names.
    expect_error("scenes/.toml", bad_name + "''");
    expect_error("scenes//x.toml", bad_name + "''");
}

void test_reserved_kind() {
    const std::string reserved = "the kind 'engine' is reserved for the engine";
    expect_error("engine/set_value.toml", reserved);
    expect_error("engines/set_value.toml", reserved);
    expect_error("rules/engines/x.toml", reserved);
    // A test case has no kind, so the reservation does not apply.
    expect_test_case("engine/tests/x.toml");
}

void test_not_toml() {
    expect_error("rules/actions/check.lua", "'rules/actions/check.lua' is not a .toml file");
    expect_error("scenes/x.TOML", "'scenes/x.TOML' is not a .toml file");
}

}  // namespace

int main() {
    test_examples_from_the_brief();
    test_experience_file();
    test_top_level_files();
    test_test_cases();
    test_kinds();
    test_bad_names();
    test_reserved_kind();
    test_not_toml();
    return test_result();
}
