// The request a session sends, as the Anthropic backend writes it (BRIEF-S6-07, test 2; design
// section 14, D-079): the scripted test of the request that stage six's phase 2 asks for. Three turns
// of the fixture tests/session/fixtures/made (read in place) are played through a backend that
// records each request and answers with a canned reply, each turn ending with the thinker's call to
// engine.narrate and a narrator of the same kind writing the narration (BRIEF-S6-10); each of the
// thinker's requests is written with
// anthropic_request_json. In the third turn's first request the system text ends with the index, the
// window's two turns come next, the second cache point is on the second turn's narration, and the
// newest player message holds the part sent fresh each turn and then the line. Every later request
// of that turn is the same up to and including the second cache point, and so is the next turn's,
// marker aside, up to the point the earlier turn marked: the provider reads the window from its
// cache within a turn and across turns.
//
// Run with --print to print the third turn's first request body.
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <json.hpp>

#include "check.hpp"
#include "engine/anthropic_backend.hpp"
#include "engine/dice.hpp"
#include "engine/game.hpp"
#include "engine/loader.hpp"
#include "engine/model.hpp"
#include "engine/problem.hpp"
#include "engine/session.hpp"

using namespace engine;
using nlohmann::json;

namespace {

const std::string kMarker = R"("cache_control":{"type":"ephemeral"})";
const char* const kThinking =
    R"({"type":"thinking","thinking":"","signature":"EqQBCkYIBRgCKkB0aGlzIGlzIGEgc2lnbmF0dXJl"})";

// The index BRIEF-S6-06 ends the system text with, for the fixture: one line for each of its entities.
const std::string kIndex =
    "\n## The index\n"
    "- attribute.charisma\n"
    "- attribute.resolve\n"
    "- attribute.wits\n"
    "- character.ash\n"
    "- character.marcus\n"
    "- character.wren\n"
    "- chronicle.main\n"
    "- fact.marcus_debt\n"
    "- fact.prince\n"
    "- scene.court\n"
    "- scene.elysium_gate\n"
    "- skill.awareness\n"
    "- skill.intimidation\n"
    "- skill.persuasion\n";

const std::string kWren = "character.wren";
const std::string kAsh = "character.ash";
const std::string kLine1 = "I walk up to the gatekeeper and show him the Prince's seal on my letter.";
const std::string kNarration1 = "Marcus studies the seal in the lamplight for a long moment.";
const std::string kLine2 = "I stay in the shadows by the bins and watch Marcus.";
const std::string kNarration2 = "Marcus does not look your way, Ash, but his folded hands tighten.";
const std::string kLine3 = "I ask Marcus who he is waiting for tonight.";
const std::string kNarration3 = "Marcus smiles thinly and says nothing at all.";

// A backend of the test's own: it records each request it is given, then answers with the next
// canned reply. Running out of replies is a model error, which the session turns into a notice.
struct RecordingBackend : ModelBackend {
    std::vector<Request> requests;
    std::deque<Response> replies;

    Response complete(const Request& req, const TextFunction&) override {
        requests.push_back(req);
        if (replies.empty()) throw ModelError("no canned reply left");
        Response r = std::move(replies.front());
        replies.pop_front();
        return r;
    }
};

Response say(const std::string& text) {
    Response r;
    r.content.emplace_back(TextBlock{text});
    r.stop = StopReason::Finished;
    return r;
}

// The thinker's reply that hands over a brief of `beat` alone (BRIEF-S6-10).
Response narrate(const std::string& id, const std::string& beat) {
    Response r;
    r.content.emplace_back(ToolCall{id, "engine.narrate", json{{"beat", beat}}.dump()});
    r.stop = StopReason::ToolUse;
    return r;
}

// A reply holding a reasoning block and one tool call.
Response ask(const std::string& id, const std::string& name, const std::string& args) {
    Response r;
    r.content.emplace_back(OpaqueBlock{"anthropic", kThinking});
    r.content.emplace_back(ToolCall{id, name, args});
    r.stop = StopReason::ToolUse;
    return r;
}

Game made_game() {
    const Experience exp = load_experience(std::filesystem::path("..") / "session" / "fixtures" / "made");
    std::vector<Problem> problems;
    Game game = build_game(exp, problems);
    for (const Problem& p : problems) std::cerr << "fixture made: " << format_problem(p) << '\n';
    CHECK(problems.empty());
    return game;
}

std::string body_of(const Request& req) {
    try {
        return anthropic_request_json(req, AnthropicConfig{});
    } catch (const std::exception& e) {
        engine_test::fail("request builds", __FILE__, __LINE__);
        std::cerr << "    error: " << e.what() << '\n';
        return std::string();
    }
}

json parse(const std::string& text) {
    json j = json::parse(text, nullptr, false);
    if (j.is_discarded()) {
        engine_test::fail("text is JSON", __FILE__, __LINE__);
        return json::object();
    }
    return j;
}

std::size_t occurrences(const std::string& text, const std::string& needle) {
    std::size_t count = 0;
    for (std::size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + needle.size()))
        ++count;
    return count;
}

// Where each marked block of the messages is, as "<message>.<block>", in order.
std::vector<std::string> marked_in_messages(const json& body) {
    std::vector<std::string> out;
    if (!body.contains("messages")) return out;
    for (std::size_t m = 0; m < body["messages"].size(); ++m) {
        const json& content = body["messages"][m]["content"];
        for (std::size_t b = 0; b < content.size(); ++b)
            if (content[b].contains("cache_control")) out.push_back(std::to_string(m) + "." + std::to_string(b));
    }
    return out;
}

using Places = std::vector<std::string>;

// The body up to and including the block that carries the marker in the messages. "" when none does.
std::string through_window_marker(const std::string& body) {
    const std::size_t messages = body.find(R"("messages":[)");
    if (messages == std::string::npos) return std::string();
    const std::size_t at = body.find(kMarker, messages);
    const std::size_t tools = body.find(R"("tools":[)", messages);
    if (at == std::string::npos || (tools != std::string::npos && at > tools)) return std::string();
    return body.substr(0, at + kMarker.size() + 1);  // the marker is its block's last key
}

std::string text_of(const Message& m, std::size_t block) {
    if (block >= m.blocks.size()) return "<no block " + std::to_string(block) + ">";
    const auto* t = std::get_if<TextBlock>(&m.blocks[block]);
    return t != nullptr ? t->text : "<not text>";
}

bool starts_with(const std::string& text, const std::string& prefix) {
    return text.compare(0, prefix.size(), prefix) == 0;
}

bool ends_with(const std::string& text, const std::string& suffix) {
    return text.size() >= suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

int run(bool print) {
    const Game game = made_game();
    RecordingBackend model;
    RecordingBackend narrator;
    Session session(game, ModelRoles{&model, &narrator, &model}, Dice::seeded(2026));

    // Turn 1, Wren: one reply. Turn 2, Ash: one reply. Turn 3, Wren: a look-up, a check, then the
    // brief, so three calls. Each turn's narrator writes its narration.
    model.replies.push_back(narrate("toolu_n1", kNarration1));
    model.replies.push_back(narrate("toolu_n2", kNarration2));
    model.replies.push_back(ask("toolu_01", "engine.look", R"({"id":"fact.prince"})"));
    model.replies.push_back(ask("toolu_02", "action.check",
                                R"({"character":"character.wren","pool":["attribute.charisma","skill.persuasion"],)"
                                R"("difficulty":2})"));
    model.replies.push_back(narrate("toolu_n3", kNarration3));
    for (const std::string& text : {kNarration1, kNarration2, kNarration3}) narrator.replies.push_back(say(text));

    const TurnResult t1 = session.play_turn(kWren, kLine1);
    const TurnResult t2 = session.play_turn(kAsh, kLine2);
    const TurnResult t3 = session.play_turn(kWren, kLine3);
    CHECK(t1.notices.empty());
    CHECK(t2.notices.empty());
    CHECK(t3.notices.empty());
    CHECK_EQ(t3.narration, kNarration3);
    CHECK_EQ(t3.model_calls, 3);
    CHECK(model.replies.empty());
    CHECK(narrator.replies.empty());
    CHECK_EQ(narrator.requests.size(), std::size_t{3});
    CHECK_EQ(model.requests.size(), std::size_t{5});
    if (model.requests.size() != 5) return test_result();

    std::vector<std::string> bodies;
    for (const Request& r : model.requests) bodies.push_back(body_of(r));

    // Turn 1: no turn before it, so the system text's is the only marker.
    CHECK_EQ(occurrences(bodies[0], kMarker), std::size_t{1});
    CHECK(marked_in_messages(parse(bodies[0])).empty());

    // Turn 2: the first turn is the window, and its narration carries the second cache point.
    CHECK_EQ(occurrences(bodies[1], kMarker), std::size_t{2});
    CHECK_EQ(marked_in_messages(parse(bodies[1])), (Places{"1.0"}));

    // Turn 3's first request, as the session built it.
    const Request& first = model.requests[2];
    CHECK(ends_with(first.system, kIndex));
    CHECK_EQ(first.messages.size(), std::size_t{5});
    if (first.messages.size() == 5) {
        CHECK(first.messages[0].role == Role::User);
        CHECK_EQ(first.messages[0].blocks.size(), std::size_t{1});
        CHECK_EQ(text_of(first.messages[0], 0), kWren + ": " + kLine1);
        CHECK(first.messages[1].role == Role::Assistant);
        CHECK_EQ(text_of(first.messages[1], 0), kNarration1);
        CHECK(first.messages[2].role == Role::User);
        CHECK_EQ(text_of(first.messages[2], 0), kAsh + ": " + kLine2);
        CHECK(first.messages[3].role == Role::Assistant);
        CHECK_EQ(first.messages[3].blocks.size(), std::size_t{1});
        CHECK_EQ(text_of(first.messages[3], 0), kNarration2);
        CHECK(first.messages[4].role == Role::User);
        CHECK_EQ(first.messages[4].blocks.size(), std::size_t{2});
        CHECK(starts_with(text_of(first.messages[4], 0), "## Current scene: scene.elysium_gate\n"));
        CHECK_EQ(text_of(first.messages[4], 1), kWren + ": " + kLine3);
    }

    // ... and as the Anthropic backend writes it: two markers, one on the system text and one on the
    // second turn's narration; none on the newest player message or on any tool.
    const std::string& body = bodies[2];
    CHECK_EQ(occurrences(body, kMarker), std::size_t{2});
    const json got = parse(body);
    CHECK_EQ(got["system"][0]["cache_control"], parse(R"({"type":"ephemeral"})"));
    CHECK(ends_with(got["system"][0]["text"].get<std::string>(), kIndex));
    CHECK_EQ(marked_in_messages(got), (Places{"3.0"}));
    CHECK_EQ(got["messages"][3]["content"][0]["text"], json(kNarration2));
    for (const json& tool : got["tools"]) CHECK(!tool.contains("cache_control"));
    const std::string prefix = through_window_marker(body);
    CHECK(ends_with(prefix, R"({"type":"text","text":")" + kNarration2 + "\"," + kMarker + "}"));

    // Every later request of the turn: the same bytes up to and including the second cache point,
    // and the turn's replies and results after the newest player message.
    for (std::size_t i = 3; i < 5; ++i) {
        CHECK_EQ(occurrences(bodies[i], kMarker), std::size_t{2});
        CHECK_EQ(marked_in_messages(parse(bodies[i])), (Places{"3.0"}));
        CHECK_EQ(through_window_marker(bodies[i]), prefix);
        CHECK_EQ(model.requests[i].messages.size(), 5 + 2 * (i - 2));
    }
    CHECK_EQ(occurrences(bodies[4], kThinking), std::size_t{2});

    // Across turns: what turn 2 marked, its marker taken out, is where turn 3's request begins.
    std::string cached_in_turn_2 = through_window_marker(bodies[1]);
    CHECK(!cached_in_turn_2.empty());
    if (!cached_in_turn_2.empty()) {
        cached_in_turn_2.erase(cached_in_turn_2.size() - kMarker.size() - 2, kMarker.size() + 1);  // ,"cache_control":{...}
        CHECK(ends_with(cached_in_turn_2, R"({"type":"text","text":")" + kNarration1 + "\"}"));
        CHECK(starts_with(body, cached_in_turn_2));
    }

    if (print) std::cout << body << '\n';
    return test_result();
}

}  // namespace

int main(int argc, char** argv) {
    const bool print = argc > 1 && std::string(argv[1]) == "--print";
    return run(print);
}
