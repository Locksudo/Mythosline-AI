// Reading a test case from the loader's Node tree (BRIEF-S1-09, with BRIEF-S2-06's budget keys,
// BRIEF-S4-05's `by`, BRIEF-S6-10's `narrator`, BRIEF-S6-13's sessions: `[opening]`, `close` and
// `open`, BRIEF-S6-14's `correct`, and BRIEF-S7-09's canned failures, `fail`, and `retry`), and
// checking a tool result against what it expects.
//
// Values in [expect] are converted by their declarations as the game builder converts an entity's
// values, with its messages: that code is private to src/game, so it is repeated here against the
// public headers (Node, ValueDecl, check_value). Keep the two alike.
//
// From stage six (BRIEF-S6-05) [expect] may name an entity made in play: an ID no file of the
// experience has is accepted, as an expected entity or as a reference expected there, when its kind
// is declared in the schema and its name follows the rule for names.
#include "test_case.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <json.hpp>

#include "engine/schema.hpp"
#include "engine/store.hpp"

namespace engine::cli {

namespace {

using ojson = nlohmann::ordered_json;  // keys in the order they are written
using IdSet = std::set<std::string, std::less<>>;

const char* const kSceneKind = "scene";
const char* const kSchemaKind = "schema";

// The built-in tool whose call a turn's `narrator` reply follows (BRIEF-S6-10).
const char* const kNarrate = "engine.narrate";

// Whose canned reply a table is: one of the thinker's (`model`), which may call a tool; a summary
// call's, for which `call` and `args` are unknown keys; or the narrator's, which must not hold one.
enum class ReplyOf { Model, Summary, Narrator };

// What a turn's table plays (BRIEF-S6-13, choice 10): a player's line; a session's opening, from
// `[opening]` or a turn with `open = true`; or a closing, a turn with `close = true`. From BRIEF-S6-14
// a turn with `correct` is a correction, which plays no new turn, and from BRIEF-S7-09 one with
// `retry = true` plays the turn that was put back again.
enum class TurnOf { Player, Opening, Closing, Correction, Retry };

// The words of a correction's problems (BRIEF-S6-14, choice 11), as serve refuses a `correct` message.
const char* const kNotAPlayedTurn = "'turn' must be the number of a turn already played";
const char* const kEmptyNote = "'note' must be a string that is not empty";

// The ranges of the budget keys' whole numbers (SessionOptions and Response).
constexpr std::int64_t kLeastContextTokens = 1000;
constexpr std::int64_t kMostTokens = std::numeric_limits<std::int64_t>::max();
constexpr std::int64_t kMostInt = std::numeric_limits<int>::max();

void add(std::vector<Problem>& problems, const SourcePos& pos, std::string message) {
    problems.push_back(Problem{pos, std::move(message)});
}

std::string in_quotes(std::string_view text) {
    return "'" + std::string(text) + "'";
}

bool before(const SourcePos& a, const SourcePos& b) {
    return a.line < b.line || (a.line == b.line && a.column < b.column);
}

// ---- Values, as the game builder reads them (BRIEF-S1-07, checks 4 to 6) ----

// The TOML type of a node as problems name it.
const char* toml_type_name(const Node& node) {
    if (std::holds_alternative<std::int64_t>(node.data)) return "integer";
    if (std::holds_alternative<double>(node.data)) return "float";
    if (std::holds_alternative<bool>(node.data)) return "boolean";
    if (std::holds_alternative<std::string>(node.data)) return "string";
    if (std::holds_alternative<NodeArray>(node.data)) return "array";
    return "table";
}

// "expected <what>, got <TOML type of node>"
std::string expected(std::string_view what, const Node& node) {
    return "expected " + std::string(what) + ", got " + toml_type_name(node);
}

// One node that is not a list, as a value of `kind` (never List).
std::optional<Value> read_scalar(const Node& node, ValueKind kind, std::vector<Problem>& problems) {
    Value out;
    switch (kind) {
        case ValueKind::Integer:
            if (const auto* i = std::get_if<std::int64_t>(&node.data)) {
                out.data.emplace<std::int64_t>(*i);
                return out;
            }
            if (std::holds_alternative<double>(node.data)) {
                add(problems, node.pos, "expected a whole number");
                return std::nullopt;
            }
            break;
        case ValueKind::Boolean:
            if (const auto* b = std::get_if<bool>(&node.data)) {
                out.data.emplace<bool>(*b);
                return out;
            }
            break;
        case ValueKind::Text:
            if (const auto* s = std::get_if<std::string>(&node.data)) {
                out.data.emplace<std::string>(*s);
                return out;
            }
            break;
        case ValueKind::Reference:
            if (const auto* s = std::get_if<std::string>(&node.data)) {
                out.data.emplace<Ref>(Ref{*s});
                return out;
            }
            break;
        case ValueKind::List:
            break;
    }
    add(problems, node.pos, expected(kind_name(kind), node));
    return std::nullopt;
}

// [a-z][a-z0-9_]*: the rule for names (design section 7), which a made entity's name follows too.
bool is_valid_name(std::string_view name) {
    if (name.empty() || name[0] < 'a' || name[0] > 'z') return false;
    for (char c : name) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
    }
    return true;
}

// The loader's words for a name that breaks the rule (src/loader/path_rules.cpp).
std::string bad_name(std::string_view name) {
    return "names must use lower-case letters, digits and underscores, starting with a letter: " + in_quotes(name);
}

// The ID `id` could be an entity made in play: its kind, the part before the first dot, is declared
// in `schema`, and the rest follows the rule for names.
bool could_be_made(std::string_view id, const Schema& schema) {
    const std::size_t dot = id.find('.');
    if (dot == std::string_view::npos) return false;
    return schema.kinds.find(std::string(id.substr(0, dot))) != schema.kinds.end() &&
           is_valid_name(id.substr(dot + 1));
}

// A reference names an existing entity or, when `made` is given, one that could be made in play
// (could_be_made).
bool reference_exists(const Node& node, const Value& v, const IdSet& ids, const Schema* made,
                      std::vector<Problem>& problems) {
    const auto* ref = std::get_if<Ref>(&v.data);
    if (ref == nullptr || ids.find(ref->id) != ids.end()) return true;
    if (made != nullptr && could_be_made(ref->id, *made)) return true;
    add(problems, node.pos, "unknown reference " + in_quotes(ref->id));
    return false;
}

// `node` as a value of `decl`: converted by the declared kind, every reference resolved against
// `ids` (or, with `made`, naming an entity that could be made in play), then check_value for the
// range, whose reason is prefixed with `prefix`. A problem for each failure, at the node or at the
// list element; nullopt if there was any.
std::optional<Value> read_value(const Node& node, const ValueDecl& decl, const IdSet& ids, std::string_view prefix,
                                std::vector<Problem>& problems, const Schema* made = nullptr) {
    Value v;
    bool ok = true;
    if (decl.kind != ValueKind::List) {
        std::optional<Value> scalar = read_scalar(node, decl.kind, problems);
        if (!scalar) return std::nullopt;
        ok = reference_exists(node, *scalar, ids, made, problems);
        v = std::move(*scalar);
    } else {
        const auto* array = std::get_if<NodeArray>(&node.data);
        if (array == nullptr) {
            add(problems, node.pos, expected(kind_name(ValueKind::List), node));
            return std::nullopt;
        }
        if (!decl.items || *decl.items == ValueKind::List) return std::nullopt;  // the builder has reported it
        bool converted = true;
        List items;
        for (const Node& element : array->items) {
            std::optional<Value> e = read_scalar(element, *decl.items, problems);
            if (!e) {
                converted = false;
                continue;
            }
            if (!reference_exists(element, *e, ids, made, problems)) ok = false;
            items.push_back(std::move(*e));
        }
        if (!converted) return std::nullopt;
        v.data.emplace<List>(std::move(items));
    }
    const std::function<bool(std::string_view)> any = [](std::string_view) { return true; };
    const std::string reason = check_value(decl, v, any);
    if (!reason.empty()) {
        add(problems, node.pos, std::string(prefix) + reason);
        ok = false;
    }
    if (!ok) return std::nullopt;
    return v;
}

// ---- JSON ----

std::string dump(const ojson& j) {
    return j.dump(-1, ' ', false, ojson::error_handler_t::replace);
}

// The JSON form of a node: TOML tables become objects (keys in file order), arrays become arrays.
// JSON has no nan or inf, so a float that is not finite is a problem.
bool to_json(const Node& node, ojson& out, std::vector<Problem>& problems) {
    if (const auto* i = std::get_if<std::int64_t>(&node.data)) {
        out = *i;
        return true;
    }
    if (const auto* d = std::get_if<double>(&node.data)) {
        if (!std::isfinite(*d)) {
            add(problems, node.pos, "expected a finite number");
            return false;
        }
        out = *d;
        return true;
    }
    if (const auto* b = std::get_if<bool>(&node.data)) {
        out = *b;
        return true;
    }
    if (const auto* s = std::get_if<std::string>(&node.data)) {
        out = *s;
        return true;
    }
    bool ok = true;
    if (const auto* array = std::get_if<NodeArray>(&node.data)) {
        out = ojson::array();
        for (const Node& item : array->items) {
            ojson j;
            if (!to_json(item, j, problems)) ok = false;
            out.push_back(std::move(j));
        }
        return ok;
    }
    const auto& table = std::get<NodeTable>(node.data);
    out = ojson::object();
    for (std::size_t i = 0; i < table.keys.size() && i < table.values.size(); ++i) {
        ojson j;
        if (!to_json(table.values[i], j, problems)) ok = false;
        out[table.keys[i]] = std::move(j);
    }
    return ok;
}

// The JSON form of a node the reader has already converted once, so it has no problem left.
ojson json_of(const Node& node) {
    ojson j;
    std::vector<Problem> ignored;
    to_json(node, j, ignored);
    return j;
}

// ---- The test case ----

class Reader {
public:
    Reader(const Document& doc, const CheckedExperience& checked, std::vector<Problem>& problems)
        : doc_(doc), checked_(checked), problems_(problems) {
        for (const Document& d : checked.exp.documents) {
            if (d.role == FileRole::Entity && d.kind != kSchemaKind) ids_.insert(d.id);
        }
        for (const Entity& e : checked.game.entities) entities_.emplace(e.id, &e);
    }

    TestCase read() {
        const NodeTable& root = doc_.root;
        const Node* seed = nullptr;
        const Node* dice = nullptr;
        bool turns = false;
        // The opening is played first, so it is read first, wherever it stands: the turns that may follow
        // it, and the numbers a correction may name, depend on what came of it.
        const Node* const opening = root.find("opening");
        if (opening != nullptr) read_opening(*opening);
        for (std::size_t i = 0; i < root.keys.size() && i < root.values.size(); ++i) {
            const std::string& key = root.keys[i];
            const Node& node = root.values[i];
            if (key == "start") {
                read_start(node);
            } else if (key == "seed") {
                seed = &node;
                read_seed(node);
            } else if (key == "dice") {
                dice = &node;
                read_dice(node);
            } else if (key == "turn") {
                turns = true;
                turn_pos_ = node.key_pos;
                read_turns(node);
            } else if (key == "opening") {
                // Read above.
            } else if (key == "expect") {
                read_expect(node);
            } else if (read_budget_key(key, node, case_.budget)) {
                // context_tokens or session_tokens
            } else if (key == "context_at_most") {
                case_.context_at_most = read_whole(node, key, 0, kMostTokens);
            } else {
                add(problems_, node.key_pos, "unknown key " + in_quotes(key));
            }
        }
        if (seed != nullptr && dice != nullptr) {
            const Node& later = before(seed->key_pos, dice->key_pos) ? *dice : *seed;
            add(problems_, later.key_pos, "'seed' and 'dice' cannot both be given");
        } else if (seed == nullptr && dice == nullptr) {
            add(problems_, at_file(), "missing key 'seed' or 'dice'");
        } else if (dice != nullptr) {
            // A save keeps the dice's seed and state, not a list.
            for (const SourcePos& pos : resumes_) add(problems_, pos, "'resume' needs 'seed': a save keeps only seeded dice");
        }
        if (!turns) add(problems_, at_file(), "missing key 'turn'");
        // An experience with [session] opens each session first (BRIEF-S6-13, choice 10).
        if (turns && opening == nullptr && checked_.game.session) {
            add(problems_, turn_pos_, "the session opens first: give its replies in '[opening]'");
        }
        return std::move(case_);
    }

private:
    SourcePos at_file() const {
        return SourcePos{doc_.path, 1, 1};
    }

    bool read_text(const Node& node, std::string& out) {
        if (const auto* s = std::get_if<std::string>(&node.data)) {
            out = *s;
            return true;
        }
        add(problems_, node.pos, expected(kind_name(ValueKind::Text), node));
        return false;
    }

    // As the game builder reads experience.toml's `start`.
    void read_start(const Node& node) {
        const auto* id = std::get_if<std::string>(&node.data);
        if (id == nullptr) {
            add(problems_, node.pos, expected(kind_name(ValueKind::Reference), node));
            return;
        }
        const Document* found = checked_.exp.find(*id);
        if (found == nullptr) {
            add(problems_, node.pos, "unknown reference " + in_quotes(*id));
        } else if (found->kind != kSceneKind) {
            add(problems_, node.pos, in_quotes(*id) + " is not a scene");
        } else {
            case_.start = *id;
        }
    }

    // A whole number from `least` to `most`, read as `seed` is: a range problem's message is
    // prefixed with "<key>: ". Nothing after a problem.
    std::optional<std::int64_t> read_whole(const Node& node, const std::string& key, std::int64_t least,
                                           std::int64_t most) {
        ValueDecl decl;
        decl.name = key;
        decl.kind = ValueKind::Integer;
        decl.min = least;
        decl.max = most;
        if (std::optional<Value> v = read_value(node, decl, ids_, key + ": ", problems_)) {
            return std::get<std::int64_t>(v->data);
        }
        return std::nullopt;
    }

    // `context_tokens` or `session_tokens`, at the top level or in a turn's `resume` table, into
    // `budget`. False if `key` is neither, so the caller reports it.
    bool read_budget_key(const std::string& key, const Node& node, TestBudget& budget) {
        if (key == "context_tokens") {
            budget.context_tokens = read_whole(node, key, kLeastContextTokens, kMostTokens);
            return true;
        }
        if (key == "session_tokens") {
            budget.session_tokens = read_whole(node, key, 1, kMostTokens);
            return true;
        }
        return false;
    }

    void read_seed(const Node& node) {
        ValueDecl decl;
        decl.name = "seed";
        decl.kind = ValueKind::Integer;
        decl.min = 0;
        if (std::optional<Value> v = read_value(node, decl, ids_, "seed: ", problems_)) {
            case_.seed = static_cast<std::uint64_t>(std::get<std::int64_t>(v->data));
        }
    }

    void read_dice(const Node& node) {
        const auto* array = std::get_if<NodeArray>(&node.data);
        if (array == nullptr) {
            add(problems_, node.pos, expected(kind_name(ValueKind::List), node));
            return;
        }
        // Any value an int holds: one outside 1..sides is the DiceError of the roll that uses it.
        ValueDecl face;
        face.name = "dice";
        face.kind = ValueKind::Integer;
        face.min = std::numeric_limits<int>::min();
        face.max = std::numeric_limits<int>::max();
        for (const Node& item : array->items) {
            if (std::optional<Value> v = read_value(item, face, ids_, "dice: ", problems_)) {
                case_.dice.push_back(static_cast<int>(std::get<std::int64_t>(v->data)));
            }
        }
    }

    void read_turns(const Node& node) {
        const auto* array = std::get_if<NodeArray>(&node.data);
        if (array == nullptr) {
            add(problems_, node.key_pos, "'turn' must be an array of tables");
            return;
        }
        if (array->items.empty()) {
            add(problems_, node.key_pos, "'turn' must hold at least one turn");
            return;
        }
        int k = 0;
        for (const Node& item : array->items) {
            ++k;
            if (!std::holds_alternative<NodeTable>(item.data)) {
                add(problems_, item.pos, "'turn' must be an array of tables");
                after_closing_ = false;
                continue;
            }
            read_turn(item, k, static_cast<std::size_t>(k) == array->items.size());
        }
    }

    // [opening] (BRIEF-S6-13, choice 10): the session's opening, read as a turn whose replies are
    // numbered as turn 0's, for an experience with [session] only.
    void read_opening(const Node& node) {
        if (!std::holds_alternative<NodeTable>(node.data)) {
            add(problems_, node.key_pos, "'opening' must be a table");
            return;
        }
        if (!checked_.game.session) {
            add(problems_, node.key_pos, "'[opening]' is for an experience with [session]");
            return;
        }
        case_.opening = read_turn_table(node, 0, TurnOf::Opening);
        turn_read(TurnOf::Opening, case_.opening->fails());
    }

    // What comes of a turn of kind `of` (BRIEF-S7-09, choice 10), as far as the test case says: one a call
    // of which `fails` is put back, so it plays none, and waits; any other plays one, which lets a turn
    // that waited go. A retried turn plays what waited. A correction plays none, and changes nothing.
    void turn_read(TurnOf of, bool fails) {
        if (of == TurnOf::Correction) return;
        if (of == TurnOf::Retry) of = waiting_.value_or(TurnOf::Player);  // with none waiting, the test fails there
        after_closing_ = of == TurnOf::Closing && !fails;
        if (fails) {
            waiting_ = of;
        } else {
            waiting_.reset();
            ++played_;
        }
    }

    // `close` or `open` (BRIEF-S6-13, choice 10), or `retry` (BRIEF-S7-09, choice 9): true, or else a
    // problem at the key. False if it is left out or is not true.
    bool read_true(const NodeTable& table, const char* key) {
        const Node* node = table.find(key);
        if (node == nullptr) return false;
        const auto* b = std::get_if<bool>(&node->data);
        if (b != nullptr && *b) return true;
        add(problems_, node->key_pos, in_quotes(key) + " must be true");
        return false;
    }

    // One [[turn]]: a player's line, or from BRIEF-S6-13 a closing (`close = true`) or, in the turn
    // after a closing turn, the next session's opening (`open = true`), or from BRIEF-S7-09 the turn that
    // was put back, played again (`retry = true`). `last` is whether it is the test case's last turn.
    void read_turn(const Node& node, int k, bool last) {
        const NodeTable& table = std::get<NodeTable>(node.data);
        const bool sessions = checked_.game.session.has_value();
        const bool after_closing = after_closing_;
        const bool close = read_true(table, "close");
        const bool open = read_true(table, "open");
        const bool retry = read_true(table, "retry");
        after_closing_ = false;

        // A close with no [session] plays no turn: it takes nothing but `close`, and ends the test case.
        if (close && !sessions && !retry) {
            for (std::size_t i = 0; i < table.keys.size() && i < table.values.size(); ++i) {
                if (table.keys[i] == "close") continue;
                add(problems_, table.values[i].key_pos,
                    "with no [session], a closing turn takes no " + in_quotes(table.keys[i]));
            }
            if (!last) {
                add(problems_, table.find("close")->key_pos, "with no [session], a closing turn must be the last");
            }
            TestTurn turn;
            turn.pos = node.pos;
            turn.model_pos = turn.summary_pos = turn.folded_pos = turn.notices_pos = node.pos;
            turn.budget_spent_pos = turn.by_pos = turn.narrator_pos = node.pos;
            turn.close = true;
            case_.turns.push_back(std::move(turn));
            return;
        }

        // The turn after a closing turn opens the next session; no other turn may. A turn with both
        // `close` and `open` is read as a closing turn, which takes no `open`. A turn with `correct`
        // that is neither is a correction (BRIEF-S6-14). A turn with `retry` is read as a retried turn,
        // which takes none of the three (BRIEF-S7-09, choice 9).
        TurnOf of = retry ? TurnOf::Retry : close ? TurnOf::Closing : TurnOf::Player;
        if (after_closing) {
            if (open && of == TurnOf::Player) {
                of = TurnOf::Opening;
            } else if (table.find("open") == nullptr) {
                add(problems_, node.pos, "the turn after a closing turn must have open = true");
            }
        } else if (open && !retry) {
            add(problems_, table.find("open")->key_pos, "'open' is only for the turn after a closing turn");
        }
        // Nothing is played before an opening that was put back (BRIEF-S7-09, choice 10).
        if (waiting_ == TurnOf::Opening && !retry) {
            add(problems_, node.pos, "the turn after an opening whose call fails must have retry = true");
        }
        if (of == TurnOf::Player && table.find("correct") != nullptr) of = TurnOf::Correction;
        case_.turns.push_back(read_turn_table(node, k, of));
        turn_read(of, case_.turns.back().fails());  // a closing with no [session] returned above
    }

    // The keys a turn of kind `of` refuses, each with the reason (BRIEF-S6-13, choice 10): an
    // opening takes no player's keys, and neither `close` nor, in [opening], `resume` or `open`; a
    // closing takes no player's keys, and neither `resume` nor `open`. A correction takes no `player`,
    // and nothing of a fold, which it never makes (BRIEF-S6-14, choice 11). A retried turn takes no key
    // that says what is played, since that is the turn that waits (BRIEF-S7-09, choice 9). Empty if `key`
    // is allowed.
    static std::string refused_key(TurnOf of, bool table_of_opening, const std::string& key) {
        if (of == TurnOf::Correction) {
            const bool refused = key == "player" || key == "summary" || key == "folded";
            return refused ? "a correction takes no " + in_quotes(key) : std::string();
        }
        static const char* const kPlayerKeys[] = {"player", "by", "correct"};
        bool refused = false;
        for (const char* k : kPlayerKeys) refused = refused || key == k;
        if (of == TurnOf::Retry) {
            refused = refused || key == "close" || key == "open";
            return refused ? "a retried turn takes no " + in_quotes(key) : std::string();
        }
        if (of == TurnOf::Opening) {
            refused = refused || key == "close" ||
                      (table_of_opening && (key == "resume" || key == "open" || key == "retry"));
            return refused ? "an opening takes no " + in_quotes(key) : std::string();
        }
        if (of == TurnOf::Closing) {
            refused = refused || key == "resume" || key == "open";
            return refused ? "a closing turn takes no " + in_quotes(key) : std::string();
        }
        return "";
    }

    // A turn's table, read as a turn of kind `of` (`k` is 0 for [opening]): a player's turn needs
    // `player` (and `by` at a table of more than one); an opening, a closing or a retried turn has no
    // player's line. Each needs `model` unless the session's ceiling stops its call.
    TestTurn read_turn_table(const Node& node, int k, TurnOf of) {
        const NodeTable& table = std::get<NodeTable>(node.data);
        const bool table_of_opening = k == 0;  // [opening], not a turn with open = true
        TestTurn turn;
        turn.close = of == TurnOf::Closing;
        turn.open = of == TurnOf::Opening && !table_of_opening;
        turn.retry = of == TurnOf::Retry;
        turn.pos = node.pos;
        turn.model_pos = node.pos;
        turn.summary_pos = node.pos;
        turn.folded_pos = node.pos;
        turn.notices_pos = node.pos;
        turn.budget_spent_pos = node.pos;
        turn.by_pos = node.pos;
        bool player = false;
        const Node* narrator = nullptr;  // the turn's `narrator`, if given
        bool by = false;
        bool model = false;
        const Node* no_reply = nullptr;  // a `model` that is an empty array
        for (std::size_t i = 0; i < table.keys.size() && i < table.values.size(); ++i) {
            const std::string& key = table.keys[i];
            const Node& value = table.values[i];
            if (const std::string refused = refused_key(of, table_of_opening, key); !refused.empty()) {
                add(problems_, value.key_pos, refused);
            } else if (key == "close" || key == "open" || key == "retry") {
                // Read by read_turn: true, or a problem there.
            } else if (key == "player") {
                player = true;
                read_text(value, turn.player);
            } else if (key == "by") {
                by = true;
                turn.by_pos = value.key_pos;
                read_by(value, turn);
            } else if (key == "model") {
                model = true;
                turn.model_pos = value.key_pos;
                if (!read_model(value, k, turn)) no_reply = &value;
            } else if (key == "results") {
                read_results(value, turn);
            } else if (key == "summary") {
                turn.summary_pos = value.key_pos;
                read_summary(value, turn);
            } else if (key == "folded") {
                turn.folded_pos = value.key_pos;
                if (const std::optional<std::int64_t> n = read_whole(value, key, 0, kMostInt)) {
                    turn.folded = static_cast<int>(*n);
                }
            } else if (key == "notices") {
                turn.notices_pos = value.key_pos;
                read_notices(value, turn);
            } else if (key == "budget_spent") {
                turn.budget_spent_pos = value.key_pos;
                if (const std::optional<Value> b = read_scalar(value, ValueKind::Boolean, problems_)) {
                    turn.budget_spent = std::get<bool>(b->data);
                }
            } else if (key == "resume") {
                read_resume(value, k == 1 && of != TurnOf::Retry, turn);
            } else if (key == "narrator") {
                narrator = &value;
                turn.narrator_pos = value.key_pos;
                read_narrator(value, k, turn);
            } else if (key == "correct" && of == TurnOf::Correction) {
                read_correct(value, turn);
            } else {
                add(problems_, value.key_pos, "unknown key " + in_quotes(key));
            }
        }
        // An opening or a closing plays no player's line (BRIEF-S6-13, choice 10), and a correction
        // replays the line of the turn it corrects, if any (BRIEF-S6-14).
        const bool player_turn = of == TurnOf::Player;
        const bool correction = of == TurnOf::Correction;
        if (!player && player_turn) add(problems_, node.pos, "missing key 'player'");
        // A turn may leave out its player only when the experience has one (design section 16); a
        // correction names its player as a turn does.
        const std::vector<std::string>& players = checked_.game.players;
        if (!by && (player_turn || correction)) {
            if (players.size() == 1) {
                turn.by = players.front();
            } else {
                add(problems_, node.pos,
                    "missing key 'by': every turn of an experience with more than one player character names its "
                    "player");
            }
        }
        // A turn that the session's ceiling stops makes no call, so it needs no reply; nor does a
        // correction recorded only, and the replay's replies are left to be counted when it is played.
        if (!turn.budget_spent && !correction) {
            if (!model) add(problems_, node.pos, "missing key 'model'");
            if (no_reply != nullptr) add(problems_, no_reply->key_pos, "'model' must hold at least one reply");
        }
        // The narrator is called only once the thinker hands over a brief (BRIEF-S6-10, choice 13).
        if (narrator == nullptr) {
            turn.narrator_pos = turn.model_pos;
        } else if (!calls_narrate(turn.replies)) {
            add(problems_, narrator->key_pos, "'narrator' needs a call to engine.narrate in 'model'");
        }
        return turn;
    }

    // A correction's `correct` (BRIEF-S6-14, choice 11): a table of `turn`, a whole number from 1 and
    // no more than the turns played before it ([opening] is turn 1, and a turn that is put back plays
    // none), and `note`, a text that is not empty once spaces are trimmed. A problem is at its key: at
    // `correct`'s, when the key is missing.
    void read_correct(const Node& node, TestTurn& turn) {
        const auto* table = std::get_if<NodeTable>(&node.data);
        if (table == nullptr) {
            add(problems_, node.key_pos, "'correct' must be a table");
            return;
        }
        TestCorrection out;
        bool ok = true;
        const Node* number = table->find("turn");
        const auto* whole = number != nullptr ? std::get_if<std::int64_t>(&number->data) : nullptr;
        if (whole == nullptr || *whole < 1 || *whole > kMostInt) {
            add(problems_, number != nullptr ? number->key_pos : node.key_pos, kNotAPlayedTurn);
            ok = false;
        } else {
            out.turn = static_cast<int>(*whole);
            if (out.turn > played_) add(problems_, number->key_pos, kNotAPlayedTurn);
        }
        const Node* note = table->find("note");
        const auto* text = note != nullptr ? std::get_if<std::string>(&note->data) : nullptr;
        if (text == nullptr || text->find_first_not_of(" \t") == std::string::npos) {
            add(problems_, note != nullptr ? note->key_pos : node.key_pos, kEmptyNote);
            ok = false;
        } else {
            out.note = *text;
        }
        for (std::size_t i = 0; i < table->keys.size() && i < table->values.size(); ++i) {
            if (table->keys[i] != "turn" && table->keys[i] != "note") {
                add(problems_, table->values[i].key_pos, "unknown key " + in_quotes(table->keys[i]));
            }
        }
        if (ok) turn.correct = std::move(out);
    }

    // A turn's `by`, read as the game builder reads experience.toml's `start`: a reference, here to
    // one of the player characters.
    void read_by(const Node& node, TestTurn& turn) {
        const auto* id = std::get_if<std::string>(&node.data);
        if (id == nullptr) {
            add(problems_, node.pos, expected(kind_name(ValueKind::Reference), node));
            return;
        }
        const std::vector<std::string>& players = checked_.game.players;
        if (std::find(players.begin(), players.end(), *id) == players.end()) {
            add(problems_, node.pos, in_quotes(*id) + " is not a player character of this experience");
            return;
        }
        turn.by = *id;
    }

    // False if `model` is an empty array, which only a turn with budget_spent may have.
    bool read_model(const Node& node, int k, TestTurn& turn) {
        const auto* array = std::get_if<NodeArray>(&node.data);
        if (array == nullptr) {
            add(problems_, node.key_pos, "'model' must be an array of tables");
            return true;
        }
        if (array->items.empty()) return false;
        int n = 0;
        SourcePos failed;  // the `fail` key of the canned failure read, if any
        for (const Node& item : array->items) {
            ++n;
            if (!std::holds_alternative<NodeTable>(item.data)) {
                add(problems_, item.pos, "'model' must be an array of tables");
                continue;
            }
            if (turn.model_failure) {
                add(problems_, failed, "a canned failure must be the last reply of 'model'");
                turn.model_failure.reset();  // reported once; the replies after it are read as usual
            }
            if (is_failure(item)) {
                failed = std::get<NodeTable>(item.data).find("fail")->key_pos;
                turn.model_failure = read_failure(item);
            } else {
                turn.replies.push_back(read_reply(item, k, n, ReplyOf::Model));
            }
        }
        return true;
    }

    // Whether a canned reply is a failure (BRIEF-S7-09, choice 8): a table with the key `fail`.
    static bool is_failure(const Node& node) {
        const auto* table = std::get_if<NodeTable>(&node.data);
        return table != nullptr && table->find("fail") != nullptr;
    }

    // A canned failure: `fail`, a text that is not empty, and no other key. Returns its text, or an empty
    // one after a problem.
    std::string read_failure(const Node& node) {
        const NodeTable& table = std::get<NodeTable>(node.data);
        std::string reason;
        for (std::size_t i = 0; i < table.keys.size() && i < table.values.size(); ++i) {
            const Node& value = table.values[i];
            if (table.keys[i] != "fail") {
                add(problems_, value.key_pos, "a canned failure takes no " + in_quotes(table.keys[i]));
                continue;
            }
            if (const auto* text = std::get_if<std::string>(&value.data)) reason = *text;
            if (reason.empty()) add(problems_, value.key_pos, "'fail' must be a text that is not empty");
        }
        return reason;
    }

    // The reply to the summary call: a canned reply with no tool call, or a failure.
    void read_summary(const Node& node, TestTurn& turn) {
        if (!std::holds_alternative<NodeTable>(node.data)) {
            add(problems_, node.key_pos, "'summary' must be a table");
            return;
        }
        if (is_failure(node)) {
            turn.summary_failure = read_failure(node);
            return;
        }
        turn.summary = read_reply(node, 0, 0, ReplyOf::Summary);
    }

    // The narrator's canned reply (BRIEF-S6-10, choice 13): a text, or a table read as a canned reply
    // of `model` is, but with no `call` or `args`; or a failure.
    void read_narrator(const Node& node, int k, TestTurn& turn) {
        if (const auto* text = std::get_if<std::string>(&node.data)) {
            Response reply;
            reply.content.emplace_back(TextBlock{*text});
            reply.stop = StopReason::Finished;
            turn.narrator = std::move(reply);
            return;
        }
        if (!std::holds_alternative<NodeTable>(node.data)) {
            add(problems_, node.key_pos, "'narrator' must be a text or a table");
            return;
        }
        if (is_failure(node)) {
            turn.narrator_failure = read_failure(node);
            return;
        }
        turn.narrator = read_reply(node, k, 0, ReplyOf::Narrator);
    }

    // Whether one of `replies` calls engine.narrate.
    static bool calls_narrate(const std::vector<Response>& replies) {
        for (const Response& reply : replies) {
            for (const Block& block : reply.content) {
                const auto* call = std::get_if<ToolCall>(&block);
                if (call != nullptr && call->name == kNarrate) return true;
            }
        }
        return false;
    }

    void read_notices(const Node& node, TestTurn& turn) {
        const auto* array = std::get_if<NodeArray>(&node.data);
        if (array == nullptr) {
            add(problems_, node.pos, expected(kind_name(ValueKind::List), node));
            return;
        }
        std::vector<std::string> notices;
        bool ok = true;
        for (const Node& item : array->items) {
            std::string s;
            if (read_text(item, s)) {
                notices.push_back(std::move(s));
            } else {
                ok = false;
            }
        }
        if (ok) turn.notices = std::move(notices);
    }

    // `true`, or a table of `context_tokens` and `session_tokens` that replace the test case's own.
    // `too_early` is whether nothing has been played that a save could hold: on the first turn, unless it
    // plays an opening that was put back again.
    void read_resume(const Node& node, bool too_early, TestTurn& turn) {
        TestBudget budget;
        const auto* flag = std::get_if<bool>(&node.data);
        if (const auto* table = std::get_if<NodeTable>(&node.data)) {
            for (std::size_t i = 0; i < table->keys.size() && i < table->values.size(); ++i) {
                const std::string& key = table->keys[i];
                const Node& value = table->values[i];
                if (!read_budget_key(key, value, budget)) add(problems_, value.key_pos, "unknown key " + in_quotes(key));
            }
        } else if (flag == nullptr || !*flag) {
            add(problems_, node.key_pos, "'resume' must be true or a table");
            return;
        }
        if (too_early) add(problems_, node.key_pos, "'resume' cannot be given on the first turn");
        resumes_.push_back(node.key_pos);
        turn.resume = budget;
    }

    // One canned reply: a TextBlock if `text` is given, then a ToolCall `call_<k>_<n>` if `call` is.
    // In a summary reply `call` and `args` are unknown keys, and in the narrator's each is a problem
    // of its own.
    Response read_reply(const Node& node, int k, int n, ReplyOf of) {
        const bool calls = of == ReplyOf::Model;
        const NodeTable& table = std::get<NodeTable>(node.data);
        std::optional<std::string> text;
        std::optional<std::string> call;
        const Node* args = nullptr;
        std::optional<StopReason> stop;
        std::optional<std::int64_t> input_tokens;
        std::optional<std::int64_t> output_tokens;
        for (std::size_t i = 0; i < table.keys.size() && i < table.values.size(); ++i) {
            const std::string& key = table.keys[i];
            const Node& value = table.values[i];
            std::string s;
            if (of == ReplyOf::Narrator && (key == "call" || key == "args")) {
                add(problems_, value.key_pos, "'narrator' must not hold a call");
            } else if (key == "text") {
                if (read_text(value, s)) text = std::move(s);
            } else if (key == "call" && calls) {
                if (read_text(value, s)) call = std::move(s);
            } else if (key == "args" && calls) {
                if (std::holds_alternative<NodeTable>(value.data)) {
                    args = &value;
                } else {
                    add(problems_, value.key_pos, "'args' must be a table");
                }
            } else if (key == "stop") {
                read_stop(value, stop);
            } else if (key == "input_tokens") {
                input_tokens = read_whole(value, key, 0, kMostInt);
            } else if (key == "output_tokens") {
                output_tokens = read_whole(value, key, 0, kMostInt);
            } else {
                add(problems_, value.key_pos, "unknown key " + in_quotes(key));
            }
        }
        if (args != nullptr && table.find("call") == nullptr) add(problems_, args->key_pos, "'args' needs 'call'");

        Response reply;
        if (input_tokens) reply.input_tokens = static_cast<int>(*input_tokens);
        if (output_tokens) reply.output_tokens = static_cast<int>(*output_tokens);
        if (text) reply.content.emplace_back(TextBlock{*text});
        if (call) {
            ojson j = ojson::object();
            if (args != nullptr) to_json(*args, j, problems_);
            ToolCall tool;
            tool.id = "call_" + std::to_string(k) + "_" + std::to_string(n);
            tool.name = *call;
            tool.args_json = dump(j);
            reply.content.emplace_back(std::move(tool));
        }
        reply.stop = stop ? *stop : (call ? StopReason::ToolUse : StopReason::Finished);
        return reply;
    }

    void read_stop(const Node& node, std::optional<StopReason>& stop) {
        std::string s;
        if (!read_text(node, s)) return;
        if (s == "refused") {
            stop = StopReason::Refused;
        } else if (s == "paused") {
            stop = StopReason::Paused;
        } else if (s == "max_tokens") {
            stop = StopReason::MaxTokens;
        } else {
            add(problems_, node.pos, "unknown stop reason " + in_quotes(s) + "; expected 'refused', 'paused' or 'max_tokens'");
        }
    }

    void read_results(const Node& node, TestTurn& turn) {
        const auto* array = std::get_if<NodeArray>(&node.data);
        if (array == nullptr) {
            add(problems_, node.key_pos, "'results' must be an array of tables");
            return;
        }
        for (const Node& item : array->items) {
            if (!std::holds_alternative<NodeTable>(item.data)) {
                add(problems_, item.pos, "'results' must be an array of tables");
                continue;
            }
            ojson ignored;
            to_json(item, ignored, problems_);  // a value with no JSON form is a problem now, not a failure later
            turn.results.push_back(&item);
        }
    }

    // "<entity ID>.<value name>" = <value>: the entity ID is the first two dot-separated parts. The
    // entity is one of the game's, or else one that could be made in play: of a declared kind, with
    // a name that follows the rule for names (BRIEF-S6-05).
    void read_expect(const Node& node) {
        const auto* table = std::get_if<NodeTable>(&node.data);
        if (table == nullptr) {
            add(problems_, node.key_pos, "'expect' must be a table");
            return;
        }
        for (std::size_t i = 0; i < table->keys.size() && i < table->values.size(); ++i) {
            const std::string& key = table->keys[i];
            const Node& value = table->values[i];
            const std::size_t first = key.find('.');
            const std::size_t second = first == std::string::npos ? std::string::npos : key.find('.', first + 1);
            if (second == std::string::npos) {
                if (std::holds_alternative<NodeTable>(value.data)) {
                    add(problems_, value.key_pos,
                        in_quotes(key) + " is a table; to name a value with a dot, quote the key, as in "
                                         "\"character.player.hunger\" = 2");
                } else {
                    add(problems_, value.key_pos,
                        in_quotes(key) + " does not name a value; write \"<entity ID>.<value name>\"");
                }
                continue;
            }
            ExpectedValue e;
            e.key = key;
            e.entity = key.substr(0, second);
            e.value = key.substr(second + 1);
            e.pos = value.key_pos;
            const Schema& schema = checked_.game.schema;
            std::string kind;
            if (const auto entity = entities_.find(e.entity); entity != entities_.end()) {
                kind = entity->second->kind;
            } else {
                kind = key.substr(0, first);
                if (schema.kinds.find(kind) == schema.kinds.end()) {
                    add(problems_, value.key_pos, "unknown entity " + in_quotes(e.entity));
                    continue;
                }
                const std::string name = key.substr(first + 1, second - first - 1);
                if (!is_valid_name(name)) {
                    add(problems_, value.key_pos, bad_name(name));
                    continue;
                }
            }
            const ValueDecl* decl = schema.find(kind, e.value);
            if (decl == nullptr) {
                add(problems_, value.key_pos, in_quotes(e.value) + " is not a value of kind " + in_quotes(kind));
                continue;
            }
            if (std::optional<Value> v = read_value(value, *decl, ids_, key + ": ", problems_, &schema)) {
                e.expected = std::move(*v);
                case_.expect.push_back(std::move(e));
            }
        }
    }

    const Document& doc_;
    const CheckedExperience& checked_;
    std::vector<Problem>& problems_;
    IdSet ids_;                                      // what a reference may name: every ID but a schema's
    std::map<std::string, const Entity*> entities_;  // the game's entities, by ID
    std::vector<SourcePos> resumes_;                 // the key of every `resume` read
    SourcePos turn_pos_;                             // the `turn` key
    bool after_closing_ = false;    // the turn read last is a closing turn that ends its session (BRIEF-S6-13)
    int played_ = 0;                // the turns played so far, [opening] included (BRIEF-S6-14)
    std::optional<TurnOf> waiting_;  // the kind of the turn that was put back and waits (BRIEF-S7-09)
    TestCase case_;
};

// ---- Results ----

void mismatch(const Node& want, const std::string& path, const std::string& got, const std::string& prefix,
              std::vector<Problem>& failures) {
    const std::string what = path.empty() ? std::string() : path + " = ";
    add(failures, want.key_pos, prefix + "expected " + what + dump(json_of(want)) + ", got " + got);
}

// Every key of an expected table must be present with an equal value, recursively; other keys are
// ignored. Arrays must have the same length, element by element under the same rule. Numbers are
// compared by value, so 2 and 2.0 are equal.
void compare(const Node& want, const ojson& got, const std::string& path, const std::string& prefix,
             std::vector<Problem>& failures) {
    if (const auto* table = std::get_if<NodeTable>(&want.data)) {
        if (!got.is_object()) {
            mismatch(want, path, dump(got), prefix, failures);
            return;
        }
        for (std::size_t i = 0; i < table->keys.size() && i < table->values.size(); ++i) {
            const std::string& key = table->keys[i];
            const Node& child = table->values[i];
            const std::string child_path = path.empty() ? key : path + "." + key;
            const auto it = got.find(key);
            if (it == got.end()) {
                mismatch(child, child_path, "nothing", prefix, failures);
            } else {
                compare(child, *it, child_path, prefix, failures);
            }
        }
        return;
    }
    if (const auto* array = std::get_if<NodeArray>(&want.data)) {
        if (!got.is_array() || got.size() != array->items.size()) {
            mismatch(want, path, dump(got), prefix, failures);
            return;
        }
        for (std::size_t n = 0; n < array->items.size(); ++n) {
            compare(array->items[n], got[n], path + "[" + std::to_string(n + 1) + "]", prefix, failures);
        }
        return;
    }
    if (json_of(want) != got) mismatch(want, path, dump(got), prefix, failures);
}

}  // namespace

TestCase read_test_case(const Document& doc, const CheckedExperience& checked, std::vector<Problem>& problems) {
    return Reader(doc, checked, problems).read();
}

void queue_replies(const TestTurn& turn, ScriptedRoles& backends) {
    if (turn.summary) backends.summary.push(*turn.summary);
    if (turn.summary_failure) backends.summary.push_failure(*turn.summary_failure);
    for (const Response& reply : turn.replies) backends.thinker.push(reply);
    if (turn.model_failure) backends.thinker.push_failure(*turn.model_failure);
    if (turn.narrator) backends.narrator.push(*turn.narrator);
    if (turn.narrator_failure) backends.narrator.push_failure(*turn.narrator_failure);
}

void check_result(const Node& expected, const std::string* actual, const std::string& prefix,
                  std::vector<Problem>& failures) {
    if (actual == nullptr) {
        // Each expected key is missing, at its own position; an empty table has none to name.
        const auto* table = std::get_if<NodeTable>(&expected.data);
        if (table != nullptr && !table->keys.empty()) {
            compare(expected, ojson::object(), "", prefix, failures);
        } else {
            mismatch(expected, "", "nothing", prefix, failures);
        }
        return;
    }
    ojson got = ojson::parse(*actual, nullptr, false);
    if (got.is_discarded()) got = *actual;  // the session always writes JSON; compared as text if not
    compare(expected, got, "", prefix, failures);
}

std::string json_array(const std::vector<std::string>& items) {
    ojson j = ojson::array();
    for (const std::string& item : items) j.push_back(item);
    return dump(j);
}

}  // namespace engine::cli
