// The session and turn loop (BRIEF-S1-08): starting and resuming a session, and playing a turn.
#include "engine/session.hpp"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "session_detail.hpp"

namespace engine {

namespace fs = std::filesystem;
using namespace session_detail;

namespace {

const char* const kSceneKind = "scene";

const char* const kUnreachable = "The Storyteller could not be reached: ";
const char* const kRefused = "The Storyteller could not continue this turn.";
const char* const kCutShort = "The Storyteller's reply was cut short.";
const char* const kTooManyRefused = "Too many of the Storyteller's requests were refused; the turn has ended.";
const char* const kTooManyCalls = "The Storyteller made too many requests in one turn; the turn has ended.";
const char* const kNoNarration = "(no narration)";

std::string in_quotes(std::string_view s) {
    return "'" + std::string(s) + "'";
}

std::string joined(const std::vector<std::string>& items, const char* separator) {
    std::string out;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (i > 0) out += separator;
        out += items[i];
    }
    return out;
}

bool is_scene(const Store& store, const std::string& id) {
    const Entity* e = store.find(id);
    return e != nullptr && e->kind == kSceneKind;
}

// Limits that would end every turn with a notice that is not true ("too many requests" before the
// first call, "too many refused" with none refused) are refused instead.
void check_options(const SessionOptions& opts) {
    if (opts.max_tokens < 1) {
        throw std::invalid_argument("max_tokens must be at least 1, not " + std::to_string(opts.max_tokens));
    }
    if (opts.retry_limit < 0) {
        throw std::invalid_argument("retry_limit must be at least 0, not " + std::to_string(opts.retry_limit));
    }
    if (opts.max_model_calls < 1) {
        throw std::invalid_argument("max_model_calls must be at least 1, not " + std::to_string(opts.max_model_calls));
    }
}

Store initial_store(const Game& game) {
    Store store(game.schema);
    for (const Entity& e : game.entities) {
        const std::string reason = store.insert(e);
        if (!reason.empty()) {
            throw std::logic_error("the game's entity " + in_quotes(e.id) + " was refused: " + reason);
        }
    }
    return store;
}

Snapshot snapshot_of(const Store& store, const Dice& dice, std::size_t log_position) {
    Snapshot s;
    s.log_position = log_position;
    s.rng = dice.rng_state();
    for (const std::string& id : store.ids()) {
        if (const Entity* e = store.find(id)) s.entities.emplace(id, *e);
    }
    return s;
}

LogRecord text_record(RecordType type, std::string text) {
    LogRecord r;
    r.type = type;
    r.text = std::move(text);
    return r;
}

LogRecord op_record(const Op& op) {
    LogRecord r;
    r.type = RecordType::Op;
    r.op = op;
    return r;
}

LogRecord roll_record(const RollRecord& roll) {
    LogRecord r;
    r.type = RecordType::Roll;
    r.count = roll.count;
    r.sides = roll.sides;
    r.tag = roll.tag;
    r.dice = roll.dice;
    return r;
}

Message text_message(Role role, std::string text) {
    Message m;
    m.role = role;
    m.blocks.emplace_back(TextBlock{std::move(text)});
    return m;
}

// The reply's text blocks, in order, with nothing between them.
std::string text_of(const Response& reply) {
    std::string out;
    for (const Block& block : reply.content) {
        if (const auto* text = std::get_if<TextBlock>(&block)) out += text->text;
    }
    return out;
}

bool has_tool_call(const Response& reply) {
    for (const Block& block : reply.content) {
        if (std::holds_alternative<ToolCall>(block)) return true;
    }
    return false;
}

std::string dice_text(const std::vector<int>& dice) {
    std::string out = "[";
    for (std::size_t i = 0; i < dice.size(); ++i) {
        if (i > 0) out += ", ";
        out += std::to_string(dice[i]);
    }
    return out + "]";
}

// What one tool call may touch.
struct CallContext {
    const Game& game;
    Store& store;
    Dice& dice;
    ScriptHost& scripts;
    SaveWriter* save;        // null when not saving
    bool set_value_offered;  // engine.set_value is among the tools
};

// The first operation that holds text that is not valid UTF-8, or null.
const Op* first_invalid_text(const std::vector<Op>& ops) {
    for (const Op& op : ops) {
        if (!is_valid_utf8(op.arg)) return &op;
    }
    return nullptr;
}

// Handles one tool call, logging what it did, and counts it in `turn`.
ToolResult handle_call(CallContext& c, const ToolCall& call, TurnResult& turn) {
    ToolResult result;
    result.call_id = call.id;
    const auto reject = [&](const std::string& reason) {
        result.content = rejection_json(reason);
        result.is_error = true;
        ++turn.rejected_calls;
        return result;
    };

    if (c.set_value_offered && call.name == kSetValue) {
        Op op;
        std::string reason = read_set_value(call.args_json, c.store, op);
        if (reason.empty()) reason = c.store.apply(op);
        if (!reason.empty()) return reject(reason);
        if (c.save != nullptr) c.save->append(op_record(op));
        result.content = set_value_json();
        ++turn.applied_calls;
        return result;
    }

    const auto found = c.game.actions.find(call.name);
    if (found == c.game.actions.end()) return reject("unknown action " + in_quotes(call.name));
    const ActionDecl& action = found->second;
    std::map<std::string, Value> args;
    const std::string reason = read_action_args(action, call.args_json, c.store, args);
    if (!reason.empty()) return reject(reason);

    // The store before the run, in case the script writes text a save could not hold: a script can
    // cut a UTF-8 character in half (string.sub on a name), and the store accepts any bytes.
    Store before = c.store;
    ActionOutcome outcome = c.scripts.run(action.script, args, c.store, c.dice);  // may throw DiceError
    for (RollRecord& roll : outcome.rolls) roll.tag = to_valid_utf8(roll.tag);
    if (outcome.ok) {
        if (const Op* bad = first_invalid_text(outcome.ops)) {
            outcome.ok = false;
            outcome.error = bad->entity + "." + bad->value + ": the script wrote text that is not valid UTF-8";
            outcome.ops.clear();
            outcome.result_json.clear();
            c.store = std::move(before);
        }
    }

    if (c.save != nullptr) {
        // Every die drawn is logged, even for a failed run, so a resume draws the same dice after it.
        for (const RollRecord& roll : outcome.rolls) c.save->append(roll_record(roll));
        if (outcome.ok) {
            for (const Op& op : outcome.ops) c.save->append(op_record(op));
        }
    }
    result.content = outcome_json(outcome);
    if (outcome.ok) {
        ++turn.applied_calls;
    } else {
        result.is_error = true;
        ++turn.rejected_calls;
    }
    return result;
}

[[noreturn]] void does_not_replay(std::size_t line, const std::string& reason) {
    throw SaveError("the save does not replay: log line " + std::to_string(line) + ": " + reason);
}

[[noreturn]] void snapshot_unusable(const std::string& reason) {
    throw SaveError("the save's snapshot cannot be used: " + reason);
}

}  // namespace

std::vector<Problem> load_scripts(const Game& game, ScriptHost& host) {
    std::vector<Problem> problems;
    std::map<std::string, bool> loaded;  // script path -> whether it loaded cleanly
    for (const auto& [id, action] : game.actions) {
        auto done = loaded.find(action.script);
        if (done == loaded.end()) {
            const auto source = game.scripts.find(action.script);
            if (source == game.scripts.end()) {
                // build_game has already reported "no such script" for this action.
                loaded.emplace(action.script, false);
                continue;
            }
            std::vector<Problem> found = host.load(action.script, source->second);
            done = loaded.emplace(action.script, found.empty()).first;
            problems.insert(problems.end(), found.begin(), found.end());
        }
        if (!done->second) continue;  // its load problem is the one reported

        std::vector<std::string> script = host.run_params(action.script);
        std::sort(script.begin(), script.end());
        script.erase(std::unique(script.begin(), script.end()), script.end());
        std::vector<std::string> declared;
        for (const auto& [name, decl] : action.params) declared.push_back(name);  // sorted: a map
        if (script != declared) {
            problems.push_back(Problem{action.pos, "script parameters (" + joined(script, ", ") +
                                                       ") do not match the action's parameters (" +
                                                       joined(declared, ", ") + ")"});
        }
    }
    sort_problems(problems);
    return problems;
}

Session::Session(const Game& game, ModelBackend& model, SessionOptions opts, Store store, Dice dice)
    : game_(&game), model_(&model), opts_(std::move(opts)), store_(std::move(store)), dice_(std::move(dice)) {
    check_options(opts_);
    const std::vector<Problem> problems = load_scripts(game, scripts_);
    if (!problems.empty()) {
        std::string message = "the game's scripts do not load:";
        for (const Problem& p : problems) message += "\n" + format_problem(p);
        throw std::runtime_error(message);
    }
}

Session::Session(const Game& game, ModelBackend& model, Dice dice, SessionOptions opts, const fs::path& save_dir)
    : Session(game, model, std::move(opts), initial_store(game), std::move(dice)) {
    scene_ = opts_.start_scene.empty() ? game.start_scene : opts_.start_scene;
    if (!is_scene(store_, scene_)) {
        throw std::invalid_argument("the start scene " + in_quotes(scene_) + " is not a scene in this game");
    }
    if (!save_dir.empty()) {
        if (dice_.is_list()) {
            throw std::invalid_argument("a session can be saved only with seeded dice, not a dice list");
        }
        const SaveHeader header{1, game.name, game.content_hash, scene_};
        save_.emplace(SaveWriter::create(save_dir, header, snapshot_of(store_, dice_, 0)));
    }
}

Session Session::resume(const Game& game, ModelBackend& model, const fs::path& save_dir, SessionOptions opts) {
    LoadedSave saved = load_save(save_dir);
    if (saved.header.content_hash != game.content_hash) {
        throw SaveError("the experience has changed since this save was made (save " + saved.header.content_hash +
                        ", experience " + game.content_hash + ")");
    }

    Store store(game.schema);
    for (auto& [id, entity] : saved.snapshot.entities) {
        const std::string reason = store.insert(std::move(entity));
        if (!reason.empty()) snapshot_unusable("entity " + in_quotes(id) + ": " + reason);
    }
    // Store::insert does not check references, as entities arrive one at a time.
    const std::function<bool(std::string_view)> exists = [&store](std::string_view id) {
        return store.find(id) != nullptr;
    };
    for (const std::string& id : store.ids()) {
        const Entity& e = *store.find(id);
        for (const auto& [name, value] : e.values) {
            const ValueDecl* decl = store.schema().find(e.kind, name);
            const std::string reason = decl != nullptr ? check_value(*decl, value, exists) : std::string();
            if (!reason.empty()) snapshot_unusable("entity " + in_quotes(id) + ": " + name + ": " + reason);
        }
    }

    std::optional<Dice> rebuilt;
    try {
        rebuilt.emplace(Dice::from_state(saved.snapshot.rng));
    } catch (const DiceError& e) {
        throw SaveError(std::string("the save's dice state cannot be used: ") + e.what());
    }
    Dice& dice = *rebuilt;

    const std::vector<LogRecord>& records = saved.records;
    for (std::size_t i = saved.snapshot.log_position; i < records.size(); ++i) {
        const LogRecord& r = records[i];
        if (r.type == RecordType::Op) {
            const std::string reason = store.apply(r.op);
            if (!reason.empty()) does_not_replay(i + 1, reason);
        } else if (r.type == RecordType::Roll) {
            std::vector<int> drawn;
            try {
                drawn = dice.roll(r.count, r.sides);
            } catch (const DiceError& e) {
                does_not_replay(i + 1, e.what());
            }
            if (drawn != r.dice) {
                does_not_replay(i + 1, "re-rolling " + std::to_string(r.count) + "d" + std::to_string(r.sides) +
                                           " gives " + dice_text(drawn) + ", but the log has " + dice_text(r.dice));
            }
        }
    }

    // Each Player record starts a turn and the next Narration completes it. A turn cut off by a
    // crash has no Narration and keeps an empty one.
    std::vector<std::pair<std::string, std::string>> transcript;
    bool open_turn = false;
    for (std::size_t i = 0; i < records.size(); ++i) {
        const LogRecord& r = records[i];
        if (r.type == RecordType::Player) {
            transcript.emplace_back(r.text, std::string());
            open_turn = true;
        } else if (r.type == RecordType::Narration) {
            if (!open_turn) does_not_replay(i + 1, "a narration with no player input before it");
            transcript.back().second = r.text;
            open_turn = false;
        }
    }

    if (!is_scene(store, saved.header.start_scene)) {
        throw SaveError("the save's start scene " + in_quotes(saved.header.start_scene) +
                        " is not a scene in this experience");
    }

    Session session(game, model, std::move(opts), std::move(store), std::move(dice));
    session.scene_ = saved.header.start_scene;
    session.transcript_ = std::move(transcript);
    session.save_.emplace(SaveWriter::open(save_dir));
    return session;
}

TurnResult Session::play_turn(const std::string& player_input) {
    // Refused before anything is logged or sent: a save cannot hold it, and a session that is not
    // saved behaves the same, so a test case shows what play would do.
    const std::size_t bad = invalid_utf8_at(player_input);
    if (bad != std::string::npos) {
        throw std::invalid_argument("the player's input is not valid UTF-8 (byte " + std::to_string(bad + 1) + ")");
    }

    TurnResult turn;
    SaveWriter* save = save_ ? &*save_ : nullptr;
    if (save != nullptr) save->append(text_record(RecordType::Player, player_input));

    Request request;
    request.system = system_text(*game_, store_, scene_);  // fixed for the whole turn
    for (const auto& [player, narration] : transcript_) {
        request.messages.push_back(text_message(Role::User, player));
        request.messages.push_back(text_message(Role::Assistant, narration.empty() ? kNoNarration : narration));
    }
    request.messages.push_back(text_message(Role::User, player_input));
    request.tools = tool_defs(*game_);
    request.max_tokens = opts_.max_tokens;

    bool set_value_offered = false;
    for (const ToolDef& tool : request.tools) set_value_offered = set_value_offered || tool.name == kSetValue;
    CallContext context{*game_, store_, dice_, scripts_, save, set_value_offered};

    std::vector<std::string> kept;  // the text of each reply kept as narration
    for (;;) {
        if (turn.model_calls >= opts_.max_model_calls) {
            turn.notices.push_back(kTooManyCalls);
            break;
        }
        ++turn.model_calls;
        Response reply;
        try {
            reply = model_->complete(request);
        } catch (const ModelError& e) {
            turn.notices.push_back(kUnreachable + std::string(e.what()));
            break;
        }
        bool call_again = false;
        switch (reply.stop) {
            case StopReason::Refused:
                turn.notices.push_back(kRefused);
                break;
            case StopReason::Paused:
                // Kept as narration too (Kale, 2026-11-24): the provider resumes a paused turn
                // where it left off and does not repeat this text, so the player would lose it.
                kept.push_back(text_of(reply));
                request.messages.push_back(Message{Role::Assistant, std::move(reply.content)});
                call_again = true;
                break;
            case StopReason::MaxTokens:
                kept.push_back(text_of(reply));
                turn.notices.push_back(kCutShort);
                break;
            case StopReason::ToolUse: {
                kept.push_back(text_of(reply));
                if (!has_tool_call(reply)) break;  // nothing to answer, so the model is done
                Message results{Role::User, {}};
                for (const Block& block : reply.content) {
                    const auto* call = std::get_if<ToolCall>(&block);
                    if (call == nullptr) continue;
                    ToolResult r = handle_call(context, *call, turn);
                    turn.call_results.push_back(r.content);
                    results.blocks.emplace_back(std::move(r));
                }
                request.messages.push_back(Message{Role::Assistant, std::move(reply.content)});
                request.messages.push_back(std::move(results));
                if (turn.rejected_calls > opts_.retry_limit) {
                    turn.notices.push_back(kTooManyRefused);
                } else {
                    call_again = true;
                }
                break;
            }
            case StopReason::Finished:
            default:
                kept.push_back(text_of(reply));
                break;
        }
        if (!call_again) break;
    }

    std::vector<std::string> texts;
    for (const std::string& text : kept) {
        if (!text.empty()) texts.push_back(text);
    }
    // What the model said is kept as valid UTF-8, so the log, the transcript and the player all
    // have the same text.
    turn.narration = to_valid_utf8(joined(texts, "\n\n"));
    if (save != nullptr) save->append(text_record(RecordType::Narration, turn.narration));

    transcript_.emplace_back(player_input, turn.narration);
    if (save != nullptr) save->write_snapshot(snapshot_of(store_, dice_, save->log_lines()));
    return turn;
}

const Store& Session::store() const {
    return store_;
}

const std::string& Session::scene() const {
    return scene_;
}

Session::Session(Session&&) noexcept = default;
Session& Session::operator=(Session&&) noexcept = default;

}  // namespace engine
