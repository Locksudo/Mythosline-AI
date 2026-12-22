// Sessions served (BRIEF-S6-13, test 5): `mythosline serve --scripted`, through run_serve. On
// fixtures/sessions's served.toml, a table of two, the session's opening is played as soon as ready
// and state are sent, before any line is answered: opening to each player, action.wake, and its
// turn_end. A turn of Wren's follows; then a close is answered with closing to each player and the
// closing turn, whose record the Storyteller makes, and serve exits with code 0 without answering
// the line sent after the close. On the coterie, which has no [session], there is no opening, and a
// close is answered with closing and "turn":null alone. On failures/tests's served.toml, a closing whose
// call fails is put back, and a second close plays it; on its unopened.toml, an opening put back leaves
// the session unopened, and a player's line is refused until it is retried (BRIEF-S7-09, BRIEF-S7-10).
#include <cstddef>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <json.hpp>

#include "check.hpp"
#include "cli.hpp"

using namespace engine;
using namespace engine::cli;
using json = nlohmann::json;

namespace {

const std::string kWren = "character.wren";
const std::string kAsh = "character.ash";

class StringOutput : public Output {
public:
    std::string text;
    void write(std::string_view s) override { text += s; }
};

// serve --scripted on `experience` with the test case `test_case`, given `input`: its exit code, and
// every message it sent, parsed, in order.
int served(const std::string& experience, const std::string& test_case, const std::string& input,
           std::vector<json>& messages, std::string& err_text, std::string* raw = nullptr) {
    ServeOptions opts;
    opts.play.experience = experience;
    opts.scripted_text = test_case;
    opts.scripted = test_case;
    std::istringstream in_stream(input);
    StreamInput in(in_stream);
    StringOutput out;
    StringOutput err;
    const int code = run_serve(opts, in, out, err);
    err_text = err.text;
    if (raw != nullptr) *raw = out.text;
    std::istringstream lines(out.text);
    for (std::string line; std::getline(lines, line);) {
        json m = json::parse(line, nullptr, false);
        CHECK(m.is_object());
        if (m.is_object()) messages.push_back(std::move(m));
    }
    return code;
}

// "<type> <viewer>" for each message, or "<type>" for one with no viewer, and the turn for those
// that carry one: a compact list of what was sent, in order. A narration streamed in several text
// messages is listed once for each viewer.
std::vector<std::string> outline(const std::vector<json>& messages) {
    std::vector<std::string> out;
    std::vector<std::string> in_text;  // viewers already listed in the current run of text messages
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
        if (m.contains("turn")) line += " turn " + (m.at("turn").is_null() ? std::string("null") : m.at("turn").dump());
        if (type == "action") line += " " + m.value("name", "?");
        if (type == "change") line += " " + m.value("entity", "?") + "." + m.value("value", "?");
        out.push_back(line);
    }
    return out;
}

// The first message of `type` to `viewer` (and of turn `turn`, when not 0), or null.
const json* find_message(const std::vector<json>& messages, const std::string& type, const std::string& viewer,
                         int turn = 0) {
    for (const json& m : messages) {
        if (m.value("type", "") != type || m.value("viewer", "") != viewer) continue;
        if (turn != 0 && (!m.contains("turn") || m.at("turn") != json(turn))) continue;
        return &m;
    }
    return nullptr;
}

void check_outline(const std::vector<std::string>& got, const std::vector<std::string>& expected) {
    CHECK(got == expected);
    if (got == expected) return;
    std::cerr << "    got:\n";
    for (const std::string& l : got) std::cerr << "      " << l << '\n';
    std::cerr << "    expected:\n";
    for (const std::string& l : expected) std::cerr << "      " << l << '\n';
}

void with_sessions() {
    const std::string input =
        R"({"type":"turn","player":"character.wren","text":"I knock at the stage door."})" "\n"
        R"({"type":"close","player":"character.ash","note":"ignored"})" "\n"
        R"({"type":"turn","player":"character.ash","text":"Too late: this line is never read."})" "\n";
    std::vector<json> messages;
    std::string err;
    CHECK_EQ(served("fixtures/sessions", "fixtures/sessions/scenes/tests/served.toml", input, messages, err), 0);
    CHECK_EQ(err, std::string());
    check_outline(outline(messages), {
        "ready character.wren turn 0", "ready character.ash turn 0",
        "state character.wren", "state character.ash",
        // The opening answers no line: it is played before any is read.
        "opening character.wren turn 1", "opening character.ash turn 1",
        "action character.wren action.wake", "action character.ash action.wake",
        "change character.wren character.wren.hunger", "change character.ash character.wren.hunger",
        "text character.wren", "text character.ash",
        "turn_end character.wren turn 1", "turn_end character.ash turn 1",
        // Wren's line.
        "turn_start character.wren turn 2", "turn_start character.ash turn 2",
        "text character.wren", "text character.ash",
        "turn_end character.wren turn 2", "turn_end character.ash turn 2",
        // The close: closing, then the closing turn, whose record no player may see.
        "closing character.wren turn 3", "closing character.ash turn 3",
        "action character.wren action.dawn", "action character.ash action.dawn",
        "change character.wren chronicle.main.night", "change character.ash chronicle.main.night",
        "text character.wren", "text character.ash",
        "turn_end character.wren turn 3", "turn_end character.ash turn 3",
        // Nothing for the line after the close.
    });
    // The opening's turn_end holds each player's status lines, with Wren's Hunger risen to 3.
    const json* opened = find_message(messages, "turn_end", kWren, 1);
    const json* woke = find_message(messages, "action", kWren);
    const json* closed = find_message(messages, "turn_end", kAsh, 3);
    CHECK(opened != nullptr && woke != nullptr && closed != nullptr);
    if (opened == nullptr || woke == nullptr || closed == nullptr) return;
    CHECK_EQ(opened->at("status"),
             json::array({json{{"label", "Hunger"}, {"text", "3"}}, json{{"label", "Night"}, {"text", "1"}}}));
    CHECK_EQ(opened->at("narration"), json("The two of you wake as the night begins."));
    // action.wake's message: no arguments, both rouse dice, and Wren risen.
    CHECK_EQ(woke->at("args"), json::object());
    CHECK_EQ(woke->at("result"), json::parse(R"({"risen":["character.wren"]})"));
    CHECK_EQ(woke->at("rolls").size(), std::size_t{2});
    // Ash's turn_end at the closing: Ash's own Hunger, and the night moved on.
    CHECK_EQ(closed->at("status"),
             json::array({json{{"label", "Hunger"}, {"text", "1"}}, json{{"label", "Night"}, {"text", "2"}}}));
    CHECK_EQ(closed->at("narration"), json("Dawn comes."));
    // The record is made, and no player may see it.
    for (const json& m : messages) CHECK(m.dump().find("session_record") == std::string::npos);
}

// No [session]: no opening, and a close is answered with closing and a null turn, and nothing more.
void without_sessions() {
    const std::string input =
        R"({"type":"close"})" "\n"
        R"({"type":"turn","player":"character.wren","text":"Never read."})" "\n";
    std::vector<json> messages;
    std::string err;
    std::string raw;
    CHECK_EQ(served("../../examples/v5_coterie", "../../examples/v5_coterie/scenes/tests/coterie.toml", input,
                    messages, err, &raw),
             0);
    CHECK_EQ(err, std::string());
    check_outline(outline(messages), {"ready character.wren turn 0", "ready character.ash turn 0",
                                      "state character.wren", "state character.ash",
                                      "closing character.wren turn null", "closing character.ash turn null"});
    // The two closing messages as sent, field by field.
    const std::string closing = R"({"type":"closing","viewer":"character.wren","turn":null})" "\n"
                                R"({"type":"closing","viewer":"character.ash","turn":null})" "\n";
    CHECK(raw.size() >= closing.size() && raw.compare(raw.size() - closing.size(), closing.size(), closing) == 0);
}

// A turn put back (BRIEF-S7-09): its notice and its turn_end, then a fresh state for each player, in which
// nothing the turn did shows. A closing put back leaves the session open, so the line after it is read:
// here the close again, answered as a closing always is.
void a_closing_put_back() {
    const std::string input = R"({"type":"close"})" "\n" R"({"type":"close"})" "\n";
    std::vector<json> messages;
    std::string err;
    CHECK_EQ(served("fixtures/sessions", "fixtures/sessions/failures/tests/served.toml", input, messages, err), 0);
    CHECK_EQ(err, std::string());
    std::vector<std::string> after_opening = outline(messages);
    if (after_opening.size() > 14) after_opening.erase(after_opening.begin(), after_opening.begin() + 14);
    check_outline(after_opening, {
        "closing character.wren turn 2", "closing character.ash turn 2",
        "action character.wren action.dawn", "action character.ash action.dawn",
        "change character.wren chronicle.main.night", "change character.ash chronicle.main.night",
        "notice character.wren", "notice character.ash",
        "turn_end character.wren turn 2", "turn_end character.ash turn 2",
        "state character.wren", "state character.ash",
        // The second close, with the same number.
        "closing character.wren turn 2", "closing character.ash turn 2",
        "action character.wren action.dawn", "action character.ash action.dawn",
        "change character.wren chronicle.main.night", "change character.ash chronicle.main.night",
        "text character.wren", "text character.ash",
        "turn_end character.wren turn 2", "turn_end character.ash turn 2",
    });
    const json* put_back = find_message(messages, "turn_end", kWren, 2);  // the first of the two
    CHECK(put_back != nullptr);
    if (put_back == nullptr) return;
    CHECK_EQ(put_back->at("narration"), json(""));
    CHECK_EQ(put_back->at("status"),
             json::array({json{{"label", "Hunger"}, {"text", "3"}}, json{{"label", "Night"}, {"text", "1"}}}));
    // The state after ready is before the opening, which raised Wren's Hunger; the fresh one is after it.
    std::vector<const json*> states;
    for (const json& m : messages) {
        if (m.at("type") == "state" && m.at("viewer") == kWren) states.push_back(&m);
    }
    CHECK_EQ(states.size(), std::size_t{2});
    if (states.size() != 2) return;
    CHECK_EQ(states[0]->at("entities").at(kWren).at("hunger"), json(2));
    CHECK_EQ(states[1]->at("entities").at(kWren).at("hunger"), json(3));
    CHECK_EQ(states[1]->at("entities").at("chronicle.main").at("night"), json(1));
}

// An opening put back leaves nothing that can be played before it: the line that follows is refused, and
// the run ends with its input. serve_put_back_tests.cpp retries one.
void an_opening_put_back() {
    const std::string input = R"({"type":"turn","player":"character.wren","text":"I knock at the stage door."})" "\n";
    std::vector<json> messages;
    std::string err;
    CHECK_EQ(served("fixtures/sessions", "fixtures/sessions/failures/tests/unopened.toml", input, messages, err), 0);
    CHECK_EQ(err, std::string());
    check_outline(outline(messages), {
        "ready character.wren turn 0", "ready character.ash turn 0",
        "state character.wren", "state character.ash",
        "opening character.wren turn 1", "opening character.ash turn 1",
        "action character.wren action.wake", "action character.ash action.wake",
        "change character.wren character.wren.hunger", "change character.ash character.wren.hunger",
        "notice character.wren", "notice character.ash",
        "turn_end character.wren turn 1", "turn_end character.ash turn 1",
        "state character.wren", "state character.ash",
        // Wren's line.
        "error",
    });
    const json* notice = find_message(messages, "notice", kWren);
    CHECK(notice != nullptr && notice->at("kind") == "model_unreachable" &&
          notice->at("text") == "The Storyteller could not be reached: timed out");
    if (messages.size() < 3) return;
    CHECK_EQ(messages.back(), json::parse(R"({"type":"error","kind":"bad_message",)"
                                          R"("text":"the session's opening has not been played yet; send retry"})"));
    const json& state = messages[messages.size() - 3];
    CHECK_EQ(state.value("viewer", ""), kWren);
    CHECK_EQ(state.at("entities").at(kWren).at("hunger"), json(2));
}

}  // namespace

int main() {
    with_sessions();
    without_sessions();
    a_closing_put_back();
    an_opening_put_back();
    return test_result();
}
