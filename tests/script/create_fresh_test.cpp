// engine.create and the fresh state of every run (BRIEF-S6-03, D-028, D-075), on the fixture
// `made`: a run that makes an entity leaves nothing behind in Lua for the next run; a failed run's
// entity is gone, so a later run may make it again; and two runs that make entities of the same
// name, the second refused, give the same outcomes on a second identical store, in the same host
// and in a new one.
#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include "made.hpp"

using namespace script_test;

namespace {

ActionOutcome run_plain(ScriptHost& host, const std::string& path, Store& store,
                        const std::map<std::string, Value>& args = {}) {
    Dice none = Dice::from_list({});
    return host.run(path, args, store, none);
}

// 1. A global and a top-level local that a run sets to the entity it made are gone in the next
// run, which makes an entity of its own.
void test_nothing_left_in_lua() {
    const Game game = made_game();
    Store store = made_store(game);
    const std::string path = "rules/actions/remember.lua";
    ScriptHost host;
    load_ok(host, path, R"(local made_here = nil
function run(name)
  local fresh = made == nil and made_here == nil
  made = engine.create("person", name, { epithet = "met tonight" })
  made_here = made
  return { fresh = fresh, made = made }
end
)");
    for (const std::string name : {"first", "second", "third"}) {
        const ActionOutcome out = run_plain(host, path, store, {{"name", T(name)}});
        CHECK(out.ok);
        CHECK_EQ(out.error, "");
        CHECK_EQ(out.result_json, R"({"fresh":true,"made":"person.)" + name + R"("})");
        CHECK_EQ(out.ops.size(), std::size_t{1});
        CHECK(store.find("person." + name) != nullptr);
    }
}

// 2. A run that makes an entity and then fails leaves no entity, so the next run makes it again.
void test_failed_run_frees_the_name() {
    const Game game = made_game();
    Store store = made_store(game);
    const std::string before = store.digest();
    const std::string path = "rules/actions/retry.lua";
    ScriptHost host;
    load_ok(host, path, R"(function run(fail)
  local fresh = tried == nil
  tried = true
  local id = engine.create("person", "stranger", { epithet = "a stranger at the gate" })
  if fail then error("planned failure") end
  return { fresh = fresh, id = id }
end
)");
    ActionOutcome out = run_plain(host, path, store, {{"fail", B(true)}});
    CHECK(!out.ok);
    CHECK_EQ(out.error, path + ":5: planned failure");
    CHECK_EQ(store.digest(), before);
    CHECK(store.find("person.stranger") == nullptr);

    out = run_plain(host, path, store, {{"fail", B(false)}});
    CHECK(out.ok);
    CHECK_EQ(out.error, "");
    CHECK_EQ(out.result_json, R"({"fresh":true,"id":"person.stranger"})");
    CHECK(store.find("person.stranger") != nullptr);
}

// The script of test 3: it rolls, keeps a global, makes person.<name> and returns what it saw.
const char* const kTwin = R"(function run(name)
  local fresh = count == nil
  count = (count or 0) + 1
  local dice = engine.roll(2, 10, "twin")
  local id = engine.create("person", name, { epithet = "one of two", attitude = dice[1] % 4 })
  return { fresh = fresh, id = id, dice = dice }
end
)";

struct Twins {
    ActionOutcome first;
    ActionOutcome second;
    std::string digest;
};

// Runs kTwin twice with the same name on `store`, from one seed.
Twins run_twins(ScriptHost& host, Store& store) {
    Dice dice = Dice::seeded(20261215);
    Twins t;
    t.first = host.run("rules/actions/twin.lua", {{"name", T("twin")}}, store, dice);
    t.second = host.run("rules/actions/twin.lua", {{"name", T("twin")}}, store, dice);
    t.digest = store.digest();
    return t;
}

void check_same(const ActionOutcome& a, const ActionOutcome& b) {
    CHECK_EQ(a.ok, b.ok);
    CHECK_EQ(a.error, b.error);
    CHECK_EQ(a.result_json, b.result_json);
    CHECK(a.ops == b.ops);
    CHECK(a.rolls == b.rolls);
}

// 3. Two runs that make person.twin: the first makes it, the second is refused. On a second store,
// identical to the first, the same two runs give the same outcomes and the same state, whether in
// the host that ran them first or in a new one.
void test_same_outcome_on_an_identical_store() {
    const Game game = made_game();
    Store store = made_store(game);
    const std::string start = store.digest();
    ScriptHost host;
    load_ok(host, "rules/actions/twin.lua", kTwin);
    const Twins first = run_twins(host, store);

    CHECK(first.first.ok);
    CHECK_EQ(first.first.error, "");
    CHECK_EQ(first.first.ops.size(), std::size_t{1});
    CHECK_EQ(first.first.rolls.size(), std::size_t{1});
    CHECK(!first.second.ok);
    CHECK_EQ(first.second.error, "rules/actions/twin.lua:5: person.twin: 'person.twin' is already taken");
    CHECK(first.second.ops.empty());
    CHECK_EQ(first.second.rolls.size(), std::size_t{1});
    CHECK(first.digest != start);
    CHECK(store.find("person.twin") != nullptr);
    CHECK(first.first.result_json.find(R"("fresh":true)") != std::string::npos);

    Store same = made_store(game);
    CHECK_EQ(same.digest(), start);
    const Twins again = run_twins(host, same);
    check_same(again.first, first.first);
    check_same(again.second, first.second);
    CHECK_EQ(again.digest, first.digest);

    Store third = made_store(game);
    ScriptHost fresh;
    load_ok(fresh, "rules/actions/twin.lua", kTwin);
    const Twins anew = run_twins(fresh, third);
    check_same(anew.first, first.first);
    check_same(anew.second, first.second);
    CHECK_EQ(anew.digest, first.digest);

    // After the refusal, a run with another name in the same host starts afresh as well.
    Dice dice = Dice::seeded(1);
    const ActionOutcome other = host.run("rules/actions/twin.lua", {{"name", T("other")}}, store, dice);
    CHECK(other.ok);
    CHECK(other.result_json.find(R"("fresh":true)") != std::string::npos);
    CHECK(other.result_json.find(R"("id":"person.other")") != std::string::npos);
}

}  // namespace

int main() {
    test_nothing_left_in_lua();
    test_failed_run_frees_the_name();
    test_same_outcome_on_an_identical_store();
    return test_result();
}
