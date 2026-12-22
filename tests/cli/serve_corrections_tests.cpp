// Corrections served (BRIEF-S6-14, test 4): `mythosline serve --scripted`, through run_serve, on
// fixtures/corrections's served.toml, a table of two. Each correct is answered with exactly one of
// bad_message, correction (to every player) or turn_replaced (to every player): a correct naming no
// player character, no turn already played or an empty note is refused in the words of choice 8; a
// correction of an older turn, and one of the latest turn by the player who did not play it, are
// recorded only. Wren's correction of her own latest turn rewrites it: turn_replaced, the replay's
// messages and its turn_end, then a fresh state for each player, in which the secret the replaced
// turn revealed to Wren is gone. Ash's correction of his own turn, whose replay the narrator refuses,
// ends with a discard, the rewrite_failed notice, turn_end holding the original narration, and the
// fresh state. (Ash's turn 2 names Lucien, found only in the secret no player then sees, and Lisbon,
// found nowhere: two flags, which test 5 lists from a save of this session.)
//
// The brief names no test of play's /correct, and the six new tests are the only new executables, so
// its check is here, beside serve's, on fixtures/sessions_solo: a mistake prints one line and sends
// nothing; a correction of an older turn is recorded; a correction of the latest turn plays it again;
// and one whose replay the narrator refuses prints its notice and the status line.
#include <cstddef>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <json.hpp>

#include "check.hpp"
#include "cli.hpp"
#include "engine/scripted_backend.hpp"

using namespace engine;
using namespace engine::cli;
using json = nlohmann::json;

namespace {

const std::string kWren = "character.wren";
const std::string kAsh = "character.ash";
const char* const kFixture = "fixtures/corrections";
const char* const kServed = "fixtures/corrections/scenes/tests/served.toml";

const std::string kLine1 = "I tell Marcus the Prince is expecting me.";
const std::string kNarration1 = "Marcus hears Wren out, and lets slip whom he serves.";
const std::string kReplay1 = "Marcus hears Wren out, and does not move from the door.";
const std::string kNarration2 = "Ash waits by the door in the rain, thinking of Lucien and of Lisbon.";
const std::string kNote1 = "Marcus is wary tonight: that should have been hard, and he says nothing.";
const std::string kNoteAsh1 = "Wren was polite about it.";
const std::string kNoteWren2 = "Ash was under the lamp, not by the door.";
const std::string kNoteAsh2 = "I waited under the lamp.";
const std::string kRewriteFailed =
    "The turn could not be replayed; it stands as it was, and the correction is recorded.";

class StringOutput : public Output {
public:
    std::string text;
    void write(std::string_view s) override { text += s; }
};

int served(const std::string& input, std::vector<json>& messages, std::string& err_text) {
    ServeOptions opts;
    opts.play.experience = kFixture;
    opts.scripted_text = kServed;
    opts.scripted = kServed;
    std::istringstream in_stream(input);
    StreamInput in(in_stream);
    StringOutput out;
    StringOutput err;
    const int code = run_serve(opts, in, out, err);
    err_text = err.text;
    std::istringstream lines(out.text);
    for (std::string line; std::getline(lines, line);) {
        json m = json::parse(line, nullptr, false);
        CHECK(m.is_object());
        if (m.is_object()) messages.push_back(std::move(m));
    }
    return code;
}

// "<type> <viewer>" for each message, with the turn for those that carry one, and the kind of an
// error or a notice; a narration streamed in several text messages is listed once for each viewer.
std::vector<std::string> outline(const std::vector<json>& messages) {
    std::vector<std::string> out;
    std::vector<std::string> in_text;
    for (const json& m : messages) {
        const std::string type = m.value("type", "?");
        const std::string viewer = m.value("viewer", "");
        if (type != "text") {
            in_text.clear();
        } else {
            bool listed = false;
            for (const std::string& v : in_text) listed = listed || v == viewer;
            if (listed) continue;
            in_text.push_back(viewer);
        }
        std::string line = type;
        if (m.contains("viewer")) line += " " + viewer;
        if (m.contains("turn")) line += " turn " + m.at("turn").dump();
        if (type == "action") line += " " + m.value("name", "?");
        if (type == "change") line += " " + m.value("entity", "?") + "." + m.value("value", "?");
        if (type == "error" || type == "notice") line += " " + m.value("kind", "?");
        out.push_back(line);
    }
    return out;
}

void check_outline(const std::vector<std::string>& got, const std::vector<std::string>& expected) {
    CHECK(got == expected);
    if (got == expected) return;
    std::cerr << "    got:\n";
    for (const std::string& l : got) std::cerr << "      " << l << '\n';
    std::cerr << "    expected:\n";
    for (const std::string& l : expected) std::cerr << "      " << l << '\n';
}

std::string correct(const std::string& player, const std::string& turn, const std::string& note) {
    std::string m = R"({"type":"correct")";
    if (!player.empty()) m += R"(,"player":")" + player + "\"";
    if (!turn.empty()) m += R"(,"turn":)" + turn;
    if (!note.empty()) m += R"(,"note":)" + note;
    return m + "}\n";
}

std::string quoted(const std::string& text) {
    return json(text).dump();
}

// The messages after the first `n` of `type`, from the (n+1)th on.
std::vector<json> from_nth(const std::vector<json>& messages, const std::string& type, std::size_t n) {
    std::size_t seen = 0;
    for (std::size_t i = 0; i < messages.size(); ++i) {
        if (messages[i].value("type", "") != type) continue;
        if (seen++ == n) return std::vector<json>(messages.begin() + static_cast<std::ptrdiff_t>(i), messages.end());
    }
    return {};
}

void answered() {
    const std::string input =
        R"({"type":"turn","player":"character.wren","text":"I tell Marcus the Prince is expecting me."})" "\n" +
        // Refused: each answered with one bad_message, and nothing else.
        correct("character.marcus", "1", quoted(kNote1)) + correct("", "1", quoted(kNote1)) +
        correct(kWren, "0", quoted(kNote1)) + correct(kWren, "2", quoted(kNote1)) +
        correct(kWren, "\"1\"", quoted(kNote1)) + correct(kWren, "1.5", quoted(kNote1)) +
        correct(kWren, "", quoted(kNote1)) + correct(kWren, "1", quoted("  ")) + correct(kWren, "1", "") +
        correct(kWren, "1", "7") +
        // Wren's own latest turn: rewritten.
        correct(kWren, "1", quoted(kNote1)) +
        R"({"type":"turn","player":"character.ash","text":"I wait by the door."})" "\n" +
        // An older turn, and the latest by the player who did not play it: recorded only.
        correct(kAsh, "1", quoted(kNoteAsh1)) + correct(kWren, "2", quoted(kNoteWren2)) +
        // Ash's own latest turn, whose replay the narrator refuses.
        correct(kAsh, "2", quoted(kNoteAsh2));
    std::vector<json> messages;
    std::string err;
    CHECK_EQ(served(input, messages, err), 0);
    CHECK_EQ(err, std::string());
    const std::vector<std::string> refused(10, "error bad_message");
    std::vector<std::string> expected = {
        "ready character.wren turn 0", "ready character.ash turn 0", "state character.wren", "state character.ash",
        "turn_start character.wren turn 1", "turn_start character.ash turn 1",
        "action character.wren action.check", "action character.ash action.check",
        "change character.wren character.wren.knows", "change character.wren fact.marcus_debt.text",
        "text character.wren", "text character.ash", "turn_end character.wren turn 1", "turn_end character.ash turn 1"};
    expected.insert(expected.end(), refused.begin(), refused.end());
    for (const char* line : {
             // The rewrite: told first, then the replay, as any turn, and a fresh state for each player.
             "turn_replaced character.wren turn 1", "turn_replaced character.ash turn 1",
             "action character.wren action.check", "action character.ash action.check", "text character.wren",
             "text character.ash", "turn_end character.wren turn 1", "turn_end character.ash turn 1",
             "state character.wren", "state character.ash",
             // Ash's turn.
             "turn_start character.wren turn 2", "turn_start character.ash turn 2", "text character.wren",
             "text character.ash", "turn_end character.wren turn 2", "turn_end character.ash turn 2",
             // Its narration names Lucien and Lisbon: two flags, to no viewer.
             "flag turn 2", "flag turn 2",
             // Recorded only.
             "correction character.wren turn 1", "correction character.ash turn 1",
             "correction character.wren turn 2", "correction character.ash turn 2",
             // The rewrite that cannot finish.
             "turn_replaced character.wren turn 2", "turn_replaced character.ash turn 2", "text character.wren",
             "text character.ash", "discard character.wren", "discard character.ash",
             "notice character.wren rewrite_failed", "notice character.ash rewrite_failed",
             "turn_end character.wren turn 2", "turn_end character.ash turn 2", "state character.wren",
             "state character.ash"}) {
        expected.push_back(line);
    }
    check_outline(outline(messages), expected);

    // The refusals' words (choice 8), in the order sent.
    std::vector<std::string> texts;
    for (const json& m : messages) {
        if (m.value("type", "") == "error") texts.push_back(m.value("text", ""));
    }
    const std::string not_played = "'turn' must be the number of a turn already played";
    const std::string empty_note = "'note' must be a string that is not empty";
    CHECK(texts == (std::vector<std::string>{
                       "'character.marcus' is not a player character of this experience",
                       "a turn needs 'player', a string, when the experience has more than one player character",
                       not_played, not_played, not_played, not_played, not_played, empty_note, empty_note,
                       empty_note}));

    // The rewrite: turn_replaced names the correction and the turn's player and line.
    const std::vector<json> rewrite = from_nth(messages, "turn_replaced", 0);
    CHECK(!rewrite.empty());
    if (rewrite.empty()) return;
    CHECK_EQ(rewrite[0], json::parse(R"({"type":"turn_replaced","viewer":"character.wren","turn":1,)"
                                     R"("by":"character.wren","note":)" + quoted(kNote1) +
                                     R"(,"player":"character.wren","text":)" + quoted(kLine1) + "}"));
    // The replay's check, with the same dice, against 4.
    CHECK_EQ(rewrite[2].at("args").at("difficulty"), json(4));
    CHECK_EQ(rewrite[2].at("result").at("normal"), json::parse("[5,7,6]"));
    // Its turn_end holds the replay's narration; the fresh state no longer shows Wren the secret.
    const std::vector<json> ends = from_nth(rewrite, "turn_end", 0);
    CHECK(ends.size() > 3);
    if (ends.size() <= 3) return;
    CHECK_EQ(ends[0].value("narration", ""), kReplay1);
    const json& fresh_wren = ends[2];
    CHECK_EQ(fresh_wren.value("type", ""), std::string("state"));
    CHECK_EQ(fresh_wren.value("viewer", ""), kWren);
    CHECK(!fresh_wren.at("entities").contains("fact.marcus_debt"));
    CHECK_EQ(fresh_wren.at("entities").at("character.wren").at("knows"), json::parse(R"(["fact.prince"])"));
    // Before the rewrite, turn 1 had shown it to her.
    bool shown = false;
    for (const json& m : messages) {
        shown = shown || (m.value("type", "") == "change" && m.value("entity", "") == "fact.marcus_debt");
    }
    CHECK(shown);

    // Recorded only: one correction to each player.
    const std::vector<json> recorded = from_nth(messages, "correction", 0);
    CHECK(recorded.size() >= 4);
    if (recorded.size() < 4) return;
    CHECK_EQ(recorded[0], json::parse(R"({"type":"correction","viewer":"character.wren","turn":1,)"
                                      R"("by":"character.ash","note":)" + quoted(kNoteAsh1) + "}"));
    CHECK_EQ(recorded[3], json::parse(R"({"type":"correction","viewer":"character.ash","turn":2,)"
                                      R"("by":"character.wren","note":)" + quoted(kNoteWren2) + "}"));

    // The rewrite that cannot finish: no player's line is played again but Ash's, and the turn ends
    // with the original narration.
    const std::vector<json> failed = from_nth(messages, "turn_replaced", 2);
    CHECK(failed.size() > 10);
    if (failed.size() <= 10) return;
    CHECK_EQ(failed[0].value("player", ""), kAsh);
    CHECK_EQ(failed[0].value("text", ""), std::string("I wait by the door."));
    const std::vector<json> failed_ends = from_nth(failed, "turn_end", 0);
    CHECK(!failed_ends.empty() && failed_ends[0].value("narration", "") == kNarration2);
    const std::vector<json> notices = from_nth(failed, "notice", 0);
    CHECK(!notices.empty() && notices[0].value("text", "") == kRewriteFailed);
    CHECK(messages.back().value("type", "") == "state");
}

Response reply_text(std::string text, StopReason stop = StopReason::Finished) {
    Response r;
    r.content.emplace_back(TextBlock{std::move(text)});
    r.stop = stop;
    return r;
}

Response narrate(const std::string& beat) {
    Response r;
    r.content.emplace_back(ToolCall{"call_1", "engine.narrate", json({{"beat", beat}}).dump()});
    r.stop = StopReason::ToolUse;
    return r;
}

void played() {
    const CheckedExperience checked = check_experience("fixtures/sessions_solo");
    CHECK(checked.runnable);
    if (!checked.runnable) return;
    ScriptedBackend thinker;
    ScriptedBackend narrator;
    ScriptedBackend summary;
    // The opening, turn 1; Wren's turn 2.
    thinker.push(narrate("Wren wakes as the night begins."));
    narrator.push(reply_text("Wren wakes as the night begins."));
    thinker.push(narrate("No one answers."));
    narrator.push(reply_text("No one answers the door."));
    // /correct of turn 2, played again; then again, refused.
    thinker.push(narrate("The doorman answers."));
    narrator.push(reply_text("The doorman opens the door a crack."));
    thinker.push(narrate("The door opens wide."));
    narrator.push(reply_text("The door", StopReason::Refused));

    PlayOptions opts;
    opts.experience = "fixtures/sessions_solo";
    opts.save = std::filesystem::path(CLI_TEST_TMP) / "play";
    opts.save_text = "the save";
    opts.seed = 1;
    std::error_code ignored;
    std::filesystem::remove_all(opts.save, ignored);
    std::filesystem::create_directories(opts.save.parent_path(), ignored);
    std::istringstream in_stream(
        "/correct\n"
        "I knock at the stage door.\n"
        "/correct 2\n"
        "/correct 3 Too soon.\n"
        "/correct 1   The opening was too long.  \n"
        "/correct Someone was at the door.\n"
        "/correct\tThe door should open wide.\n");
    StreamInput in(in_stream);
    StringOutput out;
    CHECK_EQ(play_session(checked.game, ModelRoles{&thinker, &narrator, &summary}, opts, in, out), 0);
    CHECK_EQ(thinker.remaining(), std::size_t{0});
    CHECK_EQ(narrator.remaining(), std::size_t{0});
    CHECK_EQ(out.text, std::string("New session saved in the save.\n"
                                   "scene.elysium_gate\n"
                                   "[action.wake: rouse 8]\n"
                                   "Wren wakes as the night begins.\n"
                                   "[Hunger: 2 | Night: 1]\n"
                                   "\n"
                                   "> [Give a note: /correct [turn] <note>]\n"
                                   "> No one answers the door.\n"
                                   "[Hunger: 2 | Night: 1]\n"
                                   "\n"
                                   "> [Give a note: /correct [turn] <note>]\n"
                                   "> [There is no turn 3 yet.]\n"
                                   "> [The correction of turn 1 is recorded.]\n"
                                   "> [Turn 2 is played again.]\n"
                                   "The doorman opens the door a crack.\n"
                                   "[Hunger: 2 | Night: 1]\n"
                                   "\n"
                                   "> [Turn 2 is played again.]\n"
                                   "[" + kRewriteFailed + "]\n"
                                   "[Hunger: 2 | Night: 1]\n"
                                   "\n"
                                   "> \n"));
    std::filesystem::remove_all(opts.save, ignored);
}

}  // namespace

int main() {
    answered();
    played();
    return test_result();
}
