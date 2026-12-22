// A chronicle that was carried over (BRIEF-S7-12, test 4). First The Salt Road, the save of format 3 in
// tests/carry/saves: its calls to the model are one object for each role, with no model and no kinds of
// token (choice 3); its rolls, saved before a roll said which action it was for, are in neither view; and
// the calls and rolls of a turn played since stand beside them. Then a save of format 4 whose experience has
// lost an action, which only the Storyteller is told of (choice 7).
#include <filesystem>
#include <string>
#include <vector>

#include "chronicle.hpp"
#include "command.hpp"

namespace {

using namespace chronicle_test;
using turns_test::json;
using turns_test::messages_in;
using turns_test::mythosline;
using turns_test::Ran;

const fs::path kRoadNow = fs::path("..") / "carry" / "experiences" / "road_now";
const fs::path kRoadSave = fs::path("..") / "carry" / "saves" / "road_stage_six";

// The save in `from` carried over to a new one in `to`, for the experience's files as they are.
void carry(const fs::path& experience, const fs::path& from, const fs::path& to) {
    const Ran ran = mythosline({"carry", experience.generic_string(), "--from", from.generic_string(), "--to",
                                to.generic_string()});
    CHECK_EQ(ran.code, 0);
    if (ran.code != 0) std::cerr << ran.out;
}

std::vector<json> told_to(const fs::path& experience, const fs::path& save, const std::vector<std::string>& options) {
    std::vector<std::string> args = {"chronicle", experience.generic_string(), save.generic_string()};
    args.insert(args.end(), options.begin(), options.end());
    const Ran ran = mythosline(args);
    CHECK_EQ(ran.code, 0);
    return messages_in(ran.out);
}

// The first field that says what each message is: a turn's number, and a whisper's text.
Lines outline(const std::vector<json>& messages) {
    Lines out;
    for (const json& m : messages) {
        std::string line = m.value("type", "");
        if (m.contains("turn")) line += " " + m["turn"].dump();
        if (m.contains("name")) line += " " + m.value("name", "");
        if (line == "whisper") line += " " + m.value("player", "-") + ": " + m.value("text", "");
        if (m.contains("rewrote")) line += m["rewrote"] == true ? " rewrote" : " recorded";
        out.push_back(line);
    }
    return out;
}

void a_save_of_format_three() {
    const TempDir tmp("road");
    const fs::path old = tmp.path() / "old";
    fs::copy(kRoadSave, old);
    CHECK(contains(read_bytes(old / "log.jsonl"), R"({"t":"roll",)"));
    const fs::path save = tmp.path() / "new";
    carry(kRoadNow, old, save);

    const std::vector<json> storyteller = told_to(kRoadNow, save, {"--storyteller"});
    CHECK_LINES(outline(storyteller),
                (Lines{"chronicle 7", "state", "opening 1", "turn_end 1", "turn_start 2", "turn_end 2", "turn_start 3",
                       "whisper character.tam: The miller knows your face.", "turn_end 3", "closing 4", "turn_end 4",
                       "opening 5", "turn_end 5", "turn_start 6", "turn_end 6", "correction 6 rewrote", "turn_start 7",
                       "whisper character.mira: Tam is hiding something.", "turn_end 7", "correction 5 recorded"}));
    CHECK_LINES(outline(told_to(kRoadNow, save, {"--as", "character.mira"})),
                (Lines{"chronicle 7", "state", "opening 1", "turn_end 1", "turn_start 2", "turn_end 2", "turn_start 3",
                       "turn_end 3", "closing 4", "turn_end 4", "opening 5", "turn_end 5", "turn_start 6",
                       "turn_end 6", "correction 6 rewrote", "turn_start 7", "whisper -: Tam is hiding something.",
                       "turn_end 7", "correction 5 recorded"}));
    const std::string older = R"({"calls":14,"input":13050,"model":null,"output":840,"role":"thinker"},)"
                              R"({"calls":8,"input":0,"model":null,"output":0,"role":"narrator"})";
    CHECK_EQ(storyteller.front()["usage"].dump(), "[" + older + "]");
    CHECK_EQ(storyteller.front()["budget"]["total"].dump(), "13890");

    // A turn played since: its call and its roll are known in full.
    {
        const Experience exp = load_experience(kRoadNow);
        std::vector<Problem> problems;
        const Game game = build_game(exp, problems);
        Models m;
        Session s = Session::resume(game, m.roles(), save);
        m.thinker.push(used(ask({call("r1", "action.roll",
                                      R"({"character":"character.tam","target":5})")}),
                            kThinkerModel, 500, 100, 50, 20));
        push_end(m, "The door holds.");
        const TurnResult turn = s.play_turn("character.tam", "I push the door.");
        CHECK_EQ(turn.applied_calls, 1);
    }
    const std::vector<json> now = told_to(kRoadNow, save, {"--as", "character.tam"});
    const std::string newer =
        R"({"cached":300,"calls":2,"fresh":550,"model":"thinker-one","output":60,"role":"thinker","written":50},)"
        R"({"cached":0,"calls":1,"fresh":50,"model":"narrator-one","output":20,"role":"narrator","written":10})";
    CHECK_EQ(now.front()["usage"].dump(), "[" + older + "," + newer + "]");
    int actions = 0;
    for (const json& message : now) {
        if (message["type"] != "action") continue;
        ++actions;
        CHECK_EQ(message["rolls"].size(), std::size_t{1});
    }
    CHECK_EQ(actions, 1);
}

void an_action_that_is_gone() {
    const TempDir tmp("gone");
    const Game game = sessions_game();
    const fs::path before = tmp.path() / "before";
    play_story(game, before);
    const fs::path experience = tmp.path() / "sessions";
    fs::copy(fs::path("..") / "game" / "fixtures" / "sessions", experience, fs::copy_options::recursive);
    CHECK(fs::remove(experience / "rules" / "actions" / "rouse.toml"));
    const fs::path after = tmp.path() / "after";
    carry(experience, before, after);

    const auto actions = [&](const std::vector<std::string>& options) {
        Lines out;
        for (const json& m : told_to(experience, after, options)) {
            if (m["type"] == "action") out.push_back(m.value("name", ""));
        }
        return out;
    };
    CHECK_LINES(actions({"--storyteller"}),
                (Lines{"action.wake", "action.check", "action.sense", "action.spot", "action.learn", "action.rouse",
                       "action.swear", "action.dawn", "action.wake", "action.rouse"}));
    CHECK_LINES(actions({"--as", kWren}),
                (Lines{"action.wake", "action.check", "action.swear", "action.dawn", "action.wake"}));
    CHECK_LINES(actions({"--as", kAsh}), (Lines{"action.wake", "action.check", "action.sense", "action.swear",
                                                "action.dawn", "action.wake"}));
}

}  // namespace

int main() {
    run("a_save_of_format_three", a_save_of_format_three);
    run("an_action_that_is_gone", an_action_that_is_gone);
    return test_result();
}
