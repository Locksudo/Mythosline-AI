// Test cases (BRIEF-S1-09) seen from the scripted backend: what each element of `model` becomes
// (its stop reason, and its tool call's ID `call_<turn>_<element>`), and that a test case's `start`
// is the scene its session starts in. Runs from tests/cli, so the experience is fixtures/good.
//
// BRIEF-S2-06's keys, from fixtures/budget: the token counts of a reply, the summary reply pushed
// first, and the save directory of a test case that resumes, made under the system's temporary
// directory and removed whether the test passes or fails.
//
// BRIEF-S4-05's `by`, from fixtures/good (one player character) and fixtures/table (two): the
// player of each turn as read, and as sent to the model.
//
// BRIEF-S6-05's entities made in play, from fixtures/made: [expect] accepts an entity no file has
// when its kind is declared and its name follows the rule for names, and a reference to one; an
// undeclared kind, a badly formed name and an undeclared value are refused; and an expected entity
// that the test case does not make fails it once it has played.
//
// From BRIEF-S6-10 a test case is run with a scripted backend for each role, so the thinker's
// requests are those of `backends.thinker` and a summary call's those of `backends.summary`.
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <variant>
#include <vector>

#include "check.hpp"
#include "cli.hpp"
#include "engine/loader.hpp"
#include "engine/scripted_backend.hpp"
#include "test_case.hpp"

namespace fs = std::filesystem;
using namespace engine;
using namespace engine::cli;

namespace {

using Clock = std::chrono::steady_clock;

bool contains(const std::string& text, std::string_view part) {
    return text.find(part) != std::string::npos;
}

bool starts_with(const std::string& text, std::string_view part) {
    return text.compare(0, part.size(), part) == 0;
}

// The text of the first block of the first message, or "".
std::string first_text(const Request& r) {
    if (r.messages.empty() || r.messages[0].blocks.empty()) return "";
    const auto* text = std::get_if<TextBlock>(&r.messages[0].blocks[0]);
    return text != nullptr ? text->text : "";
}

// The part sent fresh each turn (BRIEF-S6-06): the first block of the user message whose first block
// is a text that begins "## Current scene: ", or "".
std::string fresh_text(const Request& r) {
    for (const Message& m : r.messages) {
        if (m.role != Role::User || m.blocks.empty()) continue;
        const auto* text = std::get_if<TextBlock>(&m.blocks[0]);
        if (text != nullptr && starts_with(text->text, "## Current scene: ")) return text->text;
    }
    return "";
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
// start scene; every request names that scene in the turn's opening block, the first text block of
// its first user message.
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

        ScriptedRoles backends;
        std::vector<Problem> failures;
        std::string digest;
        std::chrono::steady_clock::duration slowest = std::chrono::steady_clock::duration::zero();
        run_test_case(c.game, test, doc->path, backends, failures, digest, slowest);
        CHECK(failures.empty());
        CHECK(!digest.empty());
        CHECK(!backends.thinker.requests().empty());
        for (const Request& r : backends.thinker.requests()) {
            CHECK(starts_with(fresh_text(r), std::string("## Current scene: ") + e.scene + "\n"));
        }
    }
}

// A reply's `input_tokens` and `output_tokens` become its Response's, 0 when left out; a turn's
// `summary` is a reply with no tool call.
void reply_tokens() {
    const CheckedExperience c = check_experience("fixtures/budget");
    CHECK(c.runnable);

    const std::string path = "scenes/tests/tokens.toml";
    std::vector<Problem> problems;
    Document doc;
    doc.path = path;
    doc.role = FileRole::TestCase;
    doc.root = parse_toml(R"(seed = 3
context_tokens = 1000
session_tokens = 9223372036854775807
context_at_most = 0

[[turn]]
player = "One."
model = [
  { text = "Counted.", input_tokens = 2147483647, output_tokens = 12 },
  { text = "Not counted." },
]

[[turn]]
player = "Two."
summary = { text = "So far.", input_tokens = 40, output_tokens = 5, stop = "refused" }
folded = 0
notices = ["One.", "Two."]
model = [ { input_tokens = 7 } ]
)",
                           path, problems);
    CHECK(problems.empty());
    const TestCase test = read_test_case(doc, c, problems);
    CHECK(problems.empty());
    CHECK(test.budget.context_tokens == std::optional<std::int64_t>(1000));
    CHECK(test.budget.session_tokens == std::optional<std::int64_t>(INT64_MAX));
    CHECK(test.context_at_most == std::optional<std::int64_t>(0));
    CHECK_EQ(test.turns.size(), 2u);
    if (test.turns.size() != 2 || test.turns[0].replies.size() != 2 || test.turns[1].replies.size() != 1) return;

    const TestTurn& one = test.turns[0];
    CHECK_EQ(one.replies[0].input_tokens, 2147483647);
    CHECK_EQ(one.replies[0].output_tokens, 12);
    CHECK_EQ(one.replies[1].input_tokens, 0);
    CHECK_EQ(one.replies[1].output_tokens, 0);
    CHECK(!one.summary.has_value());
    CHECK(!one.folded.has_value());
    CHECK(!one.notices.has_value());
    CHECK(!one.budget_spent);
    CHECK(!one.resume.has_value());

    const TestTurn& two = test.turns[1];
    CHECK(two.summary.has_value());
    if (two.summary) {
        CHECK_EQ(two.summary->content.size(), 1u);
        CHECK(text_at(*two.summary, 0) != nullptr && text_at(*two.summary, 0)->text == "So far.");
        CHECK(two.summary->stop == StopReason::Refused);
        CHECK_EQ(two.summary->input_tokens, 40);
        CHECK_EQ(two.summary->output_tokens, 5);
    }
    CHECK(two.folded == std::optional<int>(0));
    CHECK(two.notices == std::optional<std::vector<std::string>>(std::vector<std::string>{"One.", "Two."}));
    CHECK(two.replies[0].content.empty());
    CHECK_EQ(two.replies[0].input_tokens, 7);
    CHECK_EQ(two.replies[0].output_tokens, 0);

    // What the scripted backend hands back is what was pushed.
    ScriptedBackend backend;
    backend.push(one.replies[0]);
    const Response back = backend.complete(Request{}, {});
    CHECK_EQ(back.input_tokens, 2147483647);
    CHECK_EQ(back.output_tokens, 12);
}

// Runs the test case at `path` of the checked experience `c` with fresh scripted backends.
std::vector<Problem> run(const CheckedExperience& c, std::string_view path, ScriptedRoles& backends) {
    std::vector<Problem> failures;
    const Document* doc = find_document(c.exp, path);
    CHECK(doc != nullptr);
    if (doc == nullptr) return failures;
    std::vector<Problem> problems;
    const TestCase test = read_test_case(*doc, c, problems);
    CHECK(problems.empty());
    std::string digest;
    Clock::duration slowest = Clock::duration::zero();
    run_test_case(c.game, test, doc->path, backends, failures, digest, slowest);
    return failures;
}

// fold.toml: its fourth turn's summary reply answers the summary call, the request made with the
// summary call's limit and the fold's instructions; the turn's own call then follows.
void summary_first() {
    const CheckedExperience c = check_experience("fixtures/budget");
    CHECK(c.runnable);
    ScriptedRoles backends;
    const std::vector<Problem> failures = run(c, "scenes/tests/fold.toml", backends);
    CHECK(failures.empty());
    const std::vector<Request>& summaries = backends.summary.requests();
    CHECK_EQ(summaries.size(), 1u);
    if (summaries.size() == 1) {
        CHECK_EQ(summaries[0].max_tokens, 1024);
        CHECK(starts_with(first_text(summaries[0]), "Fold the turns below into the story so far."));
    }
    const std::vector<Request>& requests = backends.thinker.requests();
    CHECK_EQ(requests.size(), 5u);  // three turns, the fourth turn and the fifth
    if (requests.size() != 5) return;
    for (std::size_t i = 0; i < requests.size(); ++i) {
        CHECK_EQ(requests[i].max_tokens, 16000);
        CHECK(!starts_with(first_text(requests[i]), "Fold the turns below into the story so far."));
    }
    // The turn after the summary call sends the summary its reply gave.
    CHECK(contains(fresh_text(requests[3]),
                   "You came into the long hall, where candles gutter and the portraits all look towards the far door."));
}

// Points std::filesystem::temp_directory_path() at `dir` for the rest of this process.
void set_temp_directory(const fs::path& dir) {
#ifdef _WIN32
    _putenv_s("TMP", dir.string().c_str());
    _putenv_s("TEMP", dir.string().c_str());
#else
    setenv("TMPDIR", dir.c_str(), 1);
#endif
}

bool is_empty_directory(const fs::path& dir) {
    std::error_code ec;
    return fs::is_directory(dir, ec) && fs::is_empty(dir, ec) && !ec;
}

// A test case that resumes is played with a save in a new directory under the temporary
// directory, removed when it passes and when a failure stops it after the resume. A temporary
// directory that does not exist fails the test at line 1, column 1, and plays nothing.
void save_directory() {
    const CheckedExperience c = check_experience("fixtures/budget");
    CHECK(c.runnable);
    const fs::path temp = fs::absolute(fs::path(CLI_TEST_TMP) / "temp");
    std::error_code ignored;
    fs::remove_all(temp, ignored);
    fs::create_directories(temp);
    set_temp_directory(temp);
    std::error_code ec;
    const fs::path now = fs::temp_directory_path(ec);
    CHECK(!ec && fs::equivalent(now, temp, ec) && !ec);  // else the checks below prove nothing

    {
        ScriptedRoles backends;
        const std::vector<Problem> failures = run(c, "scenes/tests/resume.toml", backends);
        CHECK(failures.empty());
        for (const Problem& f : failures) std::cerr << "    " << format_problem(f) << '\n';
        // The fifth turn made none, the sixth two, each fold one.
        CHECK_EQ(backends.thinker.requests().size() + backends.summary.requests().size(), 9u);
        CHECK(is_empty_directory(temp));
    }
    {
        ScriptedRoles backends;
        const std::vector<Problem> failures = run(c, "failing/tests/h_stops_after_resume.toml", backends);
        CHECK_EQ(failures.size(), 1u);
        if (failures.size() == 1) {
            CHECK_EQ(format_problem(failures[0]),
                     "failing/tests/h_stops_after_resume.toml:13:1: turn 2: the engine asked the model for more "
                     "replies than the test gives");
        }
        CHECK(is_empty_directory(temp));
    }
    {
        set_temp_directory(temp / "missing");
        ScriptedRoles backends;
        const std::vector<Problem> failures = run(c, "scenes/tests/resume.toml", backends);
        CHECK_EQ(failures.size(), 1u);
        if (failures.size() == 1) {
            CHECK_EQ(failures[0].pos.file, "scenes/tests/resume.toml");
            CHECK_EQ(failures[0].pos.line, 1);
            CHECK_EQ(failures[0].pos.column, 1);
            CHECK(starts_with(failures[0].message, "could not make a save directory for the test: "));
            CHECK(failures[0].message.size() > std::string("could not make a save directory for the test: ").size());
        }
        CHECK(backends.thinker.requests().empty());
        CHECK(!fs::exists(temp / "missing"));
        // A test case that does not resume needs no save directory, so it still runs.
        CHECK(run(c, "scenes/tests/fold.toml", backends).empty());
    }
    set_temp_directory(temp);
}

// `text`, read into `doc` as the test case `path` of the checked experience `c`; its problems in
// `problems`. The TestCase points into `doc`'s tree (its turns' `results`), so the caller keeps
// `doc` for as long as it uses the TestCase.
TestCase read_inline(const CheckedExperience& c, const std::string& path, const char* text, Document& doc,
                     std::vector<Problem>& problems) {
    doc.path = path;
    doc.role = FileRole::TestCase;
    doc.root = parse_toml(text, path, problems);
    CHECK(problems.empty());
    return read_test_case(doc, c, problems);
}

// The text of the last text block of the last user message of `r`, or "".
std::string last_user_text(const Request& r) {
    for (auto m = r.messages.rbegin(); m != r.messages.rend(); ++m) {
        if (m->role != Role::User) continue;
        for (auto b = m->blocks.rbegin(); b != m->blocks.rend(); ++b) {
            if (const auto* text = std::get_if<TextBlock>(&*b)) return text->text;
        }
        return "";
    }
    return "";
}

// The player of each turn (BRIEF-S4-05): with one player character, a turn's `by` may be left out
// and is then that one; with two, every turn names its player, and a turn by someone else, or by no
// one, is a problem. A run plays each turn as its `by`, so a group's request sends the new line
// after its player's ID.
void turn_player() {
    const CheckedExperience good = check_experience("fixtures/good");
    CHECK(good.runnable);
    CHECK(good.game.players == std::vector<std::string>{"character.guard"});
    {
        std::vector<Problem> problems;
        Document doc;
        const TestCase test = read_inline(good, "scenes/tests/by.toml", R"(seed = 0

[[turn]]
player = "One."
model = [ { text = "A." } ]

[[turn]]
by = "character.guard"
player = "Two."
model = [ { text = "B." } ]
)",
                                          doc, problems);
        CHECK(problems.empty());
        CHECK_EQ(test.turns.size(), 2u);
        if (test.turns.size() == 2) {
            CHECK_EQ(test.turns[0].by, "character.guard");
            // Left out: the turn's table.
            CHECK_EQ(test.turns[0].by_pos.line, test.turns[0].pos.line);
            CHECK_EQ(test.turns[0].by_pos.column, test.turns[0].pos.column);
            CHECK_EQ(test.turns[1].by, "character.guard");
            CHECK_EQ(test.turns[1].by_pos.line, 8);  // its key
            CHECK_EQ(test.turns[1].by_pos.column, 1);
        }
    }
    {
        std::vector<Problem> problems;
        Document doc;
        read_inline(good, "scenes/tests/by.toml", R"(seed = 0

[[turn]]
by = "character.marcus"
player = "One."
model = [ { text = "A." } ]
)",
                    doc, problems);
        CHECK_EQ(problems.size(), 1u);
        if (problems.size() == 1) {
            CHECK_EQ(format_problem(problems[0]),
                     "scenes/tests/by.toml:4:6: 'character.marcus' is not a player character of this experience");
        }
    }

    const CheckedExperience table = check_experience("fixtures/table");
    CHECK(table.runnable);
    CHECK(table.game.players == (std::vector<std::string>{"character.wren", "character.ash"}));
    {
        std::vector<Problem> problems;
        Document doc;
        const TestCase test = read_inline(table, "scenes/tests/by.toml", R"(seed = 0

[[turn]]
by = "character.ash"
player = "One."
model = [ { text = "A." } ]

[[turn]]
player = "Two."
model = [ { text = "B." } ]
)",
                                          doc, problems);
        CHECK_EQ(problems.size(), 1u);
        if (problems.size() == 1) {
            CHECK_EQ(format_problem(problems[0]),
                     "scenes/tests/by.toml:8:1: missing key 'by': every turn of an experience with more than one "
                     "player character names its player");
        }
        CHECK(!test.turns.empty() && test.turns[0].by == "character.ash");
    }
    {
        std::vector<Problem> problems;
        const std::string path = "scenes/tests/by.toml";
        Document doc;
        const TestCase test = read_inline(table, path, R"(seed = 0

[[turn]]
by = "character.wren"
player = "I knock."
model = [ { call = "engine.narrate", args = { beat = "Nothing stirs." } } ]
narrator = "Nothing stirs."

[[turn]]
by = "character.ash"
player = "I listen."
model = [ { call = "engine.narrate", args = { beat = "Rain, and nothing else." } } ]
narrator = "Rain, and nothing else."
)",
                                          doc, problems);
        CHECK(problems.empty());
        ScriptedRoles backends;
        std::vector<Problem> failures;
        std::string digest;
        Clock::duration slowest = Clock::duration::zero();
        run_test_case(table.game, test, path, backends, failures, digest, slowest);
        CHECK(failures.empty());
        for (const Problem& f : failures) std::cerr << "    " << format_problem(f) << '\n';
        const std::vector<Request>& requests = backends.thinker.requests();
        CHECK_EQ(requests.size(), 2u);
        if (requests.size() == 2) {
            CHECK_EQ(last_user_text(requests[0]), "character.wren: I knock.");
            CHECK(starts_with(last_user_text(requests[1]), "character.ash: "));
            CHECK_EQ(last_user_text(requests[1]), "character.ash: I listen.");
        }
    }
}

// [expect] naming entities made in play (BRIEF-S6-05, choice 5), read from fixtures/made, whose
// kinds include person (creatable) and promise (made by action.swear), and whose only character
// kind is character.
void made_entities() {
    const CheckedExperience made = check_experience("fixtures/made");
    CHECK(made.runnable);
    const std::string path = "scenes/tests/made.toml";
    // Accepted: a person and a promise no file has, of declared kinds with good names, and a
    // reference to a made entity in a list.
    {
        std::vector<Problem> problems;
        Document doc;
        const TestCase test = read_inline(made, path, R"(dice = []

[[turn]]
by = "character.wren"
player = "One."
model = [ { text = "A." } ]

[expect]
"person.ilse.epithet" = "the archivist"
"promise.oath.witnesses" = ["character.wren", "person.ilse"]
"promise.oath.owed_to" = "person.ilse"
)",
                                          doc, problems);
        CHECK(problems.empty());
        for (const Problem& p : problems) std::cerr << "    " << format_problem(p) << '\n';
        CHECK_EQ(test.expect.size(), 3u);
        if (test.expect.size() == 3) {
            CHECK_EQ(test.expect[0].entity, "person.ilse");
            CHECK_EQ(test.expect[0].value, "epithet");
            CHECK_EQ(test.expect[1].entity, "promise.oath");
            CHECK_EQ(test.expect[2].value, "owed_to");
        }
    }
    // Refused: an undeclared kind as now, a badly formed name with the rule for names, a value the
    // kind does not declare as now; and references of an undeclared kind or with a bad name.
    {
        std::vector<Problem> problems;
        Document doc;
        read_inline(made, path, R"(dice = []

[[turn]]
by = "character.wren"
player = "One."
model = [ { text = "A." } ]

[expect]
"spirit.ilse.epithet" = "a ghost"
"person.Ilse.epithet" = "the archivist"
"person.9lives.epithet" = "a cat"
"person.ilse.mood" = "wary"
"promise.oath.owed_to" = "spirit.ilse"
"promise.oath.witnesses" = ["person.Ilse"]
)",
                    doc, problems);
        const std::vector<std::string> want = {
            "scenes/tests/made.toml:9:1: unknown entity 'spirit.ilse'",
            "scenes/tests/made.toml:10:1: names must use lower-case letters, digits and underscores, starting with "
            "a letter: 'Ilse'",
            "scenes/tests/made.toml:11:1: names must use lower-case letters, digits and underscores, starting with "
            "a letter: '9lives'",
            "scenes/tests/made.toml:12:1: 'mood' is not a value of kind 'person'",
            "scenes/tests/made.toml:13:26: unknown reference 'spirit.ilse'",
            "scenes/tests/made.toml:14:29: unknown reference 'person.Ilse'",
        };
        CHECK_EQ(problems.size(), want.size());
        for (std::size_t i = 0; i < problems.size() && i < want.size(); ++i) {
            CHECK_EQ(format_problem(problems[i]), want[i]);
        }
    }
    // Played: an expected value of an entity the store does not hold fails the test case, named as
    // not made; an expected value of one it made is compared as any other.
    {
        std::vector<Problem> problems;
        Document doc;
        const TestCase test = read_inline(made, path, R"(dice = []

[[turn]]
by = "character.wren"
player = "One."
model = [
  { call = "engine.create", args = { kind = "person", name = "ilse", values = { epithet = "the archivist" } } },
  { call = "engine.narrate", args = { beat = "A." } },
]
narrator = "A."

[expect]
"person.ilse.epithet" = "the archivist"
"person.ilse.attitude" = 0
"person.vane.epithet" = "the doorman"
"promise.oath.owed_to" = "person.ilse"
)",
                                          doc, problems);
        CHECK(problems.empty());
        ScriptedRoles backends;
        std::vector<Problem> failures;
        std::string digest;
        Clock::duration slowest = Clock::duration::zero();
        run_test_case(made.game, test, path, backends, failures, digest, slowest);
        const std::vector<std::string> want = {
            "scenes/tests/made.toml:15:1: expected person.vane.epithet = \"the doorman\", but person.vane was not made",
            "scenes/tests/made.toml:16:1: expected promise.oath.owed_to = person.ilse, but promise.oath was not made",
        };
        CHECK_EQ(failures.size(), want.size());
        for (std::size_t i = 0; i < failures.size() && i < want.size(); ++i) {
            CHECK_EQ(format_problem(failures[i]), want[i]);
        }
    }
}

}  // namespace

int main() {
    replies();
    start_scene();
    reply_tokens();
    summary_first();
    save_directory();
    turn_player();
    made_entities();
    std::error_code ignored;
    fs::remove_all(CLI_TEST_TMP, ignored);
    return test_result();
}
