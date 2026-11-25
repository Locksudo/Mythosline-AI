// Test cases (BRIEF-S1-09) seen from the scripted backend: what each element of `model` becomes
// (its stop reason, and its tool call's ID `call_<turn>_<element>`), and that a test case's `start`
// is the scene its session starts in. Runs from tests/cli, so the experience is fixtures/good.
#include <chrono>
#include <cstddef>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "check.hpp"
#include "cli.hpp"
#include "engine/loader.hpp"
#include "engine/scripted_backend.hpp"
#include "test_case.hpp"

using namespace engine;
using namespace engine::cli;

namespace {

bool contains(const std::string& text, std::string_view part) {
    return text.find(part) != std::string::npos;
}

const Document* find_document(const Experience& exp, std::string_view path) {
    for (const Document& doc : exp.documents) {
        if (doc.path == path) return &doc;
    }
    return nullptr;
}

const TextBlock* text_at(const Response& r, std::size_t i) {
    return i < r.content.size() ? std::get_if<TextBlock>(&r.content[i]) : nullptr;
}

const ToolCall* call_at(const Response& r, std::size_t i) {
    return i < r.content.size() ? std::get_if<ToolCall>(&r.content[i]) : nullptr;
}

// Every element of `model` is one Response: a TextBlock if `text` is given, then a ToolCall
// `call_<turn>_<element>` (both from 1) if `call` is; the stop reason is `stop` if given, otherwise
// ToolUse with a call and Finished without one.
void replies() {
    const CheckedExperience c = check_experience("fixtures/good");
    CHECK(c.runnable);

    const std::string path = "scenes/tests/replies.toml";
    std::vector<Problem> problems;
    Document doc;
    doc.path = path;
    doc.role = FileRole::TestCase;
    doc.root = parse_toml(R"(seed = 0

[[turn]]
player = "One."
model = [
  { call = "action.rouse", args = { character = "character.marcus" } },
  { text = "The blood stirs,", stop = "paused" },
  { text = "No.", stop = "refused" },
]

[[turn]]
player = "Two."
model = [
  { stop = "max_tokens" },
  { text = "So be it.", call = "engine.set_value", args = { entity = "scene.haven", value = "mood", to = "tense" } },
  { text = "Done." },
  { call = "action.rouse", args = { character = "character.marcus" }, stop = "max_tokens" },
]
)",
                           path, problems);
    CHECK(problems.empty());
    const TestCase test = read_test_case(doc, c, problems);
    CHECK(problems.empty());
    CHECK(test.seed.has_value() && *test.seed == 0);  // the least seed there is
    CHECK_EQ(test.turns.size(), 2u);
    if (test.turns.size() != 2) return;
    const std::vector<Response>& one = test.turns[0].replies;
    const std::vector<Response>& two = test.turns[1].replies;
    CHECK_EQ(one.size(), 3u);
    CHECK_EQ(two.size(), 4u);
    if (one.size() != 3 || two.size() != 4) return;

    CHECK_EQ(one[0].content.size(), 1u);
    const ToolCall* rouse = call_at(one[0], 0);
    CHECK(rouse != nullptr);
    if (rouse != nullptr) {
        CHECK_EQ(rouse->id, "call_1_1");
        CHECK_EQ(rouse->name, "action.rouse");
        CHECK_EQ(rouse->args_json, R"({"character":"character.marcus"})");
    }
    CHECK(one[0].stop == StopReason::ToolUse);

    CHECK_EQ(one[1].content.size(), 1u);
    CHECK(text_at(one[1], 0) != nullptr && text_at(one[1], 0)->text == "The blood stirs,");
    CHECK(one[1].stop == StopReason::Paused);

    CHECK_EQ(one[2].content.size(), 1u);
    CHECK(text_at(one[2], 0) != nullptr && text_at(one[2], 0)->text == "No.");
    CHECK(one[2].stop == StopReason::Refused);

    CHECK(two[0].content.empty());
    CHECK(two[0].stop == StopReason::MaxTokens);

    CHECK_EQ(two[1].content.size(), 2u);
    CHECK(text_at(two[1], 0) != nullptr && text_at(two[1], 0)->text == "So be it.");
    const ToolCall* set = call_at(two[1], 1);
    CHECK(set != nullptr);
    if (set != nullptr) {
        CHECK_EQ(set->id, "call_2_2");
        CHECK_EQ(set->name, "engine.set_value");
        CHECK_EQ(set->args_json, R"({"entity":"scene.haven","value":"mood","to":"tense"})");  // keys in file order
    }
    CHECK(two[1].stop == StopReason::ToolUse);

    CHECK_EQ(two[2].content.size(), 1u);
    CHECK(two[2].stop == StopReason::Finished);

    const ToolCall* stopped = call_at(two[3], 0);
    CHECK(stopped != nullptr && stopped->id == "call_2_4");
    CHECK(two[3].stop == StopReason::MaxTokens);  // `stop` wins over the call
}

// The session starts in the test case's `start` if it gives one, otherwise in the experience's
// start scene; every request names that scene in its system text.
void start_scene() {
    const CheckedExperience c = check_experience("fixtures/good");
    CHECK(c.runnable);
    struct Expected {
        const char* path;
        const char* scene;
    };
    const Expected cases[] = {
        {"scenes/tests/haven_mood.toml", "scene.haven"},  // start = "scene.haven"
        {"scenes/tests/gate_guard.toml", "scene.gate"},   // no start: the experience's
    };
    for (const Expected& e : cases) {
        const Document* doc = find_document(c.exp, e.path);
        CHECK(doc != nullptr);
        if (doc == nullptr) continue;
        std::vector<Problem> problems;
        const TestCase test = read_test_case(*doc, c, problems);
        CHECK(problems.empty());

        ScriptedBackend backend;
        std::vector<Problem> failures;
        std::string digest;
        std::chrono::steady_clock::duration slowest = std::chrono::steady_clock::duration::zero();
        run_test_case(c.game, test, doc->path, backend, failures, digest, slowest);
        CHECK(failures.empty());
        CHECK(!digest.empty());
        CHECK(!backend.requests().empty());
        for (const Request& r : backend.requests()) {
            CHECK(!r.messages.empty() && !r.messages[0].blocks.empty() &&
                  std::holds_alternative<TextBlock>(r.messages[0].blocks[0]) &&
                  contains(std::get<TextBlock>(r.messages[0].blocks[0]).text,
                           std::string("## Current scene: ") + e.scene + "\n"));
        }
    }
}

}  // namespace

int main() {
    replies();
    start_scene();
    return test_result();
}
