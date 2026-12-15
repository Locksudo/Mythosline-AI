// engine.create in an action's script (BRIEF-S6-03, D-075), on the fixture `made`: a run that makes
// entities returns their IDs and succeeds; its operations hold each Create exactly as
// Store::make_create builds it, defaults filled in, in the order the run made them, before the
// changes the rest of the run makes to them; and the store holds them after the run. Any kind the
// schema declares may be made from a script: `person` (creatable) and `promise` (not creatable)
// alike, the latter by the fixture's own rules/actions/swear.lua.
#include <algorithm>
#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "made.hpp"

using namespace script_test;

namespace {

Op set_op(std::string entity, std::string value, Value arg, OpType type = OpType::Set) {
    Op op;
    op.type = type;
    op.entity = std::move(entity);
    op.value = std::move(value);
    op.arg = std::move(arg);
    return op;
}

// The Create that make_create builds from `given` on `store`, which must accept it.
Op made_op(const Store& store, const std::string& kind, const std::string& name,
           const std::map<std::string, Value>& given) {
    Op op;
    CHECK_EQ(store.make_create(kind, name, given, op), "");
    return op;
}

// 1. One run makes a person and a promise owed to that person, with a value of every kind among
// them (text, reference, list, integer and boolean), reads the promise back, and changes both. The
// operations are the two Creates, then the four changes, in the order the run made them.
void test_made_then_used() {
    const Game game = made_game();
    Store store = made_store(game);
    const Store before = made_store(game);
    const std::string path = "rules/actions/oath.lua";
    ScriptHost host;
    load_ok(host, path, R"(function run(by, words)
  local ferryman = engine.create("person", "ferryman", { epithet = "the ferryman at the old dock", attitude = 2 })
  local promise = engine.create("promise", "ferry_debt", { words = words, owed_to = ferryman, witnesses = { by } })
  local seen = {
    faded = engine.get(promise, "faded"),
    owed_to = engine.get(promise, "owed_to"),
    witnesses = engine.get(promise, "witnesses"),
    pronoun = engine.get(ferryman, "pronoun"),
  }
  engine.set(promise, "faded", true)
  engine.add(promise, "witnesses", "character.ash")
  engine.adjust(ferryman, "attitude", -1)
  engine.set(ferryman, "notes", "owed a ledger")
  return { ferryman = ferryman, promise = promise, seen = seen, kind = type(promise) }
end
)");
    const std::string words = "I will bring you the ferryman's ledger by the next new moon.";
    Dice none = Dice::from_list({});
    const ActionOutcome out =
        host.run(path, {{"by", R("character.wren")}, {"words", T(words)}}, store, none);
    CHECK(out.ok);
    CHECK_EQ(out.error, "");
    CHECK_EQ(out.result_json,
             R"({"ferryman":"person.ferryman","kind":"string","promise":"promise.ferry_debt",)"
             R"("seen":{"faded":false,"owed_to":"person.ferryman","pronoun":"","witnesses":["character.wren"]}})");
    CHECK(out.rolls.empty());
    CHECK(!store.in_transaction());

    // Each Create is exactly what make_create builds, every value not given filled from its default.
    Store replay = made_store(game);
    const Op person = made_op(replay, "person", "ferryman",
                              {{"epithet", T("the ferryman at the old dock")}, {"attitude", I(2)}});
    CHECK_EQ(replay.apply(person), "");
    const Op promise = made_op(replay, "promise", "ferry_debt",
                               {{"words", T(words)},
                                {"owed_to", R("person.ferryman")},
                                {"witnesses", L({R("character.wren")})}});
    CHECK(person.type == OpType::Create);
    CHECK_EQ(person.entity, "person.ferryman");
    CHECK_EQ(person.kind, "person");
    CHECK_EQ(person.value, "");
    CHECK(person.values == (std::map<std::string, Value>{{"attitude", I(2)},
                                                         {"epithet", T("the ferryman at the old dock")},
                                                         {"notes", T("")},
                                                         {"pronoun", T("")},
                                                         {"voice", T("")}}));
    CHECK(promise.values == (std::map<std::string, Value>{{"faded", B(false)},
                                                          {"owed_to", R("person.ferryman")},
                                                          {"witnesses", L({R("character.wren")})},
                                                          {"words", T(words)}}));
    const std::vector<Op> expected{
        person,
        promise,
        set_op("promise.ferry_debt", "faded", B(true)),
        set_op("promise.ferry_debt", "witnesses", R("character.ash"), OpType::Add),
        set_op("person.ferryman", "attitude", I(-1), OpType::Adjust),
        set_op("person.ferryman", "notes", T("owed a ledger")),
    };
    CHECK_EQ(out.ops.size(), expected.size());
    CHECK(out.ops == expected);

    // The store holds both, as the run left them; nothing else changed.
    const Entity* made = store.find("promise.ferry_debt");
    CHECK(made != nullptr);
    if (made != nullptr) {
        CHECK_EQ(made->kind, "promise");
        CHECK(made->values == (std::map<std::string, Value>{
                                  {"faded", B(true)},
                                  {"owed_to", R("person.ferryman")},
                                  {"witnesses", L({R("character.wren"), R("character.ash")})},
                                  {"words", T(words)}}));
    }
    const Entity* ferryman = store.find("person.ferryman");
    CHECK(ferryman != nullptr);
    if (ferryman != nullptr) {
        CHECK_EQ(ferryman->kind, "person");
        CHECK(ferryman->values.at("attitude") == I(1));
        CHECK(ferryman->values.at("notes") == T("owed a ledger"));
    }
    std::vector<std::string> ids = before.ids();
    ids.push_back("person.ferryman");
    ids.push_back("promise.ferry_debt");
    std::sort(ids.begin(), ids.end());
    CHECK(store.ids() == ids);
    for (const std::string& id : before.ids()) {
        const Entity* now = store.find(id);
        CHECK(now != nullptr && *now == *before.find(id));
    }

    // Replaying the run's operations on a store as it started gives the same state.
    Store again = made_store(game);
    for (const Op& op : out.ops) CHECK_EQ(again.apply(op), "");
    CHECK_EQ(again.digest(), store.digest());
}

// 2. A script that makes a `person`, a kind the Storyteller may make too, giving only the value with
// no default; and the fixture's own swear.lua, which makes a `promise`, a kind only a script may make.
void test_both_kinds() {
    const Game game = made_game();
    CHECK(game.schema.kinds.at("person").creatable);
    CHECK(!game.schema.kinds.at("promise").creatable);
    Store store = made_store(game);
    ScriptHost host;
    load_ok(host, "rules/actions/meet.lua", R"(function run(name, epithet)
  return engine.create("person", name, { epithet = epithet })
end
)");
    load_swear(host, game);
    Dice none = Dice::from_list({});

    ActionOutcome out = host.run("rules/actions/meet.lua", {{"name", T("lark")}, {"epithet", T("a girl who sells matches")}},
                                 store, none);
    CHECK(out.ok);
    CHECK_EQ(out.error, "");
    CHECK_EQ(out.result_json, R"("person.lark")");
    CHECK_EQ(out.ops.size(), std::size_t{1});
    if (out.ops.size() == 1) {
        CHECK(out.ops[0].type == OpType::Create);
        CHECK_EQ(out.ops[0].entity, "person.lark");
        CHECK_EQ(out.ops[0].kind, "person");
        CHECK(out.ops[0].values == (std::map<std::string, Value>{{"attitude", I(0)},
                                                                 {"epithet", T("a girl who sells matches")},
                                                                 {"notes", T("")},
                                                                 {"pronoun", T("")},
                                                                 {"voice", T("")}}));
    }
    CHECK(store.find("person.lark") != nullptr);

    // swear.lua, as the fixture holds it: the one who swears is the first witness. The words are
    // exactly 120 characters, the most `words` allows, and 240 bytes: the limit counts characters.
    std::string words;
    for (int i = 0; i < 120; ++i) words += "\xC3\xA9";  // é
    out = host.run("rules/actions/swear.lua",
                   {{"by", R("character.ash")}, {"to", R("person.lark")}, {"name", T("safe_passage")}, {"words", T(words)}},
                   store, none);
    CHECK(out.ok);
    CHECK_EQ(out.error, "");
    CHECK_EQ(out.result_json, R"({"promise":"promise.safe_passage"})");
    CHECK_EQ(out.ops.size(), std::size_t{1});
    if (out.ops.size() == 1) {
        CHECK(out.ops[0].type == OpType::Create);
        CHECK_EQ(out.ops[0].entity, "promise.safe_passage");
        CHECK_EQ(out.ops[0].kind, "promise");
        CHECK(out.ops[0].values == (std::map<std::string, Value>{{"faded", B(false)},
                                                                 {"owed_to", R("person.lark")},
                                                                 {"witnesses", L({R("character.ash")})},
                                                                 {"words", T(words)}}));
    }
    const Entity* made = store.find("promise.safe_passage");
    CHECK(made != nullptr);
    if (made != nullptr) CHECK_EQ(made->kind, "promise");
}

// 3. Every value given, the defaulted ones included: nothing is filled in, and an empty list and a
// false given are kept as given.
void test_every_value_given() {
    const Game game = made_game();
    Store store = made_store(game);
    const ActionOutcome out = run_once(R"(function run()
  return engine.create("promise", "quiet_word", {
    words = "Not a word of this to the Prince.",
    owed_to = "character.marcus",
    witnesses = {},
    faded = true,
  })
end
)",
                                       store);
    CHECK(out.ok);
    CHECK_EQ(out.error, "");
    CHECK_EQ(out.result_json, R"("promise.quiet_word")");
    CHECK_EQ(out.ops.size(), std::size_t{1});
    if (out.ops.size() == 1) {
        CHECK(out.ops[0].values == (std::map<std::string, Value>{{"faded", B(true)},
                                                                 {"owed_to", R("character.marcus")},
                                                                 {"witnesses", L({})},
                                                                 {"words", T("Not a word of this to the Prince.")}}));
    }
}

}  // namespace

int main() {
    test_made_then_used();
    test_both_kinds();
    test_every_value_given();
    return test_result();
}
