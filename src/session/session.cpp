// The session and turn loop (BRIEF-S1-08): starting and resuming a session, and playing a turn.
// The context's layout, folding old turns into the summary, and counting tokens against the
// session's ceiling are BRIEF-S2-05's. Telling a listener of the turn as it is played, and the
// notices' kinds, are BRIEF-S3-04's. The player of each turn, whispers, and the owner of an applied
// action are BRIEF-S4-04's. The Storyteller's engine.create, telling a listener of made entities,
// the current scene kept in the store, and turn numbers are BRIEF-S6-04's. The new layout (the part
// sent fresh each turn in the newest player message, after the window) and engine.look are
// BRIEF-S6-06's. A backend for each role, and each turn played by a thinker, which hands over a
// brief through engine.narrate, and then a narrator, which writes the narration from the brief
// alone, are BRIEF-S6-10's. The narration check after each turn, its flags saved and told to the
// Storyteller in the next turn's fresh part, are BRIEF-S6-12's. Sessions (a session's opening and
// closing turns, its own summary and index, and the record each closing makes) are BRIEF-S6-13's.
// Corrections, and the rewrite of the latest turn from its replay point, are BRIEF-S6-14's. Which
// results the brief is given, and earlier narration in the narration check, are BRIEF-S7-07's. The
// line each action leaves in the save, each call's tokens by kind, the ceiling that counts one
// session, and the lock and the reasons of a resume are BRIEF-S7-08's. Putting back a turn whose call
// failed, and playing it again, are BRIEF-S7-09's. What a resume works out from the save is read_saved's, in
// read_save.cpp (BRIEF-S7-12).
#include "engine/session.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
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

const char* const kUnreachable = "The Storyteller could not be reached: ";
const char* const kRefused = "The Storyteller could not continue this turn.";
const char* const kCutShort = "The Storyteller's reply was cut short.";
const char* const kTooManyRefused = "Too many of the Storyteller's requests were refused; the turn has ended.";
const char* const kTooManyCalls = "The Storyteller made too many requests in one turn; the turn has ended.";
const char* const kNotSummarised =
    "The story so far could not be summarised; earlier turns are sent in full this turn.";
const char* const kBudgetSpent =
    "The session's model budget is spent: the Storyteller cannot be called again until the budget is raised.";
const char* const kNoBrief = "The Storyteller could not finish this turn.";
// Why an action failed, in the save, when its script raised an error with no text.
const char* const kNoReason = "the script gave no reason";
// Why a call failed, in the save, when the backend's error has no text.
const char* const kNoCallReason = "the model gave no reason";
const char* const kRewriteFailed =
    "The turn could not be replayed; it stands as it was, and the correction is recorded.";

// The backends of a session, each checked (BRIEF-S6-10, choice 1).
ModelRoles checked_roles(const ModelRoles& roles) {
    if (roles.thinker == nullptr) throw std::invalid_argument("the thinker's backend is missing");
    if (roles.narrator == nullptr) throw std::invalid_argument("the narrator's backend is missing");
    if (roles.summary == nullptr) throw std::invalid_argument("the summary's backend is missing");
    return roles;
}

// One backend for all three roles, as every session had before stage six.
ModelRoles one_for_all(ModelBackend& model) {
    return ModelRoles{&model, &model, &model};
}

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
    if (opts.context_tokens && *opts.context_tokens < 1000) {
        throw std::invalid_argument("context_tokens must be at least 1000, not " +
                                    std::to_string(*opts.context_tokens));
    }
    if (opts.session_tokens && *opts.session_tokens < 1) {
        throw std::invalid_argument("session_tokens must be at least 1, not " + std::to_string(*opts.session_tokens));
    }
    if (opts.summary_max_tokens < 1) {
        throw std::invalid_argument("summary_max_tokens must be at least 1, not " +
                                    std::to_string(opts.summary_max_tokens));
    }
    if (opts.narrator_max_tokens < 1) {
        throw std::invalid_argument("narrator_max_tokens must be at least 1, not " +
                                    std::to_string(opts.narrator_max_tokens));
    }
}

// ---- Tokens ----

// The context budget per call in force: the option, else the experience's, else the default.
std::int64_t context_budget(const SessionOptions& opts, const Game& game) {
    if (opts.context_tokens) return *opts.context_tokens;
    if (game.budget.context_tokens) return *game.budget.context_tokens;
    return kDefaultContextTokens;
}

// The ceiling on tokens per session in force: the option, else the experience's, else none.
std::optional<std::int64_t> session_ceiling(const SessionOptions& opts, const Game& game) {
    return opts.session_tokens ? opts.session_tokens : game.budget.session_tokens;
}

// Three quarters of `budget`, rounded down, without overflowing.
std::int64_t three_quarters(std::int64_t budget) {
    return budget / 4 * 3 + budget % 4 * 3 / 4;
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

// The opening or closing line of a turn numbered `turn` (BRIEF-S6-13, choices 3 and 4).
LogRecord session_line(RecordType type, int turn) {
    LogRecord r;
    r.type = type;
    r.turn = turn;
    return r;
}

// A Player or Whisper record: `text`, from or to the player of `player`; a Player record carries
// its turn's number.
LogRecord player_record(RecordType type, const std::string& player, const std::string& text, int turn = 0) {
    LogRecord r = text_record(type, text);
    r.player = player;
    r.turn = turn;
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

// What an applied call's script returned, as AppliedAction::result_json holds it: "null" if nothing.
std::string result_of(const ActionOutcome& outcome) {
    return outcome.result_json.empty() ? std::string("null") : outcome.result_json;
}

// The line of a run of an action (BRIEF-S7-08, choice 1), which comes before the lines of the dice it
// rolled and of the operations it applied: what the model called it with, and what came of it. A save
// refuses text that is not valid UTF-8, and takes an empty `error` for a run that succeeded; a script
// can raise either.
LogRecord action_record(const ToolCall& call, const ActionOutcome& outcome) {
    LogRecord r;
    r.type = RecordType::Action;
    r.name = call.name;
    r.args_json = call.args_json;
    if (outcome.ok) {
        r.result_json = result_of(outcome);
    } else {
        r.error = outcome.error.empty() ? std::string(kNoReason) : to_valid_utf8(outcome.error);
    }
    return r;
}

// Which call a usage line is for: one of the thinker's, a summary call or the narrator's.
enum class CallOf { Thinker, Summary, Narrator };

const char* role_of(CallOf call) {
    switch (call) {
        case CallOf::Thinker:
            return "thinker";
        case CallOf::Summary:
            return "summary";
        case CallOf::Narrator:
            return "narrator";
    }
    return "";  // not reached
}

// What a call used, by kind (BRIEF-S7-08, choice 2). A count below 0 means nothing, and the cached and
// the written tokens are parts of the input: a save cannot hold any others, so a count that does not
// fit is brought to the nearest that does.
LogRecord usage_record(const Response& reply, CallOf call) {
    LogRecord r;
    r.type = RecordType::Usage;
    r.summary_call = call == CallOf::Summary;
    r.narrator_call = call == CallOf::Narrator;
    r.input_tokens = std::max(0, reply.input_tokens);
    r.output_tokens = std::max(0, reply.output_tokens);
    r.by_kind = true;
    r.model = to_valid_utf8(reply.model);
    r.cached_tokens = std::clamp<std::int64_t>(reply.cached_tokens, 0, r.input_tokens);
    r.written_tokens = std::clamp<std::int64_t>(reply.written_tokens, 0, r.input_tokens - r.cached_tokens);
    return r;
}

// Adds the call of a usage line to `entries`: to the entry of its role and model, or as a new entry,
// last, when it is the first of them (BRIEF-S7-08, choice 3).
void add_usage(std::vector<RoleUsage>& entries, CallOf call, const LogRecord& usage) {
    const std::string role = role_of(call);
    auto entry = std::find_if(entries.begin(), entries.end(), [&](const RoleUsage& e) {
        return e.role == role && e.model == usage.model;
    });
    if (entry == entries.end()) entry = entries.insert(entries.end(), RoleUsage{role, usage.model});
    ++entry->calls;
    entry->fresh = plus(entry->fresh, usage.input_tokens - usage.cached_tokens - usage.written_tokens);
    entry->cached = plus(entry->cached, usage.cached_tokens);
    entry->written = plus(entry->written, usage.written_tokens);
    entry->output = plus(entry->output, usage.output_tokens);
}

// The turn's brief line (BRIEF-S6-10, choice 11): the brief, empty when none was handed over, and the
// thinker's own text.
LogRecord brief_record(std::string brief, std::string thinker) {
    LogRecord r;
    r.type = RecordType::Brief;
    r.text = std::move(brief);
    r.thinker = std::move(thinker);
    return r;
}

// A flag line (BRIEF-S6-12, choice 5): what the narration check found in turn `turn`'s narration.
LogRecord flag_record(int turn, const NarrationFlag& flag) {
    LogRecord r;
    r.type = RecordType::Flag;
    r.turn = turn;
    r.flag_kind = flag.kind;
    r.words = flag.words;
    return r;
}

// A correction line (BRIEF-S6-14, choice 3): `by` corrected turn `turn` with `note`, and whether it
// rewrote the turn.
LogRecord correction_record(int turn, const std::string& by, const std::string& note, bool rewrite) {
    LogRecord r;
    r.type = RecordType::Correction;
    r.turn = turn;
    r.by = by;
    r.note = note;
    r.rewrite = rewrite;
    return r;
}

// A replaced line (BRIEF-S6-14, choice 5): the lines of turn `turn` from log position `from` are
// replaced by the lines after this one.
LogRecord replaced_record(int turn, std::size_t from) {
    LogRecord r;
    r.type = RecordType::Replaced;
    r.turn = turn;
    r.from = from;
    return r;
}

// A put_back line (BRIEF-S7-09, choice 3): turn `turn`, whose first line is at log position `from`, was
// put back because a call failed for `reason`.
LogRecord put_back_record(int turn, std::size_t from, const std::string& reason) {
    LogRecord r;
    r.type = RecordType::PutBack;
    r.turn = turn;
    r.from = from;
    r.reason = reason;
    return r;
}

// Whether `text` is empty once spaces and tabs are trimmed.
bool is_blank_text(const std::string& text) {
    return text.find_first_not_of(" \t") == std::string::npos;
}

LogRecord summary_record(std::size_t folded, std::string text) {
    LogRecord r;
    r.type = RecordType::Summary;
    r.folded = static_cast<int>(folded);
    r.text = std::move(text);
    return r;
}

Message text_message(Role role, std::string text) {
    Message m;
    m.role = role;
    m.blocks.emplace_back(TextBlock{std::move(text)});
    return m;
}

using Transcript = std::vector<PlayedTurn>;

// An earlier turn's narration as the model is sent it.
std::string sent_narration(const std::string& narration) {
    return narration.empty() ? std::string(kNoNarration) : narration;
}

// The estimate of one earlier turn as the window sends it.
std::int64_t turn_estimate(const Game& game, const PlayedTurn& turn) {
    return estimate(sent_line(game, turn.player, turn.line)) + estimate(sent_narration(turn.narration));
}

// The estimate of the whispers a fresh part lists for the window that starts at `from`, as it lists
// them, heading included: 0 when no turn of the window whispered.
std::int64_t listed_whispers_estimate(const Transcript& transcript, std::size_t from) {
    return estimate(whisper_section(whispers_of(transcript, from, transcript.size())));
}

// A turn's messages (BRIEF-S6-06, choice 6): each turn of the window (`transcript` from `from`) as
// the player's line and the narration, word for word, then the newest player message: the part
// sent fresh each turn as its first text block and `input`, the new line as it is sent, as its
// second. The window's messages are the same from one turn to the next until a fold, so a provider
// can read them from its cache; everything that changes each turn comes after them.
std::vector<Message> turn_messages(const Game& game, const Transcript& transcript, std::size_t from,
                                   const std::string& fresh, const std::string& input) {
    std::vector<Message> messages;
    for (std::size_t i = from; i < transcript.size(); ++i) {
        messages.push_back(text_message(Role::User, sent_line(game, transcript[i].player, transcript[i].line)));
        messages.push_back(text_message(Role::Assistant, sent_narration(transcript[i].narration)));
    }
    Message newest = text_message(Role::User, fresh);
    newest.blocks.emplace_back(TextBlock{input});
    messages.push_back(std::move(newest));
    return messages;
}

// Adds a notice to the turn and tells the listener of it, so that the two never differ.
void add_notice(TurnResult& turn, const TurnListener& listener, NoticeKind kind, std::string text) {
    turn.notices.push_back(Notice{kind, std::move(text)});
    if (listener.on_notice) listener.on_notice(turn.notices.back());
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

// Counts what an answered call used, and logs it at once. Returns what it used in all.
using CountFunction = std::function<std::int64_t(const Response& reply, CallOf call)>;

// Makes a summary call and counts what it used. Returns the new story so far: the reply's text,
// valid UTF-8 as narration is, with any tool calls ignored. Returns nothing if the call threw, was
// refused or gave no text.
std::optional<std::string> summarise(ModelBackend& model, const Request& request, const CountFunction& count) {
    Response reply;
    try {
        reply = model.complete(request, TextFunction{});
    } catch (const ModelError&) {
        return std::nullopt;
    }
    count(reply, CallOf::Summary);
    if (reply.stop == StopReason::Refused) return std::nullopt;
    std::string text = to_valid_utf8(text_of(reply));
    if (text.empty()) return std::nullopt;
    return text;
}

// What one tool call may touch.
struct CallContext {
    const Game& game;
    Store& store;
    Dice& dice;
    ScriptHost& scripts;
    SaveWriter* save;        // null when not saving
    bool set_value_offered;  // engine.set_value is among the tools
    const TurnListener& listener;
    bool whisper_offered;    // engine.whisper is among the tools
    Whispers& whispers;      // the turn's whispers so far
    bool create_offered;     // engine.create is among the tools
    AppliedResults& results; // the turn's applied actions that every player may see so far, for the brief
    std::vector<std::string>& made;  // the IDs of the entities made in the turn so far, in order (BRIEF-S6-13)
};

// "<entity>.<value>" of the first operation that holds text that is not valid UTF-8, or "": for a
// create, the value of the new entity that holds it, the first by name.
std::string first_invalid_text(const std::vector<Op>& ops) {
    for (const Op& op : ops) {
        if (op.type == OpType::Create) {
            // Its ID is plain letters, digits and underscores: the store refuses any other name.
            for (const auto& [name, value] : op.values) {
                if (!is_valid_utf8(value)) return op.entity + "." + name;
            }
        } else if (!is_valid_utf8(op.arg)) {
            return op.entity + "." + op.value;
        }
    }
    return "";
}

// The contents of the value `op` changed, as `store` holds them now that `op` has applied.
const Value& value_after(const Store& store, const Op& op) {
    const Value* now = store.get(op.entity, op.value);
    if (now == nullptr) throw std::logic_error("the value " + op.entity + "." + op.value + " applied to is not there");
    return *now;
}

// The entity whose player sees an applied call to `action` (design section 17): for an action seen
// by its owner, the reference its owner parameter holds in the converted `args`; else empty.
std::string owner_of(const ActionDecl& action, const std::map<std::string, Value>& args) {
    if (action.audience != Audience::Owner) return "";
    const auto found = args.find(action.owner);
    if (found == args.end()) return "";
    const auto* ref = std::get_if<Ref>(&found->second.data);
    return ref != nullptr ? ref->id : std::string();
}

// Tells the listener of an applied call to an action, then of each operation it applied, in order:
// an entity it made through on_create, anything else through on_operation. `before` is the store as
// it was before the script ran: each operation is applied to it again, so that two operations on
// one value report the value after each, and an operation on an entity the run made finds it. They
// applied once already to that same state, so one that does not apply again is a bug.
void tell_applied(const TurnListener& listener, const ToolCall& call, const ActionOutcome& outcome,
                  const std::string& owner, Store& before) {
    if (listener.on_action) {
        listener.on_action(AppliedAction{call.name, call.args_json, result_of(outcome), outcome.rolls, owner});
    }
    if (!listener.on_operation && !listener.on_create) return;
    for (const Op& op : outcome.ops) {
        const std::string reason = before.apply(op);
        if (!reason.empty()) {
            throw std::logic_error("an operation of " + in_quotes(call.name) + " does not apply again: " + reason);
        }
        if (op.type == OpType::Create) {
            if (listener.on_create) listener.on_create(op);
        } else if (listener.on_operation) {
            listener.on_operation(op, value_after(before, op));
        }
    }
}

// Runs `action`'s script for `call` with the converted `args`, and logs what it did: the action, with
// its result or the reason it failed (BRIEF-S7-08, choice 1), every roll, and, when it succeeded,
// every operation. An applied run's result goes to the brief's results when every
// player may see the action (BRIEF-S7-07, choice 1; D-111): the whole table hears the narration, so
// the narrator is not shown a result hidden from any of them. Each entity it made goes to the turn's
// made entities, and the listener is told of the run after it is logged, so that the save holds what
// the listener was told. Throws DiceError when a dice list runs out.
ActionOutcome run_action(CallContext& c, const ToolCall& call, const ActionDecl& action,
                         const std::map<std::string, Value>& args) {
    const std::string owner = owner_of(action, args);

    // The store before the run, in case the script writes text a save could not hold: a script can
    // cut a UTF-8 character in half (string.sub on a name), and the store accepts any bytes.
    Store before = c.store;
    ActionOutcome outcome = c.scripts.run(action.script, args, c.store, c.dice);  // may throw DiceError
    for (RollRecord& roll : outcome.rolls) roll.tag = to_valid_utf8(roll.tag);
    if (outcome.ok) {
        if (const std::string bad = first_invalid_text(outcome.ops); !bad.empty()) {
            outcome.ok = false;
            outcome.error = bad + ": the script wrote text that is not valid UTF-8";
            outcome.ops.clear();
            outcome.result_json.clear();
            c.store = std::move(before);
        }
    }

    if (c.save != nullptr) {
        c.save->append(action_record(call, outcome));
        // Every die drawn is logged, even for a failed run, so a resume draws the same dice after it.
        for (const RollRecord& roll : outcome.rolls) c.save->append(roll_record(roll));
        if (outcome.ok) {
            for (const Op& op : outcome.ops) c.save->append(op_record(op));
        }
    }
    if (outcome.ok) {
        if (viewers_of(c.game, action.audience, owner).size() == c.game.players.size()) {
            c.results.emplace_back(call.name, result_of(outcome));
        }
        for (const Op& op : outcome.ops) {
            if (op.type == OpType::Create) c.made.push_back(op.entity);
        }
        tell_applied(c.listener, call, outcome, owner, before);
    }
    return outcome;
}

// Handles one tool call, logging what it did, and counts it in `turn`. The listener is told of an
// applied call after it is logged, so that the save holds what the listener was told.
ToolResult handle_call(CallContext& c, const ToolCall& call, TurnResult& turn) {
    ToolResult result;
    result.call_id = call.id;
    const auto reject = [&](const std::string& reason) {
        result.content = rejection_json(reason);
        result.is_error = true;
        ++turn.rejected_calls;
        return result;
    };

    // A look-up changes nothing (BRIEF-S6-06, choice 10): it is neither applied nor rejected, so it
    // never counts towards the retry limit, and nothing of it is logged or told to the listener. Its
    // cards are written from the store as it is now, within the turn.
    if (call.name == kLook) {
        bool by_id = false;
        std::string id;
        std::vector<std::string> words;
        const std::string reason = read_look(call.args_json, by_id, id, words);
        if (!reason.empty()) {
            result.content = rejection_json(reason);
            result.is_error = true;
            return result;
        }
        result.content = look_json(look_text(c.game, c.store, by_id, id, words));
        return result;
    }

    if (c.set_value_offered && call.name == kSetValue) {
        Op op;
        std::string reason = read_set_value(call.args_json, c.store, op);
        if (reason.empty()) reason = c.store.apply(op);
        if (!reason.empty()) return reject(reason);
        if (c.save != nullptr) c.save->append(op_record(op));
        if (c.listener.on_operation) c.listener.on_operation(op, value_after(c.store, op));
        result.content = set_value_json();
        ++turn.applied_calls;
        return result;
    }

    // A made entity's texts are valid UTF-8 already: the JSON reader accepts nothing else.
    if (c.create_offered && call.name == kCreate) {
        Op op;
        std::string reason = read_create(call.args_json, c.store, op);
        if (reason.empty()) reason = c.store.apply(op);
        if (!reason.empty()) return reject(reason);
        if (c.save != nullptr) c.save->append(op_record(op));
        c.made.push_back(op.entity);
        if (c.listener.on_create) c.listener.on_create(op);
        result.content = create_json(op.entity);
        ++turn.applied_calls;
        return result;
    }

    // A whisper changes no state. Its text is valid UTF-8 already: the JSON reader accepts nothing else.
    if (c.whisper_offered && call.name == kWhisper) {
        std::string player;
        std::string text;
        const std::string reason = read_whisper(call.args_json, c.game, player, text);
        if (!reason.empty()) return reject(reason);
        if (c.save != nullptr) c.save->append(player_record(RecordType::Whisper, player, text));
        c.whispers.emplace_back(player, text);
        if (c.listener.on_whisper) c.listener.on_whisper(player, text);
        result.content = whisper_json();
        ++turn.applied_calls;
        return result;
    }

    const auto found = c.game.actions.find(call.name);
    if (found == c.game.actions.end()) return reject("unknown action " + in_quotes(call.name));
    std::map<std::string, Value> args;
    const std::string reason = read_action_args(found->second, call.args_json, c.store, args);
    if (!reason.empty()) return reject(reason);

    const ActionOutcome outcome = run_action(c, call, found->second, args);
    result.content = outcome_json(outcome);
    if (outcome.ok) {
        ++turn.applied_calls;
    } else {
        result.is_error = true;
        ++turn.rejected_calls;
    }
    return result;
}

// Runs the session's opening or closing action, `id`, with no arguments and no model call, as an
// applied call is run (BRIEF-S6-13, choices 3 and 4): its rolls and operations logged, the listener
// told, and its result kept for the brief when every player may see it. Returns the content a tool
// result for it would have had, for the thinker: its result and rolls, or, when its script failed,
// nothing it did kept, its reason. An applied run counts as an applied call; a failed one counts as
// neither applied nor rejected, so that it takes nothing from the thinker's retries.
std::string run_session_action(CallContext& c, const std::string& id, TurnResult& turn) {
    const auto found = c.game.actions.find(id);
    // Not reached: the game builder sets Game::session only when both actions exist.
    if (found == c.game.actions.end()) return rejection_json("unknown action " + in_quotes(id));
    std::map<std::string, Value> args;
    const std::string reason = read_action_args(found->second, "{}", c.store, args);
    // Not reached: the game builder refuses an opening or closing action that takes parameters.
    if (!reason.empty()) return rejection_json(reason);
    const ActionOutcome outcome = run_action(c, ToolCall{id, id, "{}"}, found->second, args);
    if (outcome.ok) ++turn.applied_calls;
    return outcome_json(outcome);
}

}  // namespace

std::vector<Problem> load_scripts(const Game& game, ScriptHost& host, const std::set<std::string>& with_problems,
                                  std::vector<Note>* notes) {
    std::vector<Problem> problems;
    std::vector<Note> found_notes;
    std::set<std::pair<std::string, std::string>> noted;  // (script, action file) pairs with a note
    std::map<std::string, bool> loaded;  // script path -> whether it loaded cleanly
    for (const auto& [id, action] : game.actions) {
        const auto source = game.scripts.find(action.script);
        // build_game has already reported "no such script" for this action, or could not read its
        // `script` value: there is no script to load, compare or put a note in.
        if (source == game.scripts.end()) continue;
        auto done = loaded.find(action.script);
        if (done == loaded.end()) {
            std::vector<Problem> found = host.load(action.script, source->second);
            done = loaded.emplace(action.script, found.empty()).first;
            problems.insert(problems.end(), found.begin(), found.end());
        }
        // The comparison needs the action's file, whose parameters may be incomplete if it has
        // problems: a note in the script instead, whether or not the script loaded (D-026).
        const std::string& action_file = action.pos.file;
        if (with_problems.count(action_file) != 0) {
            if (noted.emplace(action.script, action_file).second) {
                found_notes.push_back(Note{SourcePos{action.script, 1, 1}, action_file});
            }
            continue;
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
    if (notes != nullptr) {
        sort_notes(found_notes);
        notes->insert(notes->end(), found_notes.begin(), found_notes.end());
    }
    return problems;
}

Session::Session(const Game& game, ModelRoles roles, SessionOptions opts, Store store, Dice dice)
    : game_(&game), roles_(checked_roles(roles)), opts_(std::move(opts)),
      state_{.store = std::move(store), .dice = std::move(dice)} {
    check_options(opts_);
    const std::vector<Problem> problems = load_scripts(game, scripts_);
    if (!problems.empty()) {
        std::string message = "the game's scripts do not load:";
        for (const Problem& p : problems) message += "\n" + format_problem(p);
        throw std::runtime_error(message);
    }
    state_.system = system_text(game);  // from the game alone, so a resumed session sends the same bytes
    state_.began_with = initial_ids(game);
}

Session::Session(const Game& game, ModelBackend& model, Dice dice, SessionOptions opts, const fs::path& save_dir)
    : Session(game, one_for_all(model), std::move(dice), std::move(opts), save_dir) {}

Session::Session(const Game& game, ModelRoles roles, Dice dice, SessionOptions opts, const fs::path& save_dir)
    : Session(game, checked_roles(roles), std::move(opts), initial_store(game), std::move(dice)) {
    state_.scene = opts_.start_scene.empty() ? game.start_scene : opts_.start_scene;
    if (!is_scene(state_.store, state_.scene)) {
        throw std::invalid_argument("the start scene " + in_quotes(state_.scene) + " is not a scene in this game");
    }
    if (!save_dir.empty() && state_.dice.is_list()) {
        throw std::invalid_argument("a session can be saved only with seeded dice, not a dice list");
    }
    // The snapshot is of the store as the game starts it; a move to the start scene below follows
    // it as the log's first line.
    std::optional<Snapshot> start;
    if (!save_dir.empty()) start.emplace(snapshot_of(state_.store, state_.dice, 0));

    // Where the store keeps the current scene (D-076), a start scene given as an option that the
    // value does not name already is written to it, as an ordinary operation, so that the store
    // and the session agree from the first turn (BRIEF-S6-04, choice 8). No turn is being played,
    // so no listener is told of it.
    std::optional<Op> move;
    if (game.scene && !opts_.start_scene.empty()) {
        const Value* now = state_.store.get(game.scene->of, game.scene->value);
        const auto* ref = now != nullptr ? std::get_if<Ref>(&now->data) : nullptr;
        if (ref == nullptr || ref->id != state_.scene) {
            Op op;
            op.type = OpType::Set;
            op.entity = game.scene->of;
            op.value = game.scene->value;
            op.arg.data.emplace<Ref>(Ref{state_.scene});
            const std::string reason = state_.store.apply(op);
            if (!reason.empty()) {
                throw std::invalid_argument("the start scene " + in_quotes(state_.scene) + " cannot be kept in " +
                                            game.scene->of + "." + game.scene->value + ": " + reason);
            }
            move = std::move(op);
        }
    }
    state_.scene = scene_after(game, state_.store, state_.scene);

    if (start) {
        const SaveHeader header{kSaveFormat, game.name, game.content_hash, state_.scene};
        save_.emplace(SaveWriter::create(save_dir, header, *start));
        if (move) save_->append(op_record(*move));
    }
}

Session Session::resume(const Game& game, ModelBackend& model, const fs::path& save_dir, SessionOptions opts) {
    return resume(game, one_for_all(model), save_dir, std::move(opts));
}

Session Session::resume(const Game& game, ModelRoles roles, const fs::path& save_dir, SessionOptions opts) {
    checked_roles(roles);  // before the save is read
    // The lock comes first, so that no other program writes to the save after it is read (BRIEF-S7-08,
    // choice 8). A save that somebody copied without its lock file gets one only once it has been read
    // and found fit to play on, so that a directory that is refused is left as it was; and it is then
    // read again, since another program may have written to it in between.
    SaveLock lock = SaveLock::take_if_there(save_dir);
    Session session = from_save(game, roles, load_save(save_dir), opts);
    if (!lock.held()) {
        lock = SaveLock::take(save_dir);
        session = from_save(game, roles, load_save(save_dir), opts);
    }
    session.save_.emplace(SaveWriter::open(save_dir, std::move(lock)));
    return session;
}

Session Session::from_save(const Game& game, ModelRoles roles, const LoadedSave& saved, SessionOptions opts) {
    SavedSession was = read_saved(game, saved);
    std::optional<ReplayPoint> point;
    if (was.point) {
        const PlayedTurn& last = was.transcript.back();
        point = ReplayPoint{.turn = was.latest_turn, .kind = was.point->kind, .player = last.player,
                            .line = last.line, .position = was.point->position,
                            .store = std::move(was.point->store), .dice = std::move(was.point->dice),
                            .scene = std::move(was.point->scene), .turns_before = was.transcript.size() - 1,
                            .summary = was.summary, .folded = was.folded, .told = std::move(was.point->told),
                            .last_record = std::move(was.point->last_record)};
    }

    Session session(game, roles, std::move(opts), std::move(was.store), std::move(was.dice));
    State& state = session.state_;
    state.scene = std::move(was.scene);
    state.latest_turn = was.latest_turn;
    state.transcript = std::move(was.transcript);
    state.summary = std::move(was.summary);
    state.folded = was.folded;
    state.last_reported = was.last_reported;
    state.last_fresh_bytes = was.last_fresh_bytes;
    state.told = std::move(was.told);
    state.session_open = was.session_open;
    state.closing_made_record = was.closing_made_record;
    state.last_record = std::move(was.last_record);
    state.began_with = std::move(was.began_with);
    if (was.system) state.system = std::move(*was.system);
    state.replay_point = std::move(point);
    session.tokens_total_ = was.tokens_total;
    session.tokens_counted_ = was.tokens_used;
    session.waiting_ = std::move(was.waiting);
    return session;
}

TurnResult Session::play_turn(const std::string& player, const std::string& player_input,
                               const TurnListener& listener) {
    if (closed_) throw std::logic_error("the session is closed: no turn can be played after it");
    if (opening_waits()) {
        throw std::logic_error("the session's opening waits to be played again: no turn can be played before it");
    }
    // Each refused before anything is logged or sent: a line from no player character, and one a
    // save cannot hold. A session that is not saved behaves the same, so a test case shows what
    // play would do.
    if (!is_player(*game_, player)) {
        throw std::invalid_argument(in_quotes(player) + " is not a player character of this experience");
    }
    const std::size_t bad = invalid_utf8_at(player_input);
    if (bad != std::string::npos) {
        throw std::invalid_argument("the player's input is not valid UTF-8 (byte " + std::to_string(bad + 1) + ")");
    }
    return play(TurnKind::Player, player, player_input, listener);
}

bool Session::needs_opening() const {
    return game_->session.has_value() && !state_.session_open;
}

bool Session::closed() const {
    return closed_;
}

TurnResult Session::open(const TurnListener& listener) {
    if (closed_) throw std::logic_error("the session is closed: it cannot be opened again in this run");
    if (!game_->session) throw std::logic_error("this experience has no [session], so no session opens");
    if (state_.session_open) throw std::logic_error("a session is open already");
    return play(TurnKind::Opening, std::string(), std::string(kOpeningLine), listener);
}

TurnResult Session::close(const TurnListener& listener) {
    if (closed_) throw std::logic_error("the session is closed already");
    if (!game_->session) {
        // No closing turn: nothing is played or written, and the session ends (choice 2).
        if (listener.on_closing) listener.on_closing(std::nullopt);
        closed_ = true;
        return TurnResult{};
    }
    if (!state_.session_open) throw std::logic_error("no session is open, so none can close: play open() first");
    TurnResult turn = play(TurnKind::Closing, std::string(), closing_line(*game_), listener);
    if (!turn.put_back) closed_ = true;  // a closing put back leaves its session open
    return turn;
}

const std::optional<WaitingTurn>& Session::waiting() const {
    return waiting_;
}

bool Session::opening_waits() const {
    return waiting_ && waiting_->kind == TurnKind::Opening;
}

TurnResult Session::retry(const TurnListener& listener) {
    if (closed_) throw std::logic_error("the session is closed: no turn can be played again after it");
    if (!waiting_) throw std::logic_error("no turn is waiting to be played again");
    // A copy: the turn's first line lets the waiting one go.
    const WaitingTurn again = *waiting_;
    switch (again.kind) {
        case TurnKind::Opening:
            return open(listener);
        case TurnKind::Closing:
            return close(listener);
        case TurnKind::Player:
            break;
    }
    return play_turn(again.player, again.line, listener);
}

CorrectionResult Session::correct(const std::string& player, int turn, const std::string& note,
                                  const TurnListener& listener) {
    if (closed_) throw std::logic_error("the session is closed: no turn can be corrected after it");
    if (opening_waits()) {
        throw std::logic_error("the session's opening waits to be played again: no turn can be corrected before it");
    }
    // Each refused before anything is saved or told (choice 1).
    if (!is_player(*game_, player)) {
        throw std::invalid_argument(in_quotes(player) + " is not a player character of this experience");
    }
    if (turn < 1 || turn > state_.latest_turn) {
        throw std::invalid_argument("there is no turn " + std::to_string(turn) + " to correct: the latest is turn " +
                                    std::to_string(state_.latest_turn));
    }
    if (is_blank_text(note)) throw std::invalid_argument("the note is empty");
    const std::size_t bad = invalid_utf8_at(note);
    if (bad != std::string::npos) {
        throw std::invalid_argument("the note is not valid UTF-8 (byte " + std::to_string(bad + 1) + ")");
    }
    SaveWriter* save = save_ ? &*save_ : nullptr;

    // A correction rewrites the latest turn when it is the turn's own player's, or any player's for an
    // opening turn, and the session can restore the turn's start (choice 2). Every other is recorded
    // only, and told to the Storyteller in the next turn (choices 3 and 7).
    const bool rewrites = state_.replay_point && state_.replay_point->turn == turn && turn == state_.latest_turn &&
                          (state_.replay_point->kind == TurnKind::Opening ||
                           (state_.replay_point->kind == TurnKind::Player && state_.replay_point->player == player));
    if (!rewrites) {
        if (save != nullptr) save->append(correction_record(turn, player, note, false));
        state_.told.push_back(correction_told_line(turn, player, note, false));
        if (listener.on_correction) listener.on_correction(turn, player, note);
        return CorrectionResult{};
    }

    // A rewrite (choice 5). It never changes the replay point: the turn is played again from it, and a
    // later correction of the same turn plays it again from the same place.
    const ReplayPoint& point = *state_.replay_point;
    if (listener.on_turn_replaced) listener.on_turn_replaced(turn, player, note, point.player, point.line);

    // The session as it stands after the original turn, to put back if the replay cannot finish. The
    // replay changes nothing of the turn's fold, the session's opening or the index, and its tokens
    // are counted whatever comes of it.
    Store store_after = state_.store;
    Dice dice_after = state_.dice;
    const std::string scene_after_turn = state_.scene;
    const PlayedTurn original = state_.transcript.back();
    const std::vector<std::string> told_after = state_.told;
    const std::string record_after = state_.last_record;
    const auto put_back = [&] {
        state_.store = std::move(store_after);
        state_.dice = std::move(dice_after);
        state_.scene = scene_after_turn;
        state_.transcript.resize(point.turns_before);
        state_.transcript.push_back(original);
        state_.summary = point.summary;
        state_.folded = point.folded;
        state_.told = told_after;
        state_.last_record = record_after;
    };

    // What the replay's thinker is told: what the original turn was told, then everything told since
    // it (its flags and the corrections recorded after it), then this correction (choice 7); and the
    // section that asks for the turn again.
    Replay replay;
    replay.told = point.told;
    replay.told.insert(replay.told.end(), state_.told.begin(), state_.told.end());
    replay.told.push_back(correction_told_line(turn, player, note, true));
    replay.again = played_again_section(player, note);

    TurnResult result;
    try {
        if (save != nullptr) {
            save->hold();
            save->append(replaced_record(turn, point.position));
            save->append(correction_record(turn, player, note, true));
        }
        state_.store = point.store;
        state_.dice = point.dice;  // a dice list rewinds with it, so the replay draws the same dice
        state_.scene = point.scene;
        state_.transcript.resize(point.turns_before);
        state_.summary = point.summary;
        state_.folded = point.folded;
        state_.last_record = point.last_record;
        result = play(point.kind, point.player, point.line, listener, &replay);
    } catch (...) {
        // A dice list run out, above all: nothing of the replay is kept but what its calls used, and
        // the original turn stands.
        put_back();
        if (save != nullptr && save->holding()) {
            save->drop();
            for (const LogRecord& usage : replay.usage) save->append(usage);
        }
        throw;
    }

    if (replay.kept) {
        // It finished: the replay takes the turn's place in the log after its replaced line, in the
        // snapshot, which keeps the turn's start in snapshot_before.json, and in the window.
        if (save != nullptr) {
            save->release();
            save->replace_snapshot(snapshot_of(state_.store, state_.dice, save->log_lines()));
        }
        return CorrectionResult{true, true, std::move(result)};
    }

    // It could not finish: the original turn is put back, and the correction is recorded only, with a
    // usage line for each call the replay made, so both counts of tokens still hold them. Any
    // narration it streamed was discarded as the replay ended.
    if (save != nullptr) save->drop();
    put_back();
    if (save != nullptr) {
        save->append(correction_record(turn, player, note, false));
        for (const LogRecord& usage : replay.usage) save->append(usage);
    }
    state_.told.push_back(correction_told_line(turn, player, note, false));
    result.narration = original.narration;
    add_notice(result, listener, NoticeKind::RewriteFailed, kRewriteFailed);
    return CorrectionResult{true, false, std::move(result)};
}

TurnResult Session::play(TurnKind kind, std::string player, std::string player_input, const TurnListener& listener,
                         Replay* replay) {
    const bool player_turn = kind == TurnKind::Player;
    const bool opening = kind == TurnKind::Opening;

    // The turn's number, taken once its first line (a player line, or an opening or closing line) is
    // logged, whatever comes of the turn. A replay is the same turn, whose first line stands in the
    // log already (BRIEF-S6-14, choice 5).
    TurnResult turn;
    SaveWriter* save = save_ ? &*save_ : nullptr;
    const int number = replay != nullptr ? state_.latest_turn : state_.latest_turn + 1;
    const std::size_t first_line = save != nullptr ? save->log_lines() : 0;
    if (save != nullptr && replay == nullptr) {
        save->append(player_turn ? player_record(RecordType::Player, player, player_input, number)
                                 : session_line(opening ? RecordType::Opening : RecordType::Closing, number));
    }
    // The session before the turn, held only while it is played, in case the turn is put back
    // (BRIEF-S7-09, choice 2). A replay has the original turn to go back to instead, which correct()
    // keeps. The replay point of the turn before is moved there, not copied, since it holds a store of
    // its own: nothing in this turn reads it, and this turn's takes its place.
    std::optional<State> before;
    if (replay == nullptr) {
        std::optional<ReplayPoint> point = std::exchange(state_.replay_point, std::nullopt);
        before.emplace(state_);
        before->replay_point = std::move(point);
    }
    state_.latest_turn = number;
    turn.turn = number;
    // Any turn's first line lets a turn that waited go: it is played again, or another is (BRIEF-S7-09,
    // choice 5). A rewrite plays no new turn, so it leaves it waiting (choice 6).
    if (replay == nullptr) waiting_.reset();

    // A session is open from its opening line until its closing line, whatever comes of either turn
    // (BRIEF-S6-13, choice 1); the listener is told first of all. A replay has told of its rewrite.
    if (replay == nullptr) {
        if (opening) {
            state_.session_open = true;
            if (listener.on_opening) listener.on_opening(number);
        } else if (kind == TurnKind::Closing) {
            state_.session_open = false;
            if (listener.on_closing) listener.on_closing(number);
        }
    }

    // The scene this turn is played in, read from the store as the turn starts, before any summary
    // call (D-076). It changes only between turns: an action that moves the scene moves the next turn.
    state_.scene = scene_after(*game_, state_.store, state_.scene);

    // The index and "made since the session began" start afresh at each opening (BRIEF-S6-13, choice 6):
    // from the store as it stands before the turn, which the system text is built from once.
    if (opening && replay == nullptr) {
        const std::vector<std::string> ids = state_.store.ids();
        state_.began_with = std::set<std::string>(ids.begin(), ids.end());
        state_.system = system_text(*game_, &state_.store);
    }

    // An opening after a closing that made a record (choice 3): the summary empties, written as a
    // summary line with no text that covers every turn before this one, so the window empties with
    // it (D-101); the last session reaches this one through its record's card. Otherwise both stay.
    // A replay keeps what the turn did before its replay point (BRIEF-S6-14, choice 4).
    if (opening && replay == nullptr) {
        if (state_.closing_made_record && !state_.transcript.empty()) {
            state_.summary.clear();
            state_.folded = state_.transcript.size();
            if (save != nullptr) save->append(summary_record(state_.folded, state_.summary));
        }
        state_.closing_made_record = false;
    }
    // In an opening turn the fresh part carries the card of the last record made (choice 3).
    const std::string record = opening ? state_.last_record : std::string();

    const std::int64_t budget = context_budget(opts_, *game_);
    const std::optional<std::int64_t> ceiling = session_ceiling(opts_, *game_);
    // A closing turn is never stopped by the ceiling, so that a session's record is always made
    // (BRIEF-S7-08, choice 6; D-112).
    const auto spent = [&] { return kind != TurnKind::Closing && ceiling && tokens_counted_ >= *ceiling; };

    // Puts the turn back, a call having failed with `why` (BRIEF-S7-09, choices 2 to 5): the save says
    // so after the turn's lines, the session is as it was before the turn, but for the tokens counted, and
    // the turn waits. Only then is the listener told, so that the save and the store hold what it is told.
    const auto put_back = [&](const std::string& why) {
        std::string reason = to_valid_utf8(why);
        if (reason.empty()) reason = kNoCallReason;
        if (save != nullptr) save->append(put_back_record(number, first_line, reason));
        state_ = std::move(*before);
        waiting_ = WaitingTurn{kind, player, player_turn ? player_input : std::string(), std::move(reason)};
        turn.put_back = true;
        turn.brief.clear();
        turn.thinker_text.clear();
        add_notice(turn, listener, NoticeKind::ModelUnreachable, kUnreachable + why);
    };

    // The context, assembled once for the turn and the same for every call within it (design
    // section 14): the system text and the tools never change in a session; the window and the
    // fresh part are built afresh. Outcomes and look-ups reach the model through tool results, and
    // this turn's whispers only as its own calls: the fresh part lists those of the turns in the
    // window.
    // The notice that ends the thinker's or the narrator's part early. A replay that ends so cannot
    // finish, and rewrite_failed takes the notice's place, so it is not added or told (BRIEF-S6-14,
    // choice 5).
    const auto end_with = [&](NoticeKind kind, const char* text) {
        if (replay == nullptr) add_notice(turn, listener, kind, text);
    };
    // What a call used, counted and logged at once: in the save's total; in the ceiling's count, while
    // a session is open or closing, or in an experience with no [session]; and in the turn's figures. A
    // replay keeps its own usage lines too, which a replay that cannot finish writes again once its
    // held lines are dropped.
    // No count has to be started at an opening: a run plays one session, nothing is counted before its
    // opening, and an opening played twice goes on with the count it has (choice 5).
    const bool counted = !game_->session || state_.session_open || kind == TurnKind::Closing;
    const CountFunction count = [&](const Response& reply, CallOf call) {
        const LogRecord usage = usage_record(reply, call);
        const std::int64_t tokens = tokens_of(usage);
        tokens_total_ = plus(tokens_total_, tokens);
        if (counted) tokens_counted_ = plus(tokens_counted_, tokens);
        turn.tokens_used = plus(turn.tokens_used, tokens);
        add_usage(turn.usage, call, usage);
        if (save != nullptr) save->append(usage);
        if (replay != nullptr) replay->usage.push_back(usage);
        return tokens;
    };

    const std::string line = sent_line(*game_, player, player_input);
    Request request;
    request.system = state_.system;
    request.tools = tool_defs(*game_);
    request.max_tokens = opts_.max_tokens;
    // What the Storyteller has not yet been told of; for a replay, what the caller gives, this
    // correction last, then the section that asks for the turn again (BRIEF-S6-14, choices 5 and 7).
    const std::vector<std::string>& told = replay != nullptr ? replay->told : state_.told;
    const std::string again = replay != nullptr ? replay->again : std::string();
    const auto fresh_now = [&] {
        return fresh_part(*game_, state_.store, state_.scene, state_.began_with, state_.summary,
                          whispers_of(state_.transcript, state_.folded, state_.transcript.size()), told, record) +
               again;
    };
    std::string fresh = fresh_now();
    request.messages = turn_messages(*game_, state_.transcript, state_.folded, fresh, line);

    if (replay != nullptr) {
        // A replay keeps the turn's fold and makes no summary call; its estimate is counted afresh, from
        // everything it sends, and the next turn's grows from the original turn's (BRIEF-S6-14).
        turn.context_estimate = estimate(state_.system) + estimate(request.messages) + estimate(request.tools);
    } else {
        // The estimate of this turn's context: the last reported figure held the thinker's whole context
        // and reply in the previous turn, its fresh part included, so only what is new is added to it: the
        // new line, how much the fresh part grew, and the previous turn's narration, which the narrator
        // wrote and the thinker never did (BRIEF-S6-10, choice 10).
        std::int64_t estimated = 0;
        if (state_.last_reported) {
            const std::int64_t growth =
                std::max<std::int64_t>(0, estimate(fresh) - estimate_bytes(state_.last_fresh_bytes));
            estimated = plus(plus(*state_.last_reported, estimate(line)), growth);
            if (!state_.transcript.empty()) {
                estimated = plus(estimated, estimate(sent_narration(state_.transcript.back().narration)));
            }
        } else {
            estimated = estimate(state_.system) + estimate(request.messages) + estimate(request.tools);
        }

        // Past the budget, the oldest turns of the window are chosen to fold, keeping the 2 most recent.
        // A chosen turn takes off its line and narration, and its whispers, which leave the fresh part
        // with it, the section's heading with the last of them.
        const std::size_t window = state_.transcript.size() - state_.folded;
        std::size_t chosen = 0;
        std::int64_t without = estimated;  // the estimate with the chosen turns left out
        if (estimated > budget && window > 2) {
            const std::int64_t enough = three_quarters(budget);
            std::int64_t listed = listed_whispers_estimate(state_.transcript, state_.folded);
            do {
                without -= turn_estimate(*game_, state_.transcript[state_.folded + chosen]);
                ++chosen;
                const std::int64_t left = listed_whispers_estimate(state_.transcript, state_.folded + chosen);
                without -= listed - left;
                listed = left;
            } while (without > enough && window - chosen > 2);
        }
        // A spent budget stops the summary call too; the model loop below then ends the turn at once.
        if (chosen > 0 && !spent()) {
            turn.summary_call = true;
            Request fold;
            fold.system = state_.system;
            fold.tools = request.tools;
            fold.messages.push_back(text_message(
                Role::User, fold_prompt(*game_, state_.summary, state_.transcript, state_.folded, chosen)));
            fold.max_tokens = opts_.summary_max_tokens;
            if (listener.on_summarising) listener.on_summarising(static_cast<int>(chosen));
            std::optional<std::string> story = summarise(*roles_.summary, fold, count);
            if (story) {
                // `without` has taken off the folded turns, their whispers included.
                estimated = plus(without, estimate(*story) - estimate(state_.summary));
                state_.summary = std::move(*story);
                state_.folded += chosen;
                turn.folded_turns = static_cast<int>(chosen);
                if (save != nullptr) save->append(summary_record(state_.folded, state_.summary));
                fresh = fresh_now();
                request.messages = turn_messages(*game_, state_.transcript, state_.folded, fresh, line);
            } else {
                add_notice(turn, listener, NoticeKind::SummaryFailed, kNotSummarised);
            }
        }
        turn.context_estimate = estimated;
        state_.last_fresh_bytes = fresh.size();

        // The turn's replay point (BRIEF-S6-14, choice 4): just after its first line and its fold, before
        // anything it does. A correction of the turn plays it again from here.
        state_.replay_point = ReplayPoint{.turn = number, .kind = kind, .player = player, .line = player_input,
                                          .position = save != nullptr ? save->log_lines() : 0,
                                          .store = state_.store, .dice = state_.dice, .scene = state_.scene,
                                          .turns_before = state_.transcript.size(), .summary = state_.summary,
                                          .folded = state_.folded, .told = state_.told,
                                          .last_record = state_.last_record};
    }

    bool set_value_offered = false;
    bool whisper_offered = false;
    bool create_offered = false;
    for (const ToolDef& tool : request.tools) {
        set_value_offered = set_value_offered || tool.name == kSetValue;
        whisper_offered = whisper_offered || tool.name == kWhisper;
        create_offered = create_offered || tool.name == kCreate;
    }
    Whispers whispers;       // this turn's, in the order made
    AppliedResults results;  // this turn's applied actions that every player may see, in order, for the brief
    std::vector<std::string> made;  // the entities made this turn, in order
    CallContext context{*game_, state_.store, state_.dice, scripts_, save, set_value_offered, listener,
                        whisper_offered, whispers, create_offered, results, made};

    // An opening or closing turn runs its action once any fold is done, with no model call (choices 3
    // and 4), whatever the session's ceiling. The thinker then sees the state it left, and is told
    // what came of it after the turn's instruction line.
    if (!player_turn) {
        const std::string& action = opening ? game_->session->opening : game_->session->closing;
        const std::string outcome = run_session_action(context, action, turn);
        fresh = fresh_now();
        request.messages = turn_messages(*game_, state_.transcript, state_.folded, fresh,
                                         line + "\n\n" + session_action_text(action, opening, outcome));
    }

    // The thinker's part of the turn (design section 10, D-081): it reads the context and makes the
    // tool calls, until it hands over a brief through engine.narrate. Its replies are never streamed,
    // since no player sees their text.
    std::vector<std::string> thinker_texts;  // the text of each of the thinker's replies that was not refused
    std::optional<BriefFields> brief;        // the thinker's fields, once a call to engine.narrate is accepted
    bool asked_again = false;                // the thinker has been asked once more for its brief this turn
    for (;;) {
        if (turn.model_calls >= opts_.max_model_calls) {
            end_with(NoticeKind::TooManyCalls, kTooManyCalls);
            break;
        }
        if (spent()) {
            end_with(NoticeKind::BudgetSpent, kBudgetSpent);
            turn.budget_spent = true;
            break;
        }
        ++turn.model_calls;
        Response reply;
        try {
            reply = roles_.thinker->complete(request, TextFunction{});
        } catch (const ModelError& e) {
            if (replay != nullptr) break;  // it cannot finish, and correct() keeps the original turn
            put_back(e.what());
            return turn;
        }
        // Logged before the Roll and Op records of the reply's tool calls.
        state_.last_reported = count(reply, CallOf::Thinker);
        if (reply.stop == StopReason::Refused) {
            // Nothing of it was streamed, so there is nothing to discard.
            end_with(NoticeKind::Refused, kRefused);
            break;
        }
        thinker_texts.push_back(text_of(reply));
        if (reply.stop == StopReason::Paused) {
            // The provider resumes a paused turn where it left off.
            request.messages.push_back(Message{Role::Assistant, std::move(reply.content)});
            continue;
        }
        if (reply.stop == StopReason::MaxTokens) {
            // Its calls are not handled, and the turn ends with no brief (choice 7).
            end_with(NoticeKind::CutShort, kCutShort);
            break;
        }
        if (!has_tool_call(reply)) {
            // A reply with no tool call hands over no brief: the thinker is asked once more, at most
            // once in a turn (choice 6).
            if (asked_again) {
                end_with(NoticeKind::NoBrief, kNoBrief);
                break;
            }
            asked_again = true;
            request.messages.push_back(Message{Role::Assistant, std::move(reply.content)});
            request.messages.push_back(text_message(Role::User, std::string(kAskForBrief)));
            continue;
        }

        // The reply's calls in their order, but every call to engine.narrate after all the others
        // (choice 5). The first one accepted ends the thinker's part of the turn: it gets no tool
        // result and counts as neither applied nor rejected, and any after it is ignored.
        Message answers{Role::User, {}};
        std::vector<const ToolCall*> narrates;
        for (const Block& block : reply.content) {
            const auto* call = std::get_if<ToolCall>(&block);
            if (call == nullptr) continue;
            if (call->name == kNarrate) {
                narrates.push_back(call);
                continue;
            }
            ToolResult r = handle_call(context, *call, turn);
            turn.call_results.push_back(r.content);
            answers.blocks.emplace_back(std::move(r));
        }
        bool too_many = turn.rejected_calls > opts_.retry_limit;
        for (std::size_t i = 0; i < narrates.size() && !too_many; ++i) {
            BriefFields fields;
            const std::string reason = read_narrate(narrates[i]->args_json, fields);
            if (reason.empty()) {
                brief = std::move(fields);
                break;
            }
            ToolResult r;
            r.call_id = narrates[i]->id;
            r.content = rejection_json(reason);
            r.is_error = true;
            ++turn.rejected_calls;
            turn.call_results.push_back(r.content);
            answers.blocks.emplace_back(std::move(r));
            too_many = turn.rejected_calls > opts_.retry_limit;
        }
        if (brief) break;
        request.messages.push_back(Message{Role::Assistant, std::move(reply.content)});
        request.messages.push_back(std::move(answers));
        if (too_many) {
            end_with(NoticeKind::TooManyRejected, kTooManyRefused);
            break;
        }
    }

    // What the thinker said and the brief, saved whenever the thinker was called, as valid UTF-8 as
    // everything the session saves is (choice 11). Neither reaches a player.
    std::vector<std::string> said;
    for (const std::string& text : thinker_texts) {
        if (!text.empty()) said.push_back(text);
    }
    turn.thinker_text = to_valid_utf8(joined(said, "\n\n"));
    // An opening or closing turn's brief names no player (choices 3 and 4).
    const std::string brief_player =
        player_turn ? line : std::string(opening ? kOpeningPlayer : kClosingPlayer);
    if (brief) {
        turn.brief = to_valid_utf8(brief_text(*game_, state_.store, state_.scene, brief_player, results, *brief));
    }
    if (save != nullptr && turn.model_calls > 0) save->append(brief_record(turn.brief, turn.thinker_text));

    // The narrator's part (choices 9 and 10): one call, with the brief alone and no tools, whose reply
    // is the narration, streamed as the reply one past the thinker's calls. It is outside the turn's
    // limit of model calls, and the next turn's estimate does not grow from its figures.
    std::string narration;
    if (brief && spent()) {
        end_with(NoticeKind::BudgetSpent, kBudgetSpent);
        turn.budget_spent = true;
    } else if (brief) {
        Request narrate;
        narrate.system = narrator_system(*game_);
        narrate.messages.push_back(text_message(Role::User, turn.brief));
        narrate.max_tokens = opts_.narrator_max_tokens;

        const int number = turn.model_calls + 1;  // this reply's number
        bool streamed = false;                    // some of its text reached on_text
        bool listener_threw = false;              // on_text threw, so its exception passes on, whatever it is
        // Each piece is made valid as the narration is, so the pieces, joined, are the narration. With
        // no on_text the backend is given no function and does not stream.
        TextFunction on_text;
        if (listener.on_text) {
            on_text = [&listener, number, &streamed, &listener_threw](std::string_view piece) {
                const std::string valid = to_valid_utf8(piece);
                if (valid.empty()) return;
                streamed = true;
                try {
                    listener.on_text(number, valid);
                } catch (...) {
                    listener_threw = true;
                    throw;
                }
            };
        }
        std::optional<Response> reply;
        try {
            reply = roles_.narrator->complete(narrate, on_text);
        } catch (const ModelError& e) {
            if (listener_threw) throw;
            if (streamed && listener.on_discard) listener.on_discard(number);
            if (replay == nullptr) {
                put_back(e.what());
                return turn;
            }
        }
        if (reply) {
            count(*reply, CallOf::Narrator);
            if (reply->stop == StopReason::Refused) {
                // The reply is dropped, so a front-end that was shown some of it removes it.
                if (streamed && listener.on_discard) listener.on_discard(number);
                end_with(NoticeKind::Refused, kRefused);
            } else {
                // Finished, paused or cut short; a tool call in it is ignored. A replay whose
                // narrator's reply is kept has finished (BRIEF-S6-14, choice 5).
                if (replay != nullptr) replay->kept = true;
                narration = text_of(*reply);
                if (reply->stop == StopReason::MaxTokens) add_notice(turn, listener, NoticeKind::CutShort, kCutShort);
            }
        }
    }

    // What the narrator said is kept as valid UTF-8, so the log, the transcript and the player all
    // have the same text.
    turn.narration = to_valid_utf8(narration);
    if (save != nullptr) save->append(text_record(RecordType::Narration, turn.narration));

    // The narration check (BRIEF-S6-12, choices 3 to 5), with no model call, once the narration is
    // saved: a turn with no narration or no brief is not checked. The players' lines are every line
    // played in the save, this turn's included, and the earlier narrations those of every turn that
    // stands in it, this one's not included (BRIEF-S7-07, choice 5): a replay has already left the
    // turn it replaces out of the transcript. Each flag is saved, then told to the listener, and the
    // next turn's fresh part tells the Storyteller of them; a turn with none tells it nothing.
    state_.told.clear();
    if (!turn.narration.empty() && brief) {
        // Players' lines only: an opening or closing turn's instruction line is the engine's.
        std::vector<std::string> lines;
        lines.reserve(state_.transcript.size() + 1);
        std::vector<std::string_view> narrations;  // views into state_.transcript, which the check leaves alone
        narrations.reserve(state_.transcript.size());
        for (const PlayedTurn& played : state_.transcript) {
            if (!played.player.empty()) lines.push_back(played.line);
            narrations.push_back(played.narration);
        }
        if (player_turn) lines.push_back(player_input);
        turn.flags = check_narration(*game_, state_.store, turn.narration, turn.brief, lines, narrations);
        for (const NarrationFlag& flag : turn.flags) {
            if (save != nullptr) save->append(flag_record(number, flag));
            state_.told.push_back(told_line(number, flag.kind, flag.words));
            if (listener.on_flag) listener.on_flag(number, flag.kind, flag.words);
        }
    }

    state_.transcript.push_back(PlayedTurn{player, player_input, turn.narration, std::move(whispers)});

    // The last entity made of the record kind, whatever turn made it, is the one the next opening
    // carries; a closing turn made a record when any of its calls made one (choice 4).
    if (game_->session) {
        bool made_record = false;
        for (const std::string& id : made) {
            const Entity* e = state_.store.find(id);
            if (e == nullptr || e->kind != game_->session->record) continue;
            state_.last_record = id;
            made_record = true;
        }
        if (kind == TurnKind::Closing) state_.closing_made_record = made_record;
    }

    // A replay's snapshot is written by correct(), once its held lines are released.
    if (save != nullptr && replay == nullptr) {
        save->write_snapshot(snapshot_of(state_.store, state_.dice, save->log_lines()));
    }
    state_.scene = scene_after(*game_, state_.store, state_.scene);
    return turn;
}

const Store& Session::store() const {
    return state_.store;
}

const std::string& Session::scene() const {
    return state_.scene;
}

int Session::latest_turn() const {
    return state_.latest_turn;
}

const std::string& Session::summary() const {
    return state_.summary;
}

std::int64_t Session::tokens_used() const {
    return tokens_counted_;
}

std::int64_t Session::tokens_total() const {
    return tokens_total_;
}

std::optional<std::int64_t> Session::ceiling() const {
    return session_ceiling(opts_, *game_);
}

std::vector<StatusLine> visible_status(const Game& game, const Store& store, std::string_view player,
                                       std::string_view scene) {
    std::vector<StatusLine> out;
    for (StatusLine& line : status_lines(game, store, player, scene)) {
        const Entity* entity = store.find(line.entity);
        if (entity == nullptr) continue;  // not reached: status_lines leaves out what the store does not hold
        const std::vector<std::string> viewers = viewers_of_value(game, store, *entity, line.value);
        if (std::find(viewers.begin(), viewers.end(), player) != viewers.end()) out.push_back(std::move(line));
    }
    return out;
}

Session::Session(Session&&) noexcept = default;
Session& Session::operator=(Session&&) noexcept = default;

}  // namespace engine
