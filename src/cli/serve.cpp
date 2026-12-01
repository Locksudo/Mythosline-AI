// `engine serve` (BRIEF-S3-05): one session for a front-end, through the API of the design's
// section 15. The front-end sends one JSON message per line on standard input; the engine answers
// with one per line on standard output, each written and flushed as it happens, and standard
// output carries nothing else. A live session runs against the Anthropic backend with play's
// options; with --scripted it runs on a test case's dice and canned replies, with no network and
// no key (D-042). serve turns the session's listener into messages and changes nothing in the
// session. It starts no thread: it handles one message at a time, so a line sent while a turn is
// played waits in the pipe until the turn ends, and nothing cancels a turn.
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include <json.hpp>

#include "cli.hpp"
#include "engine/anthropic_backend.hpp"
#include "engine/dice.hpp"
#include "engine/scripted_backend.hpp"
#include "engine/session.hpp"
#include "engine/store.hpp"
#include "test_case.hpp"

namespace engine::cli {

namespace {

using ojson = nlohmann::ordered_json;  // fields in the order they are set
using Clock = std::chrono::steady_clock;

// The version of the message set: it goes up when a change could break a front-end. Changes to
// the provisional state feed do not count.
constexpr int kProtocol = 1;

const char* const kUnexpected = "the session stopped on an unexpected error";

// ---- Messages ----

// One message on one line: compact, with non-ASCII text written as UTF-8 and any ill-formed UTF-8
// replaced, so that nothing can stop a message; then a line feed, all in one write, flushed at
// once. A JSON string escapes a line feed, so a message never spans two lines.
void send(Output& out, const ojson& message) {
    out.write(message.dump(-1, ' ', false, ojson::error_handler_t::replace) + "\n");
    out.flush();
}

ojson message(const char* type) {
    ojson m = ojson::object();
    m["type"] = type;
    return m;
}

// kind is "bad_message" (one line refused; the session carries on) or "failed" (the session ends).
ojson error_message(const char* kind, const std::string& text) {
    ojson m = message("error");
    m["kind"] = kind;
    m["text"] = text;
    return m;
}

// Calls `f`, and swallows anything it throws: for what is written once writing has already failed.
template <typename F>
void quietly(F f) noexcept {
    try {
        f();
    } catch (...) {  // nothing more can be said
    }
}

// The notice kinds as the API names them (design section 15).
const char* notice_kind(NoticeKind kind) {
    switch (kind) {
        case NoticeKind::Refused:
            return "refused";
        case NoticeKind::CutShort:
            return "cut_short";
        case NoticeKind::ModelUnreachable:
            return "model_unreachable";
        case NoticeKind::TooManyRejected:
            return "too_many_rejected";
        case NoticeKind::TooManyCalls:
            return "too_many_calls";
        case NoticeKind::SummaryFailed:
            return "summary_failed";
        case NoticeKind::BudgetSpent:
            return "budget_spent";
    }
    return "unknown";  // not reached: every kind is named above, and -Wswitch reports one that is not
}

// A value as plain JSON: an integer as a number, a boolean as true or false, text as a string, a
// reference as a string holding its ID, and a list as an array of its elements written the same way.
ojson value_json(const Value& v) {
    if (const auto* i = std::get_if<std::int64_t>(&v.data)) return *i;
    if (const auto* b = std::get_if<bool>(&v.data)) return *b;
    if (const auto* s = std::get_if<std::string>(&v.data)) return *s;
    if (const auto* r = std::get_if<Ref>(&v.data)) return r->id;
    ojson list = ojson::array();
    if (const auto* elements = std::get_if<List>(&v.data)) {
        for (const Value& element : *elements) list.push_back(value_json(element));
    }
    return list;
}

// JSON text the session holds (a call's arguments as the model gave them, a script's result as
// the engine wrote it), sent as JSON with its keys in the order written. Text that is not JSON,
// which the session never holds, is sent as a string.
ojson parsed(const std::string& text) {
    ojson j = ojson::parse(text, nullptr, false);
    if (j.is_discarded()) return text;
    return j;
}

// {"used":…,"ceiling":…,"spent":…}: the tokens the session has used, every call counted and
// across resumes; the ceiling in force, or null; and whether the ceiling is reached.
ojson budget_json(const Session& session) {
    const std::int64_t used = session.tokens_used();
    const std::optional<std::int64_t> ceiling = session.ceiling();
    ojson b = ojson::object();
    b["used"] = used;
    b["ceiling"] = ceiling ? ojson(*ceiling) : ojson(nullptr);
    b["spent"] = ceiling.has_value() && used >= *ceiling;
    return b;
}

ojson ready_message(const Game& game, const Session& session, bool continued) {
    ojson m = message("ready");
    m["protocol"] = kProtocol;
    m["experience"] = game.name;
    m["scene"] = session.scene();
    m["continued"] = continued;
    m["budget"] = budget_json(session);
    m["digest"] = session.store().digest();
    return m;
}

// The provisional state feed (D-043): every value of every entity, by entity ID and value name, in
// the store's order. It is unfiltered, showing secrets too, and stands only until stage four, when
// D-014 replaces or filters it; build nothing else on its shape.
ojson state_message(const Store& store) {
    ojson entities = ojson::object();
    for (const std::string& id : store.ids()) {
        const Entity* entity = store.find(id);
        if (entity == nullptr) continue;
        ojson values = ojson::object();
        for (const auto& [name, value] : entity->values) values[name] = value_json(value);
        entities[id] = std::move(values);
    }
    ojson m = message("state");
    m["entities"] = std::move(entities);
    return m;
}

ojson turn_end_message(const std::string& narration, const Session& session) {
    ojson m = message("turn_end");
    m["narration"] = narration;
    m["budget"] = budget_json(session);
    m["digest"] = session.store().digest();
    return m;
}

// A listener whose members each write their message at once, so the front-end sees the turn as it
// is played. None throws but what writing throws.
TurnListener message_listener(Output& out) {
    TurnListener listener;
    listener.on_summarising = [&out](int turns) {
        ojson m = message("summarising");
        m["turns"] = turns;
        send(out, m);
    };
    listener.on_text = [&out](int reply, std::string_view piece) {
        ojson m = message("text");
        m["reply"] = reply;
        m["text"] = std::string(piece);
        send(out, m);
    };
    listener.on_discard = [&out](int reply) {
        ojson m = message("discard");
        m["reply"] = reply;
        send(out, m);
    };
    listener.on_action = [&out](const AppliedAction& action) {
        ojson rolls = ojson::array();
        for (const RollRecord& roll : action.rolls) {
            ojson r = ojson::object();
            r["sides"] = roll.sides;
            r["tag"] = roll.tag;
            r["dice"] = roll.dice;
            rolls.push_back(std::move(r));
        }
        ojson m = message("action");
        m["name"] = action.name;
        m["args"] = parsed(action.args_json);
        m["result"] = parsed(action.result_json);  // "null" is null
        m["rolls"] = std::move(rolls);
        send(out, m);
    };
    listener.on_operation = [&out](const Op& op, const Value& now) {
        // The provisional state feed (D-043), unfiltered and unstable, as state_message is.
        ojson m = message("change");
        m["entity"] = op.entity;
        m["value"] = op.value;
        m["to"] = value_json(now);
        send(out, m);
    };
    listener.on_notice = [&out](const Notice& notice) {
        ojson m = message("notice");
        m["kind"] = notice_kind(notice.kind);
        m["text"] = notice.text;
        send(out, m);
    };
    return listener;
}

// ---- Reading the front-end's lines ----

bool is_blank(char c) {
    return c == ' ' || c == '\t';
}

// Reads `line` as a turn message. Returns "" with `text` set to the player's line exactly as sent,
// or the reason the line is refused with a bad_message. Fields the engine does not know are ignored.
std::string read_turn(const std::string& line, std::string& text) {
    const ojson j = ojson::parse(line, nullptr, false);  // an empty line and ill-formed UTF-8 are not JSON
    if (j.is_discarded() || !j.is_object()) return "the line is not a JSON object";
    const auto type = j.find("type");
    if (type == j.end() || !type->is_string()) return "the message has no type";
    const std::string& name = type->get_ref<const std::string&>();
    if (name != "turn") return "unknown message type '" + name + "'";
    const auto given = j.find("text");
    if (given == j.end() || !given->is_string()) return "a turn needs 'text', a string";
    text = given->get<std::string>();
    for (char c : text) {
        if (!is_blank(c)) return "";
    }
    return "a turn's text is empty";
}

// ---- Starting ----

// A session that cannot start: the problems, if any, each as format_problem prints it, then the
// reason, on `err`; one failed error holding the reason on `out`; and no ready. Returns 1.
int not_started(Output& out, Output& err, const std::vector<Problem>& problems, const std::string& reason) noexcept {
    quietly([&] {
        for (const Problem& p : problems) err.line(format_problem(p));
        err.line(reason);
        err.flush();
    });
    quietly([&] { send(out, error_message("failed", reason)); });
    return 1;
}

// The test case `path` names: one of the experience's documents whose role is TestCase, at `path`
// made relative to the experience's directory and written with '/'. Null if there is none.
const Document* find_test_case(const CheckedExperience& checked, const std::filesystem::path& experience,
                               const std::filesystem::path& path) {
    std::error_code ec;
    const std::filesystem::path relative = std::filesystem::relative(path, experience, ec);
    if (ec) return nullptr;
    const std::string wanted = relative.generic_string();
    for (const Document& doc : checked.exp.documents) {
        if (doc.role == FileRole::TestCase && doc.path == wanted) return &doc;
    }
    return nullptr;
}

}  // namespace

int serve_session(const Game& game, Session& session, bool continued, Input& in, Output& out,
                  Clock::duration* slowest) {
    send(out, ready_message(game, session, continued));
    send(out, state_message(session.store()));  // the provisional state feed (D-043)

    const TurnListener listener = message_listener(out);
    std::string line;
    while (in.read_line(line)) {  // the end of input ends the session, with nothing more written
        const Clock::time_point start = Clock::now();
        std::string text;
        const std::string refused = read_turn(line, text);
        if (!refused.empty()) {
            send(out, error_message("bad_message", refused));
            continue;
        }

        bool failed = false;
        try {
            // BRIEF-S4-05 names the player.
            const TurnResult turn = session.play_turn(game.players.front(), text, listener);
            send(out, turn_end_message(turn.narration, session));
        } catch (const std::invalid_argument& e) {
            // Text that is not valid UTF-8, which play_turn refuses before it logs or sends
            // anything; the JSON reader has refused such a line already.
            send(out, error_message("bad_message", e.what()));
        } catch (const std::exception& e) {
            // A DiceError when the test case's dice list runs out, a SaveError when the save
            // cannot be written: the session cannot go on.
            send(out, error_message("failed", e.what()));
            failed = true;
        } catch (...) {
            send(out, error_message("failed", kUnexpected));
            failed = true;
        }
        if (slowest != nullptr) {
            const Clock::duration took = Clock::now() - start;
            if (took > *slowest) *slowest = took;
        }
        if (failed) return 1;
    }
    return 0;
}

int run_serve(const ServeOptions& opts, Input& in, Output& out, Output& err) {
    // Declared before the session, so that the game and the backend outlive it (D-013).
    std::optional<CheckedExperience> checked;
    std::optional<ScriptedBackend> scripted;
    std::optional<AnthropicBackend> live;
    std::optional<Session> session;
    bool continued = false;
    try {
        checked.emplace(check_experience(opts.play.experience));
        if (!checked->runnable) return not_started(out, err, checked->problems, "the experience has problems");
        const Game& game = checked->game;

        if (!opts.scripted.empty()) {
            const Document* doc = find_test_case(*checked, opts.play.experience, opts.scripted);
            if (doc == nullptr) {
                return not_started(out, err, {}, "'" + opts.scripted_text + "' is not a test case of the experience");
            }
            std::vector<Problem> problems;
            const TestCase test = read_test_case(*doc, *checked, problems);
            if (!problems.empty()) {
                sort_problems(problems);  // as engine test prints them
                return not_started(out, err, problems, "the test case has problems");
            }
            for (const TestTurn& turn : test.turns) {
                if (turn.resume) {
                    return not_started(out, err, {},
                                       "serve cannot play a test case that continues from its save part way through");
                }
            }

            // As run_test_case makes a session for a test case with no resume: its start scene, its
            // dice, its two budget numbers, and no save.
            SessionOptions session_opts;
            session_opts.start_scene = test.start;
            session_opts.context_tokens = test.budget.context_tokens;
            session_opts.session_tokens = test.budget.session_tokens;
            ScriptedBackend& backend = scripted.emplace();
            session.emplace(game, backend, test.seed ? Dice::seeded(*test.seed) : Dice::from_list(test.dice),
                            session_opts);
            // Every canned reply is queued before the first turn and handed to the model calls as
            // the session makes them, whatever the player types: turn by turn in file order, each
            // turn's summary reply before its model replies, the order engine test hands them over.
            for (const TestTurn& turn : test.turns) {
                if (turn.summary) backend.push(*turn.summary);
                for (const Response& reply : turn.replies) backend.push(reply);
            }
        } else {
            // As run_play: the one environment variable serve reads.
            const char* key = std::getenv("ANTHROPIC_API_KEY");
            if (key == nullptr || *key == '\0') return not_started(out, err, {}, "ANTHROPIC_API_KEY is not set");
            if (!AnthropicBackend::available()) {
                return not_started(out, err, {},
                                   "this build has no Anthropic backend (it was built with ENGINE_ANTHROPIC=OFF)");
            }
            AnthropicConfig config;
            config.api_key = key;
            if (opts.play.model) config.model = *opts.play.model;
            AnthropicBackend& backend = live.emplace(std::move(config));
            session.emplace(open_session(game, backend, opts.play, continued));
        }
    } catch (const std::exception& e) {
        // The experience is not a readable directory, or the session could not be made: a save that
        // cannot be read or created, above all.
        return not_started(out, err, {}, e.what());
    } catch (...) {
        return not_started(out, err, {}, kUnexpected);
    }

    Clock::duration slowest = Clock::duration::zero();
    int code = 1;
    try {
        code = serve_session(checked->game, *session, continued, in, out, &slowest);
    } catch (const std::exception& e) {  // writing a message failed: out of memory, above all
        quietly([&] { send(out, error_message("failed", e.what())); });
    } catch (...) {
        quietly([&] { send(out, error_message("failed", kUnexpected)); });
    }
    // A live session that made a call: its model use, the line play prints, whatever the exit code, so
    // the live check can compare a streamed session's figures with its save. --scripted has no tally.
    if (live && live->usage().calls > 0) {
        quietly([&] {
            err.line(usage_line(live->usage()));
            err.flush();
        });
    }
    // Once ready has been sent, the last thing written to standard error, whatever the exit code.
    if (opts.stats) {
        quietly([&] {
            print_stats(slowest, err);
            err.flush();
        });
    }
    return code;
}

int serve_not_started(Output& out, Output& err, const std::string& reason) noexcept {
    return not_started(out, err, {}, reason);
}

}  // namespace engine::cli
