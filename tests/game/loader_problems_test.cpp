// build_game on experiences the loader has already found problems in: the loader's problems are
// copied first, building carries on and never crashes, and a loader problem is not reported again
// as other problems derived from it.
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "check.hpp"
#include "engine/game.hpp"
#include "engine/loader.hpp"
#include "engine/store.hpp"
#include "support.hpp"

namespace {

using namespace engine;
using game_test::expect_problems;
using game_test::formatted;

std::vector<std::string> ids_of(const Game& game) {
    std::vector<std::string> ids;
    for (const Entity& e : game.entities) ids.push_back(e.id);
    return ids;
}

// A .toml file with a syntax error is kept by the loader with an empty root. Nothing in it is then
// reported missing, an entity whose schema does not parse is not checked, and a reference to an
// entity whose file does not parse still resolves.
void test_syntax_errors() {
    const Experience exp = load_experience("fixtures/syntax_errors");
    CHECK_EQ(exp.problems.size(), std::size_t{4});  // experience.toml, the item schema, check.toml and marcus
    std::vector<Problem> problems;
    const Game game = build_game(exp, problems);
    expect_problems(problems, formatted(exp.problems), "syntax_errors");
    CHECK(game.schema.kinds.count("item") == 1);
    CHECK(game.schema.kinds.count("character") == 1);
}

// No experience.toml: the loader's one problem, and nothing about the keys it would have held.
void test_no_experience_file() {
    const Experience exp = load_experience("fixtures/no_experience");
    CHECK_EQ(exp.problems.size(), std::size_t{1});
    std::vector<Problem> problems;
    const Game game = build_game(exp, problems);
    expect_problems(problems, {"experience.toml:1:1: missing experience.toml"}, "no_experience_file");
    CHECK(game.name.empty());
    CHECK(ids_of(game) == (std::vector<std::string>{"fact.prince"}));
}

// Two files with the same ID: the first in path order is the entity and the later one is not read,
// so no entity is inserted twice and nothing in the later file is reported.
void test_duplicate_ids() {
    const Experience exp = load_experience("fixtures/duplicate_ids");
    CHECK_EQ(exp.problems.size(), std::size_t{2});  // kind 'character' and kind 'schema' each from two directories
    std::vector<Problem> problems;
    const Game game = build_game(exp, problems);
    expect_problems(problems, formatted(exp.problems), "duplicate_ids");

    CHECK(ids_of(game) == (std::vector<std::string>{"character.marcus", "scene.gate"}));
    if (!game.entities.empty()) {
        const std::map<std::string, Value> marcus = {{"name", Value{std::string("Marcus")}}, {"hunger", Value{std::int64_t{2}}}};
        CHECK(game.entities.front().values == marcus);
    }
    CHECK(game.schema.find("character", "hunger") != nullptr);
    CHECK(game.schema.find("character", "clan") == nullptr);

    Store store(game.schema);
    for (const Entity& e : game.entities) CHECK_EQ(store.insert(e), "");
}

// Values the loader reports as not flat, and dates, which it leaves out: no further problem in that
// file, including a declaration whose kind was a date. A file with a date reports nothing missing.
// A file with values that are not flat, and no date, reports missing only what those values cannot
// hold. A file the loader reported nothing in is still checked in full.
void test_not_flat_and_dates() {
    const Experience exp = load_experience("fixtures/not_flat");
    // 'attribute', 'tags', 'stats' and a date in marcus; 'attribute' and 'stats' in nadia; a date as
    // the kind of attribute's 'since'.
    CHECK_EQ(exp.problems.size(), std::size_t{7});
    for (const Problem& p : exp.problems) {
        CHECK(p.pos.file == "characters/marcus.toml" || p.pos.file == "characters/nadia.toml" ||
              p.pos.file == "rules/schema/attribute.toml");
    }
    std::vector<Problem> problems;
    build_game(exp, problems);
    std::vector<Problem> expected = exp.problems;
    expected.push_back(Problem{SourcePos{"characters/nadia.toml", 1, 1}, "missing value 'name'"});
    expected.push_back(Problem{SourcePos{"characters/sofia.toml", 1, 1}, "missing value 'attribute.charisma'"});
    expected.push_back(Problem{SourcePos{"characters/sofia.toml", 1, 1}, "missing value 'hunger'"});
    sort_problems(expected);
    expect_problems(problems, formatted(expected), "not_flat_and_dates");
}

// The loader's one-directory-per-kind problem is pinned to a file it read in full, so that file is
// checked like the others: a missing value, a missing action key and a missing declaration kind are
// all reported, in the first file of each later directory as in the rest.
void test_kind_clash_hides_nothing() {
    const Experience exp = load_experience("fixtures/kind_clash");
    std::vector<Problem> problems;
    const Game game = build_game(exp, problems);
    expect_problems(problems,
                    {"old/characters/sofia.toml:1:1: kind 'character' already comes from directory 'characters'; "
                     "each kind of entity must live in one directory",
                     "old/characters/sofia.toml:1:1: missing value 'hunger'",
                     "old/characters/zed.toml:1:1: missing value 'hunger'",
                     "scenes/actions/wait.toml:1:1: kind 'action' already comes from directory 'rules/actions'; "
                     "each kind of entity must live in one directory",
                     "scenes/actions/wait.toml:1:1: missing key 'script'",
                     "setting/schema/fact.toml:1:1: kind 'schema' already comes from directory 'rules/schema'; "
                     "each kind of entity must live in one directory",
                     "setting/schema/fact.toml:1:9: missing key 'kind'"},
                    "kind_clash_hides_nothing");
    CHECK(ids_of(game) == (std::vector<std::string>{"character.marcus", "character.sofia", "character.zed",
                                                     "scene.gate"}));
}

}  // namespace

int main() {
    test_syntax_errors();
    test_no_experience_file();
    test_duplicate_ids();
    test_not_flat_and_dates();
    test_kind_clash_hides_nothing();
    return test_result();
}
