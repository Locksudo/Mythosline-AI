// engine.create refused (BRIEF-S6-03, D-075), on the fixture `made`: each error of the brief's table
// fails the run with its exact text behind the script's "path:line: ", among them the size limits
// and a name already used by a file or by an entity made earlier in the same run. After each failed
// run the store is as it was before the run, the entity that run made first included, and the
// rolls the run made before the failure are still in the outcome. A call outside a run is refused
// too.
#include <cstddef>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "made.hpp"

using namespace script_test;

namespace {

// The fixture's Game, read once.
const Game& game() {
    static const Game made = made_game();
    return made;
}

const std::string kPath = "rules/actions/refused.lua";
const std::string kAt = kPath + ":4: ";

// A run that rolls, makes person.earlier, and then makes `call` (on line 4), which must fail with
// `error` behind kAt.
void check_refused(const std::string& call, const std::string& error) {
    Store store = made_store(game());
    const std::string before = store.digest();
    ScriptHost host;
    load_ok(host, kPath, "function run()\n"
                         "  engine.roll(2, 10, \"before\")\n"
                         "  engine.create(\"person\", \"earlier\", { epithet = \"someone made earlier\" })\n" +
                             call + "\n"
                                    "end\n");
    Dice dice = Dice::from_list({3, 7});
    const ActionOutcome out = host.run(kPath, {}, store, dice);
    CHECK(!out.ok);
    CHECK_EQ(out.error, kAt + error);
    if (out.error != kAt + error) std::cerr << "    for: " << call << "\n";
    CHECK(out.ops.empty());
    CHECK_EQ(out.result_json, "");
    CHECK(out.rolls == (std::vector<RollRecord>{{2, 10, "before", {3, 7}}}));
    CHECK_EQ(store.digest(), before);
    CHECK(store.find("person.earlier") == nullptr);
    CHECK(!store.in_transaction());
}

const std::string kWords = R"(words = "I swear it", owed_to = "character.marcus")";

void test_lua_arguments() {
    check_refused(R"(  engine.create(nil, "oath", {}))", "bad argument #1 to 'create' (string expected, got nil)");
    check_refused(R"(  engine.create({}, "oath", {}))", "bad argument #1 to 'create' (string expected, got table)");
    check_refused(R"(  engine.create("promise", true, {}))", "bad argument #2 to 'create' (string expected, got boolean)");
    check_refused(R"(  engine.create("promise"))", "bad argument #2 to 'create' (string expected, got no value)");
    check_refused(R"(  engine.create("promise", "oath"))", "bad argument #3 to 'create' (table expected, got no value)");
    check_refused(R"(  engine.create("promise", "oath", "I swear it"))",
                  "bad argument #3 to 'create' (table expected, got string)");
    check_refused(R"(  engine.create("promise", "oath", nil))", "bad argument #3 to 'create' (table expected, got nil)");
    // Lua's own checks come first, before the kind is looked at.
    check_refused(R"(  engine.create("boon", "oath", 7))", "bad argument #3 to 'create' (table expected, got number)");
    // As luaL_checklstring does for engine.set and every other engine function, a number given
    // for a string is taken as its text.
    check_refused(R"(  engine.create(5, "oath", {}))", "5.oath: no schema declares kind '5'");
}

void test_kind() {
    // The kind is checked before the values are read: their bad key and bad value are not reported.
    check_refused(R"(  engine.create("boon", "oath", { "a debt", words = 5 }))",
                  "boon.oath: no schema declares kind 'boon'");
    check_refused(R"(  engine.create("", "oath", {}))", ".oath: no schema declares kind ''");
    // ... and before the name.
    check_refused(R"(  engine.create("boon", "Bad Name", {}))", "boon.Bad Name: no schema declares kind 'boon'");
}

void test_keys() {
    check_refused(R"(  engine.create("promise", "oath", { "I swear it" }))",
                  "promise.oath: the values table's keys must be value names; got number");
    check_refused(R"(  engine.create("promise", "oath", { [{}] = "I swear it" }))",
                  "promise.oath: the values table's keys must be value names; got table");
    // A key that is not a string comes before any value, and between such keys the type that comes
    // first in byte order is named.
    check_refused(R"(  engine.create("promise", "oath", { words = 5, [true] = 1 }))",
                  "promise.oath: the values table's keys must be value names; got boolean");
    check_refused(R"(  engine.create("promise", "oath", { [2.5] = 1, [true] = 1, [{}] = 1 }))",
                  "promise.oath: the values table's keys must be value names; got boolean");
}

void test_values() {
    // Each converted as engine.set converts its third argument, with the value's name in front.
    check_refused(R"(  engine.create("promise", "oath", { words = 5 }))", "promise.oath: words: expected a text, got number");
    check_refused(R"(  engine.create("promise", "oath", { owed_to = 5 }))",
                  "promise.oath: owed_to: expected a reference, got number");
    check_refused(R"(  engine.create("promise", "oath", { witnesses = "character.wren" }))",
                  "promise.oath: witnesses: expected a list, got string");
    check_refused(R"(  engine.create("promise", "oath", { witnesses = { "character.wren", 3 } }))",
                  "promise.oath: witnesses: element 2: expected a reference, got number");
    check_refused(R"(  engine.create("promise", "oath", { witnesses = { first = "character.wren" } }))",
                  "promise.oath: witnesses: expected a list, got a table whose keys are not 1 to n");
    check_refused(R"(  engine.create("promise", "oath", { faded = "no" }))",
                  "promise.oath: faded: expected a boolean, got string");
    check_refused(R"(  engine.create("person", "oath", { epithet = "a stranger", attitude = 1.5 }))",
                  "person.oath: attitude: expected an integer");
    check_refused(R"(  engine.create("person", "oath", { epithet = "a stranger", attitude = "1" }))",
                  "person.oath: attitude: expected an integer, got string");
    // A value the kind does not declare, without the value's name in front.
    check_refused(R"(  engine.create("promise", "oath", { oath = "I swear it" }))",
                  "promise.oath: 'oath' is not a value of kind 'promise'");
    // The first in byte order of the keys is given.
    check_refused(R"(  engine.create("promise", "oath", { words = 5, faded = "no" }))",
                  "promise.oath: faded: expected a boolean, got string");
    check_refused(R"(  engine.create("promise", "oath", { zeal = 1, faded = "no" }))",
                  "promise.oath: faded: expected a boolean, got string");
    check_refused(R"(  engine.create("promise", "oath", { words = 5, apple = 1 }))",
                  "promise.oath: 'apple' is not a value of kind 'promise'");
    check_refused(R"(  engine.create("promise", "oath", { words = 5, Words = "I swear it" }))",
                  "promise.oath: 'Words' is not a value of kind 'promise'");
    // A value that does not convert comes before the store's checks, the name's included.
    check_refused(R"(  engine.create("promise", "Bad Name", { words = 5 }))",
                  "promise.Bad Name: words: expected a text, got number");
}

void test_store_refusals() {
    // The name.
    check_refused(R"(  engine.create("promise", "Ferry Debt", { )" + kWords + " })",
                  "promise.Ferry Debt: names must use lower-case letters, digits and underscores, starting with a "
                  "letter: 'Ferry Debt'");
    check_refused(R"(  engine.create("promise", "", { )" + kWords + " })",
                  "promise.: names must use lower-case letters, digits and underscores, starting with a letter: ''");
    // A name already taken: by a file of the experience, and by an entity made earlier in the run.
    check_refused(R"(  engine.create("character", "wren", {}))", "character.wren: 'character.wren' is already taken");
    check_refused(R"(  engine.create("person", "earlier", { epithet = "made again" }))",
                  "person.earlier: 'person.earlier' is already taken");
    // A value with no default, not given. The table's metatable is not consulted.
    check_refused(R"(  engine.create("promise", "oath", { words = "I swear it" }))", "promise.oath: missing value 'owed_to'");
    check_refused(R"(  engine.create("person", "oath", {}))", "person.oath: missing value 'epithet'");
    check_refused(
        R"(  engine.create("promise", "oath", setmetatable({ owed_to = "character.marcus" }, { __index = { words = "w" } })))",
        "promise.oath: missing value 'words'");
    // References to nothing, the new entity itself included.
    check_refused(R"(  engine.create("promise", "oath", { words = "I swear it", owed_to = "character.nobody" }))",
                  "promise.oath: owed_to: unknown reference 'character.nobody'");
    check_refused(R"(  engine.create("promise", "oath", { words = "I swear it", owed_to = "promise.oath" }))",
                  "promise.oath: owed_to: unknown reference 'promise.oath'");
    check_refused(
        R"(  engine.create("promise", "oath", { )" + kWords + R"(, witnesses = { "character.wren", "person.nobody" } }))",
        "promise.oath: witnesses: element 2: unknown reference 'person.nobody'");
    // A range.
    check_refused(R"(  engine.create("person", "oath", { epithet = "a stranger", attitude = 4 }))",
                  "person.oath: attitude: 4 is above the maximum 3");
}

void test_size_limits() {
    check_refused(R"(  engine.create("promise", "oath", { words = string.rep("a", 121), owed_to = "character.marcus" }))",
                  "promise.oath: words: the text is 121 characters long, above the maximum 120");
    // Characters, not bytes: 121 two-byte characters.
    check_refused(R"(  engine.create("promise", "oath", { words = string.rep("\u{E9}", 121), owed_to = "character.marcus" }))",
                  "promise.oath: words: the text is 121 characters long, above the maximum 120");
    check_refused(R"(  engine.create("promise", "oath", { )" + kWords +
                      R"(, witnesses = { "character.wren", "character.ash", "character.marcus" } }))",
                  "promise.oath: witnesses: the list has 3 items, above the maximum 2");
    check_refused(R"(  engine.create("person", "oath", { epithet = "a stranger", notes = string.rep("n", 81) }))",
                  "person.oath: notes: the text is 81 characters long, above the maximum 80");
    // A made entity's limits hold for the rest of the run too.
    check_refused(R"(  local p = engine.create("promise", "oath", { )" + kWords +
                      R"(, witnesses = { "character.wren", "character.ash" } }) engine.add(p, "witnesses", "character.marcus"))",
                  "promise.oath.witnesses: the list would have 3 items, above the maximum 2");
    check_refused(R"(  local p = engine.create("promise", "oath", { )" + kWords +
                      R"( }) engine.set(p, "words", string.rep("a", 121)))",
                  "promise.oath.words: the text is 121 characters long, above the maximum 120");
}

// A call made at a script's top level, when no action runs, is a problem at load, as for the other
// engine functions. Its arguments are checked first.
void test_outside_a_run() {
    for (const auto& [source, message] : std::vector<std::pair<std::string, std::string>>{
             {"\nengine.create(\"person\", \"early\", { epithet = \"x\" })\nfunction run() end\n",
              "engine.create can only be called while an action runs"},
             {"\nengine.create(\"person\", \"early\")\nfunction run() end\n",
              "bad argument #3 to 'create' (table expected, got no value)"},
         }) {
        ScriptHost host;
        const std::vector<Problem> problems = host.load("rules/top.lua", source);
        CHECK_EQ(problems.size(), std::size_t{1});
        if (problems.size() != 1) continue;
        CHECK_EQ(problems[0].pos.file, "rules/top.lua");
        CHECK_EQ(problems[0].pos.line, 2);
        CHECK_EQ(problems[0].message, message);
    }
}

// The run's own error after a successful create, and a DiceError after one: each rolls the made
// entity back too.
void test_other_failures_roll_back() {
    Store store = made_store(game());
    const std::string before = store.digest();
    const std::string path = "rules/actions/after.lua";
    ScriptHost host;
    load_ok(host, path, R"(function run(fail)
  engine.create("person", "doomed", { epithet = "not for long" })
  engine.roll(3, 10, "after")
  if fail then error("planned failure") end
  return "made"
end
)");
    Dice dice = Dice::from_list({1, 2, 3});
    ActionOutcome out = host.run(path, {{"fail", B(true)}}, store, dice);
    CHECK(!out.ok);
    CHECK_EQ(out.error, path + ":4: planned failure");
    CHECK(out.ops.empty());
    CHECK(out.rolls == (std::vector<RollRecord>{{3, 10, "after", {1, 2, 3}}}));
    CHECK_EQ(store.digest(), before);
    CHECK(store.find("person.doomed") == nullptr);

    Dice short_list = Dice::from_list({4, 5});
    bool threw = false;
    try {
        host.run(path, {{"fail", B(false)}}, store, short_list);
    } catch (const DiceError& e) {
        threw = true;
        CHECK_EQ(std::string(e.what()), "the dice list ran out: 3 dice wanted, 2 left");
    }
    CHECK(threw);
    CHECK_EQ(store.digest(), before);
    CHECK(store.find("person.doomed") == nullptr);
    CHECK(!store.in_transaction());
}

}  // namespace

int main() {
    test_lua_arguments();
    test_kind();
    test_keys();
    test_values();
    test_store_refusals();
    test_size_limits();
    test_outside_a_run();
    test_other_failures_roll_back();
    return test_result();
}
