// What ready says of a save when it is continued (BRIEF-S7-10, test 2), on fixtures/sessions, a table of two
// whose sessions open and close with a turn: whether an opening follows, and which turn waits to be played
// again. A player's turn that waits is shown with its player and line, a closing by its kind, and either is
// played by a retry; an opening that was put back is not shown as waiting, since it is played at once.
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "turns.hpp"

using namespace turns_test;
namespace fs = std::filesystem;

namespace {

const std::string kLine = "I wait by the door.";

const CheckedExperience& experience() {
    static const CheckedExperience c = check_experience("fixtures/sessions");
    CHECK(c.runnable);
    return c;
}

fs::path fresh(const std::string& name) {
    return fresh_dir(CLI_TEST_TMP, name);
}

// A run on the save `dir`, all of whose canned replies are used, and which ends with exit code 0.
Served run_on(const fs::path& dir, ScriptedRoles& models, const std::string& input) {
    Served served = run_saved(experience().game, models, dir, input);
    CHECK_EQ(served.code, 0);
    CHECK_EQ(models.thinker.remaining() + models.narrator.remaining(), std::size_t{0});
    CHECK(served.messages.size() >= 4);
    if (served.messages.size() < 4) served.messages.resize(4), served.lines.resize(4);
    return served;
}

// ready's fields from "turn" on, as each player's copy has them, up to its status lines.
void check_ready(const Served& served, const std::string& fields) {
    for (const std::size_t copy : {std::size_t{0}, std::size_t{1}}) {
        const std::string& line = served.lines[copy];
        const std::size_t at = line.find(",\"turn\":");
        const std::size_t end = line.find(",\"status\":[");
        CHECK(line.rfind("{\"type\":\"ready\",", 0) == 0 && at != std::string::npos && end != std::string::npos);
        if (at == std::string::npos || end == std::string::npos) continue;
        CHECK_EQ(line.substr(at + 1, end - at - 1), fields);
    }
}

// The type of the message after ready and state, for each player; "" when there is none.
std::string next_type(const Served& served) {
    return served.messages.size() > 4 ? served.messages[4].value("type", "") : std::string();
}

// A save whose session is open, with one turn, the opening, and no turn waiting.
fs::path opened(const std::string& name) {
    const fs::path dir = fresh(name);
    ScriptedRoles models;
    push_told(models, "The two of you wake.");
    const Served served = run_on(dir, models, "");
    check_ready(served, R"("turn":0,"opening":true,"waiting":null)");  // a new save, whose opening follows
    CHECK_EQ(next_type(served), std::string("opening"));
    return dir;
}

void a_players_turn() {
    const fs::path dir = opened("turn");
    {
        ScriptedRoles models;
        models.thinker.push_failure("timed out");
        const Served served = run_on(dir, models, turn_line(kAsh, kLine));
        check_ready(served, R"("turn":1,"opening":false,"waiting":null)");  // nothing waits, and nothing follows
        CHECK_EQ(next_type(served), std::string("turn_start"));             // Ash's line, and not an opening
    }
    // The turn waits, with its number given up. A retry answered by turn_start, with its player and line.
    {
        ScriptedRoles models;
        models.thinker.push_failure("timed out");
        const Served served = run_on(dir, models, kRetry);
        check_ready(served, R"("turn":1,"opening":false,"waiting":{"kind":"turn","player":"character.ash",)"
                            R"("text":"I wait by the door."})");
        CHECK(served.lines.size() > 4 &&
              served.lines[4] == R"({"type":"turn_start","viewer":"character.wren","turn":2,"player":)"
                                 R"("character.ash","text":"I wait by the door."})");
    }
    // It was put back again, so it waits still; and a retry that plays it leaves none.
    {
        ScriptedRoles models;
        push_told(models, "Rain falls.");
        const Served served = run_on(dir, models, kRetry);
        const std::vector<json> ends = sent(served, "turn_end", kWren);
        CHECK(ends.size() == 1 && ends[0].at("turn") == 2 && ends[0].at("put_back") == false);
    }
    ScriptedRoles models;
    const Served served = run_on(dir, models, kRetry);
    check_ready(served, R"("turn":2,"opening":false,"waiting":null)");
    check_lines(errors(served), {"bad_message no turn is waiting to be played again"});
}

void a_closing() {
    const fs::path dir = opened("closing");
    {
        ScriptedRoles models;
        models.thinker.push_failure("timed out");
        run_on(dir, models, kClose);
    }
    {
        ScriptedRoles models;
        push_told(models, "Dawn comes.");
        const Served served = run_on(dir, models, kRetry + turn_line(kWren, "Never read."));
        check_ready(served, R"("turn":1,"opening":false,"waiting":{"kind":"closing"})");
        CHECK_EQ(next_type(served), std::string("closing"));
        // The retry's closing ended the session, and the run with it.
        CHECK(served.messages.back().at("type") == "turn_end" && served.messages.back().at("turn") == 2);
    }
    ScriptedRoles models;
    push_told(models, "Night falls again.");
    check_ready(run_on(dir, models, ""), R"("turn":2,"opening":true,"waiting":null)");
}

// An opening that was put back: the next run plays it with no retry, and ready does not show it waiting.
void an_opening() {
    const fs::path dir = fresh("opening");
    for (int run = 0; run < 2; ++run) {
        ScriptedRoles models;
        models.thinker.push_failure("timed out");
        const Served served = run_on(dir, models, "");
        check_ready(served, R"("turn":0,"opening":true,"waiting":null)");
        CHECK_EQ(next_type(served), std::string("opening"));
        CHECK(sent(served, "turn_end", kWren).size() == 1 && sent(served, "turn_end", kWren)[0].at("put_back") == true);
    }
    ScriptedRoles models;
    models.thinker.push_failure("timed out");
    push_told(models, "The two of you wake.");
    const Served served = run_on(dir, models, kRetry);
    check_ready(served, R"("turn":0,"opening":true,"waiting":null)");
    CHECK_EQ(sent(served, "opening", kAsh).size(), std::size_t{2});  // the run's own, then the retry's
    CHECK(sent(served, "turn_end", kAsh).back().at("put_back") == false);
}

}  // namespace

int main() {
    a_players_turn();
    a_closing();
    an_opening();
    std::error_code ignored;
    fs::remove_all(CLI_TEST_TMP, ignored);
    return test_result();
}
