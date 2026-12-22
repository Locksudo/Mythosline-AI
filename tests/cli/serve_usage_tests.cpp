// What a turn used, served (BRIEF-S7-10, test 4): turn_end's usage, one entry for each role and model that
// answered, in the order of their first calls, and empty for a turn the ceiling stopped; a budget whose
// `used` starts again with each session while `total` goes on; and turn_end's count of the flags that follow
// it. The canned replies name the models that a live run's would.
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "turns.hpp"

using namespace turns_test;
namespace fs = std::filesystem;

namespace {

const std::string kOpus = "claude-opus-5-6";
const std::string kSonnet = "claude-sonnet-5-6";
const std::string kHaiku = "claude-haiku-5-5";

// A turn that says `text`: the thinker's call, by Opus, and the narrator's, by Sonnet, 1,000 tokens in all.
void push_counted(ScriptedRoles& models, const std::string& text) {
    models.thinker.push(counted(narrate(text), kOpus, 800, 600, 100, 50));
    models.narrator.push(counted(say(text), kSonnet, 120, 0, 0, 30));
}

const std::string kCountedUsage =
    R"([{"role":"thinker","model":"claude-opus-5-6","calls":1,"fresh":100,"cached":600,"written":100,"output":50},)"
    R"({"role":"narrator","model":"claude-sonnet-5-6","calls":1,"fresh":120,"cached":0,"written":0,"output":30}])";

// The part of each turn_end line from "budget" to the end, but for its digest.
std::vector<std::string> ends(const Served& served) {
    std::vector<std::string> out;
    for (const std::string& line : served.lines) {
        if (line.rfind("{\"type\":\"turn_end\",", 0) != 0) continue;
        const std::size_t budget = line.find("\"budget\":");
        const std::size_t digest = line.find("\"digest\":\"");
        const std::size_t put_back = line.find("\"put_back\":");
        CHECK(budget < digest && digest < put_back && put_back != std::string::npos);
        if (!(budget < digest && digest < put_back && put_back != std::string::npos)) continue;
        CHECK_EQ(put_back - digest, std::string("\"digest\":\"0123456789abcdef\",").size());
        out.push_back(line.substr(budget, digest - budget) + line.substr(put_back));
    }
    return out;
}

// One session of fixtures/serve, a solo game with no sessions, whose fourth turn folds the oldest into the
// summary, calls the thinker twice and spends the budget, so that the fifth calls nobody.
void each_role() {
    const CheckedExperience c = check_experience("fixtures/serve");
    CHECK(c.runnable);
    ScriptedRoles models;
    push_counted(models, "One.");
    push_counted(models, "Two.");
    models.thinker.push(counted(narrate("Three."), kOpus, 1900, 0, 0, 50));  // past the context's budget
    models.narrator.push(counted(say("Three."), kSonnet, 40, 0, 0, 10));
    models.summary.push(counted(say("The night so far."), kHaiku, 1000, 0, 0, 100));
    models.thinker.push(counted(call("action.rouse", R"({"character":"character.vesna"})"), kOpus, 900, 0, 700, 40));
    models.thinker.push(counted(narrate("Four."), kOpus, 950, 700, 50, 60));
    models.narrator.push(counted(say("Four."), kSonnet, 41, 0, 0, 9));
    SessionOptions opts;
    opts.context_tokens = 1500;
    opts.session_tokens = 7100;
    Session session(c.game, models.roles(), Dice::seeded(1), opts);
    std::string input;
    for (int turn = 1; turn <= 5; ++turn) input += "{\"type\":\"turn\",\"text\":\"I wait.\"}\n";
    const Served served = run_session(c.game, session, false, input);
    CHECK_EQ(served.code, 0);
    CHECK_EQ(models.thinker.remaining() + models.narrator.remaining() + models.summary.remaining(), std::size_t{0});
    check_lines(ends(served), {
        R"("budget":{"used":1000,"ceiling":7100,"spent":false,"total":1000},"put_back":false,"usage":)" +
            kCountedUsage + R"(,"flags":0,"status":[]})",
        R"("budget":{"used":2000,"ceiling":7100,"spent":false,"total":2000},"put_back":false,"usage":)" +
            kCountedUsage + R"(,"flags":0,"status":[]})",
        R"("budget":{"used":4000,"ceiling":7100,"spent":false,"total":4000},"put_back":false,"usage":)"
        R"([{"role":"thinker","model":"claude-opus-5-6","calls":1,"fresh":1900,"cached":0,"written":0,"output":50},)"
        R"({"role":"narrator","model":"claude-sonnet-5-6","calls":1,"fresh":40,"cached":0,"written":0,"output":10}],)"
        R"("flags":0,"status":[]})",
        // Every call the turn made, the summary's first: 7,100 tokens in all, which reaches the ceiling.
        R"("budget":{"used":7100,"ceiling":7100,"spent":true,"total":7100},"put_back":false,"usage":)"
        R"([{"role":"summary","model":"claude-haiku-5-5","calls":1,"fresh":1000,"cached":0,"written":0,"output":100},)"
        R"({"role":"thinker","model":"claude-opus-5-6","calls":2,"fresh":400,"cached":700,"written":750,"output":100},)"
        R"({"role":"narrator","model":"claude-sonnet-5-6","calls":1,"fresh":41,"cached":0,"written":0,"output":9}],)"
        R"("flags":0,"status":[]})",
        // Stopped by the ceiling before any call.
        R"("budget":{"used":7100,"ceiling":7100,"spent":true,"total":7100},"put_back":false,"usage":[],)"
        R"("flags":0,"status":[]})",
    });
    const std::vector<json> notices = sent(served, "notice", "character.vesna");
    CHECK(notices.size() == 1 && notices[0].at("kind") == "budget_spent");
}

// The fields of a budget as ready and turn_end send it.
std::string budget(const json& message) {
    const json& b = message.at("budget");
    return b.at("used").dump() + " of " + b.at("total").dump();
}

// Two sessions of one save, on fixtures/sessions: `used` is the open session's and `total` the save's. A turn
// put back tells what its calls used, which counts, and every player is told the same.
void across_sessions() {
    const CheckedExperience c = check_experience("fixtures/sessions");
    CHECK(c.runnable);
    const fs::path dir = fresh_dir(CLI_TEST_TMP, "sessions");
    {
        ScriptedRoles models;
        push_counted(models, "The two of you wake.");
        push_counted(models, "Dawn comes.");
        const Served served = run_saved(c.game, models, dir, kClose);
        CHECK_EQ(served.code, 0);
        const std::vector<json> told = sent(served, "turn_end", kWren);
        CHECK_EQ(told.size(), std::size_t{2});
        CHECK_EQ(budget(sent(served, "ready", kWren).at(0)), std::string("0 of 0"));
        if (told.size() == 2) CHECK_EQ(budget(told[0]) + ", " + budget(told[1]), std::string("1000 of 1000, 2000 of 2000"));
    }
    ScriptedRoles models;
    models.thinker.push(counted(narrate("The two of you wake again."), kOpus, 800, 600, 100, 50));
    models.narrator.push_failure("timed out");
    push_counted(models, "The two of you wake again.");
    const Served served = run_saved(c.game, models, dir, kRetry);
    CHECK_EQ(served.code, 0);
    CHECK_EQ(budget(sent(served, "ready", kAsh).at(0)), std::string("0 of 2000"));
    for (const std::string& viewer : {kWren, kAsh}) {
        const std::vector<json> told = sent(served, "turn_end", viewer);
        CHECK_EQ(told.size(), std::size_t{2});
        if (told.size() != 2) continue;
        CHECK_EQ(budget(told[0]) + ", " + budget(told[1]), std::string("850 of 2850, 1850 of 3850"));
        CHECK(told[0].at("put_back") == true && told[1].at("put_back") == false);
        CHECK_EQ(told[0].at("usage"), json::array({json::parse(kCountedUsage)[0]}));
        CHECK_EQ(told[1].at("usage"), json::parse(kCountedUsage));
    }
}

// On fixtures/corrections's served.toml, turn 2's narration names Lucien, found only in a secret, and
// Lisbon, found nowhere: its turn_end says that two flags follow, and they are the next two messages.
void two_flags() {
    const std::string test_case = "fixtures/corrections/scenes/tests/served.toml";
    const Served served = run_scripted(
        "fixtures/corrections", test_case,
        turn_line(kWren, "I tell Marcus the Prince is expecting me.") +
            R"({"type":"correct","player":"character.wren","turn":1,"note":"He says nothing."})" "\n" +
            turn_line(kAsh, "I wait by the door."));
    CHECK_EQ(served.code, 0);
    std::vector<std::string> told;  // each turn_end's turn and flags, and each flag's kind, in order
    for (const json& m : served.messages) {
        if (m.at("type") == "turn_end") told.push_back(m.at("turn").dump() + ": " + m.at("flags").dump());
        if (m.at("type") == "flag") told.push_back(m.value("kind", ""));
    }
    check_lines(told, {"1: 0", "1: 0", "1: 0", "1: 0", "2: 2", "2: 2", "possible_leak", "unrecorded"});
    CHECK(served.messages.size() > 2 && served.messages[served.messages.size() - 3].at("type") == "turn_end");
}

}  // namespace

int main() {
    each_role();
    across_sessions();
    two_flags();
    std::error_code ignored;
    fs::remove_all(CLI_TEST_TMP, ignored);
    return test_result();
}
