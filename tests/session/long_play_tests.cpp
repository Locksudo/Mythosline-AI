// A long session over many entities (BRIEF-S6-06, test 6; design section 14): the fixture with 200
// further people, written by the test into a copy of it, each with an epithet, so that the index is
// long; 60 turns that move between the two scenes, make an entity every third turn, look one up
// every fourth, and fold, at a context budget of 8,220 tokens, with a model that reports what it is
// sent as the engine measures text. Every turn's estimate is within the budget, and the session folds.
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>
#include <variant>
#include <vector>

#include "look.hpp"
#include "engine/loader.hpp"

using namespace made_test;

namespace {

constexpr std::int64_t kBudget = 8220;
constexpr int kTurns = 60;
constexpr int kPeople = 200;
const std::string kFoldStart = "Fold the turns below into the story so far.";

// The engine's cautious estimate of a text: its bytes divided by 3, rounded up.
std::int64_t est(const std::string& text) {
    return static_cast<std::int64_t>((text.size() + 2) / 3);
}

// What a request holds, measured as the engine measures text: the system text, every block of every
// message (a call's name and arguments, a result's content), and 50 for each tool with its name,
// description and input schema.
std::int64_t measured(const Request& r) {
    std::int64_t total = est(r.system);
    for (const Message& m : r.messages) {
        for (const Block& block : m.blocks) {
            if (const auto* t = std::get_if<TextBlock>(&block)) total += est(t->text);
            if (const auto* c = std::get_if<ToolCall>(&block)) total += est(c->name) + est(c->args_json);
            if (const auto* res = std::get_if<ToolResult>(&block)) total += est(res->content);
        }
    }
    for (const ToolDef& tool : r.tools) total += 50 + est(tool.name) + est(tool.description) + est(tool.input_schema);
    return total;
}

bool is_fold(const Request& r) {
    if (r.messages.size() != 1 || r.messages[0].blocks.size() != 1) return false;
    const auto* t = std::get_if<TextBlock>(&r.messages[0].blocks[0]);
    return t != nullptr && starts_with(t->text, kFoldStart);
}

// The scripted replies, each reporting the request it answers as its input and its own text and
// calls as its output, as a provider would; it writes each summary itself.
class MeasuredBackend : public ModelBackend {
public:
    ScriptedBackend scripted;
    int summaries = 0;
    std::int64_t largest = 0;  // the largest request any call was sent, as measured

    Response complete(const Request& req, const TextFunction& on_text) override {
        Response r;
        if (is_fold(req)) {
            ++summaries;
            r = say("Wren and Ash waited at Elysium and in the Prince's court, and met many faces; this is summary " +
                    std::to_string(summaries) + ".");
        } else {
            r = scripted.complete(req, on_text);
        }
        std::int64_t out = 0;
        for (const Block& block : r.content) {
            if (const auto* t = std::get_if<TextBlock>(&block)) out += est(t->text);
            if (const auto* c = std::get_if<ToolCall>(&block)) out += est(c->name) + est(c->args_json);
        }
        const std::int64_t in = measured(req);
        if (in > largest) largest = in;
        r.input_tokens = static_cast<int>(in);
        r.output_tokens = static_cast<int>(out);
        return r;
    }
};

std::string number(int n) {
    std::string s = std::to_string(n);
    while (s.size() < 3) s = "0" + s;
    return s;
}

// The fixture copied to `to`, with persons/p001.toml to persons/p200.toml beside it. The epithets are
// short: the fixture's system text, tools and cards already come to about 5,900 tokens as the engine
// measures, and 200 index lines of "- person.p001: petitioner 1" add about 1,900, which leaves room
// for a window of two turns and the entities made below. An epithet of 30 letters would put the
// first call past the budget before any turn was played.
void write_copy(const fs::path& to) {
    std::error_code ec;
    fs::copy(fs::path("fixtures") / "made", to, fs::copy_options::recursive, ec);
    CHECK(!ec);
    fs::create_directories(to / "persons");
    for (int n = 1; n <= kPeople; ++n) {
        write_bytes(to / "persons" / ("p" + number(n) + ".toml"),
                    "epithet = \"petitioner " + std::to_string(n) + "\"\n");
    }
}

// The replies of turn `n`: every fifth turn moves to the other scene, every third makes someone, and
// every fourth looks one of the 200 up by ID; then a paragraph of narration, handed over through
// engine.narrate and written by the narrator.
void push_turn(ScriptedBackend& model, ScriptedBackend& narrator, int n) {
    std::vector<ToolCall> calls;
    if (n % 5 == 0) {
        const std::string to = (n / 5) % 2 == 1 ? "scene.court" : "scene.elysium_gate";
        calls.push_back(call("move" + std::to_string(n), "action.move", R"({"to":")" + to + R"("})"));
    }
    if (n % 3 == 0) {
        calls.push_back(call("make" + std::to_string(n), "engine.create",
                             create_args("person", "made_" + number(n),
                                         R"({"epithet":"someone met in turn )" + std::to_string(n) + R"("})")));
    }
    if (n % 4 == 0) {
        calls.push_back(call("look" + std::to_string(n), "engine.look", look_id("person.p" + number(n * 3))));
    }
    if (!calls.empty()) model.push(ask(calls));
    push_narration(model, narrator, "Turn " + std::to_string(n) + ": the night goes on, and petitioners come and go.");
}

void a_long_session_with_many_entities() {
    TempDir tmp("long_play");
    const fs::path copy = tmp / "made";
    write_copy(copy);
    const Experience exp = load_experience(copy);
    std::vector<Problem> problems;
    const Game game = build_game(exp, problems);
    for (const Problem& p : problems) std::cerr << "    " << format_problem(p) << '\n';
    CHECK(problems.empty());
    CHECK_EQ(game.entities.size(), std::size_t{14 + kPeople});
    if (!problems.empty()) return;

    MeasuredBackend model;
    ScriptedBackend narrator;
    SessionOptions opts;
    opts.context_tokens = kBudget;
    Session session(game, ModelRoles{&model, &narrator, &model}, Dice::seeded(kSeed), opts);
    int folds = 0;
    std::int64_t most = 0;
    std::int64_t first = 0;
    std::string after_folds;  // the estimate of each turn that folded
    for (int n = 1; n <= kTurns; ++n) {
        push_turn(model.scripted, narrator, n);
        const TurnResult turn = session.play_turn(n % 2 == 1 ? kWren : kAsh, "Turn " + std::to_string(n) + ": we wait.");
        CHECK(turn.context_estimate <= kBudget);
        if (turn.context_estimate > kBudget) std::cerr << "    turn " << n << ": " << turn.context_estimate << '\n';
        CHECK(turn.notices.empty());
        CHECK_EQ(turn.rejected_calls, 0);
        if (turn.folded_turns > 0) {
            ++folds;
            after_folds += " " + std::to_string(turn.context_estimate);
        }
        if (turn.context_estimate > most) most = turn.context_estimate;
        if (n == 1) first = turn.context_estimate;
    }
    std::cerr << "    " << folds << " folds; the first estimate " << first << ", the largest " << most << ", the largest request measured "
              << model.largest << " of " << kBudget << "; after each fold:" << after_folds << "\n";
    CHECK(folds >= 1);
    CHECK_EQ(model.summaries, folds);
    CHECK_EQ(model.scripted.remaining(), std::size_t{0});
    CHECK_EQ(narrator.remaining(), std::size_t{0});
    // 20 people were made, and the scene ended where the twelfth move took it.
    CHECK_EQ(session.store().ids().size(), std::size_t{14 + kPeople + kTurns / 3});
    CHECK_EQ(session.scene(), std::string("scene.elysium_gate"));
}

}  // namespace

int main() {
    run("a_long_session_with_many_entities", a_long_session_with_many_entities);
    return test_result();
}
