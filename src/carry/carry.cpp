// Carrying a save over (design section 9, D-092; BRIEF-S7-11). Three steps: the old store and dice are
// rebuilt from the old save, with no schema, since the files it was made with are gone; what play
// changed is read from the log; and the new store is made from the files as they now stand, with what
// play changed put back wherever they still allow it. The log itself is kept whole, so a session
// continued from the new save finds every turn, whisper, correction and count where it was.
#include "engine/carry.hpp"

#include <algorithm>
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

#include "engine/dice.hpp"
#include "engine/schema.hpp"
#include "engine/store.hpp"
#include "engine/value.hpp"

namespace engine {

namespace {

using json = nlohmann::json;
using Entities = std::map<std::string, Entity>;              // by ID, as a snapshot holds them
using ValueKey = std::pair<std::string, std::string>;        // an entity's ID and a value's name
using Exists = std::function<bool(std::string_view)>;

const char* const kSceneKind = "scene";
const char* const kSessionTable = "[session]";

// The most characters of a value that a line of the report shows.
constexpr std::size_t kShownCharacters = 60;

std::string in_quotes(std::string_view s) {
    return "'" + std::string(s) + "'";
}

// ---- The old save ----

[[noreturn]] void does_not_replay(std::size_t line, const std::string& reason) {
    throw SaveError("the save does not replay: log line " + std::to_string(line) + ": " + reason,
                    SaveProblem::Unreadable);
}

// Applies `op`, which the engine accepted once, to a table with no schema (choice 2). Returns "", or why
// it cannot be done at all, which only a damaged log brings about.
std::string apply(Entities& entities, const Op& op) {
    if (op.type == OpType::Create) {
        const bool added = entities.emplace(op.entity, Entity{op.entity, op.kind, op.values}).second;
        return added ? "" : in_quotes(op.entity) + " is already taken";
    }
    const std::string where = op.entity + "." + op.value + ": ";
    const auto entity = entities.find(op.entity);
    if (entity == entities.end()) return where + "unknown entity " + in_quotes(op.entity);
    const auto slot = entity->second.values.find(op.value);
    if (slot == entity->second.values.end()) {
        return where + in_quotes(op.value) + " is not a value of " + in_quotes(op.entity);
    }
    Value& now = slot->second;
    if (op.type == OpType::Set) {
        now = op.arg;
        return "";
    }
    if (op.type == OpType::Adjust) {
        auto* number = std::get_if<std::int64_t>(&now.data);
        const auto* amount = std::get_if<std::int64_t>(&op.arg.data);
        if (number == nullptr || amount == nullptr) return where + "only an integer is adjusted, by an integer";
        constexpr std::int64_t kMost = std::numeric_limits<std::int64_t>::max();
        constexpr std::int64_t kLeast = std::numeric_limits<std::int64_t>::min();
        if (*amount > 0 ? *number > kMost - *amount : *number < kLeast - *amount) {
            return where + "the result does not fit in 64 bits";
        }
        *number += *amount;
        return "";
    }
    auto* list = std::get_if<List>(&now.data);
    if (list == nullptr) return where + "it is not a list";
    if (op.type == OpType::Add) {
        list->push_back(op.arg);
        return "";
    }
    const auto item = std::find(list->begin(), list->end(), op.arg);  // Remove: the first equal to it
    if (item == list->end()) return where + in_quotes(to_display(op.arg)) + " is not in the list";
    list->erase(item);
    return "";
}

// The old store and dice as they stood when the last line was written.
struct OldState {
    Entities entities;
    Pcg32::State dice;
};

std::string dice_text(const std::vector<int>& dice) {
    std::string out = "[";
    for (std::size_t i = 0; i < dice.size(); ++i) {
        if (i > 0) out += ", ";
        out += std::to_string(dice[i]);
    }
    return out + "]";
}

// From the snapshot that stands and the lines after it that do (choice 1), as a resumed session does.
OldState old_state(const LoadedSave& old, const std::vector<bool>& undone) {
    const Snapshot* base = standing_snapshot(old, undone);
    if (base == nullptr) {
        throw SaveError("the save's snapshot cannot be used: it holds what lines undone since did, and there is "
                        "no snapshot before it to read",
                        SaveProblem::Unreadable);
    }
    OldState state{base->entities, base->rng};
    std::optional<Dice> dice;
    try {
        dice.emplace(Dice::from_state(base->rng));
    } catch (const DiceError& e) {
        throw SaveError(std::string("the save's dice state cannot be used: ") + e.what(), SaveProblem::Unreadable);
    }
    for (std::size_t i = base->log_position; i < old.records.size(); ++i) {
        const LogRecord& r = old.records[i];
        if (undone[i]) continue;
        if (r.type == RecordType::Op) {
            const std::string reason = apply(state.entities, r.op);
            if (!reason.empty()) does_not_replay(i + 1, reason);
        } else if (r.type == RecordType::Roll) {
            std::vector<int> drawn;
            try {
                drawn = dice->roll(r.count, r.sides);
            } catch (const DiceError& e) {
                does_not_replay(i + 1, e.what());
            }
            if (drawn != r.dice) {
                does_not_replay(i + 1, "re-rolling " + std::to_string(r.count) + "d" + std::to_string(r.sides) +
                                           " gives " + dice_text(drawn) + ", but the log has " + dice_text(r.dice));
            }
        }
    }
    state.dice = dice->rng_state();
    return state;
}

// The value `key` names, or null when there is none.
const Value* value_in(const Entities& entities, const ValueKey& key) {
    const auto entity = entities.find(key.first);
    if (entity == entities.end()) return nullptr;
    const auto value = entity->second.values.find(key.second);
    return value == entity->second.values.end() ? nullptr : &value->second;
}

// What play did to the old store (choice 3), read from the lines that stand.
struct Played {
    std::set<ValueKey> changed;     // values of entities that play did not make
    std::set<std::string> made;     // entities that play made, all of whose values are from play
};

Played what_play_did(const LoadedSave& old, const std::vector<bool>& undone, const Entities& now) {
    // Where the save was last carried over itself, if it was. A value changed before that, and equal now to
    // what the files said then, was left out at the time: play has not touched it since.
    std::size_t last_carried = 0;
    for (std::size_t i = 0; i < old.records.size(); ++i) {
        if (old.records[i].type == RecordType::Carried && !undone[i]) last_carried = i;
    }
    Played played;
    for (std::size_t i = 0; i < old.records.size(); ++i) {
        const LogRecord& r = old.records[i];
        if (undone[i] || r.type != RecordType::Op) continue;
        if (r.op.type == OpType::Create) {
            played.made.insert(r.op.entity);
            continue;
        }
        const ValueKey key{r.op.entity, r.op.value};
        if (i < last_carried && old.start) {
            const Value* value = value_in(now, key);
            const Value* started = value_in(old.start->entities, key);
            if (value != nullptr && started != nullptr && *value == *started) continue;
        }
        played.changed.insert(key);
    }
    return played;
}

// ---- What the report says ----

// `text`, cut after kShownCharacters characters, with "…" where it was cut (choice 11).
std::string cut(const std::string& text) {
    std::size_t characters = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const bool begins = (static_cast<unsigned char>(text[i]) & 0xC0u) != 0x80u;  // not a UTF-8 continuation
        if (begins && ++characters > kShownCharacters) return text.substr(0, i) + "…";
    }
    return text;
}

// A value as the state feed writes one (design section 15): plain JSON, with a reference as its ID.
json value_json(const Value& v) {
    if (const auto* i = std::get_if<std::int64_t>(&v.data)) return *i;
    if (const auto* b = std::get_if<bool>(&v.data)) return *b;
    if (const auto* s = std::get_if<std::string>(&v.data)) return *s;
    if (const auto* r = std::get_if<Ref>(&v.data)) return r->id;
    json list = json::array();
    if (const auto* items = std::get_if<List>(&v.data)) {
        for (const Value& item : *items) list.push_back(value_json(item));
    }
    return list;
}

std::string json_text(const json& j) {
    return cut(j.dump(-1, ' ', false, json::error_handler_t::replace));
}

std::string shown(const Value& v) {
    return json_text(value_json(v));
}

// A text that names nothing, for the reason it is refused with: on one line, and cut like a value.
std::string shown_name(const std::string& text) {
    const std::string quoted = json(text).dump(-1, ' ', false, json::error_handler_t::replace);
    return cut(quoted.substr(1, quoted.size() - 2));
}

class Report {
public:
    void add(CarryLine::Kind kind, const std::string& entity, const std::string& value, std::string text) {
        lines_.emplace(Key{static_cast<int>(kind), {entity, value}},
                       CarryLine{kind, value.empty() ? entity : entity + "." + value, std::move(text)});
    }
    std::vector<CarryLine> lines() const {
        std::vector<CarryLine> out;
        for (const auto& [key, line] : lines_) out.push_back(line);
        return out;
    }
    bool has(CarryLine::Kind kind) const {
        return std::any_of(lines_.begin(), lines_.end(), [&](const auto& entry) { return entry.second.kind == kind; });
    }

private:
    using Key = std::pair<int, ValueKey>;     // the kinds come in the order of the report
    std::multimap<Key, CarryLine> lines_;
};

// ---- The new store ----

// `v` as `decl` would have it: a text, or each text of a list, where a reference is now declared is the
// reference it names (choice 6). One that names nothing stays as a reference that check_value refuses.
Value as_declared(const ValueDecl& decl, Value v, const Exists& exists) {
    const auto refer = [&exists](Value& item) {
        if (const auto* text = std::get_if<std::string>(&item.data)) {
            item.data = Ref{exists(*text) ? *text : shown_name(*text)};
        }
    };
    if (decl.kind == ValueKind::Reference) {
        refer(v);
    } else if (auto* list = std::get_if<List>(&v.data);
               list != nullptr && decl.kind == ValueKind::List && decl.items == ValueKind::Reference) {
        for (Value& item : *list) refer(item);
    }
    return v;
}

std::string not_a_value(const std::string& value, const std::string& kind) {
    return in_quotes(value) + " is not a value of " + in_quotes(kind);
}

// An entity made in play, as its kind now stands: each value kept if it fits, else the schema's default,
// which a value the kind has gained since takes too. A value with neither is missing.
Entity made_entity(const Entity& old, const KindSchema& kind, const Exists& exists, Report& report) {
    Entity e{old.id, old.kind, {}};
    for (const auto& [name, decl] : kind.values) {
        std::string reason;
        if (const auto from_play = old.values.find(name); from_play != old.values.end()) {
            Value v = as_declared(decl, from_play->second, exists);
            reason = check_value(decl, v, exists);
            if (reason.empty()) {
                e.values.emplace(name, std::move(v));
                continue;
            }
        }
        if (decl.default_value) {
            if (!reason.empty()) report.add(CarryLine::Kind::LeftOut, old.id, name, reason);
            e.values.emplace(name, *decl.default_value);
        } else {
            report.add(CarryLine::Kind::Missing, old.id, name,
                       (reason.empty() ? std::string("the save has no such value") : reason) + ", and " +
                           in_quotes(old.kind) + " gives it no default");
        }
    }
    for (const auto& [name, v] : old.values) {
        if (kind.values.find(name) == kind.values.end()) {
            report.add(CarryLine::Kind::LeftOut, old.id, name, not_a_value(name, old.kind));
        }
    }
    return e;
}

// Every player character that a session continued from the log must know: that of each player's line, a
// turn put back included, since its line is read again and may wait to be played, and that of each whisper
// and correction that stands. And whether the story has an opening or a closing turn, which needs
// [session] in the same way (choice 8).
void check_story(const Game& game, const std::vector<LogRecord>& records, const std::vector<bool>& undone,
                 Report& report) {
    std::set<std::string> players;
    bool session = false;
    for (std::size_t i = 0; i < records.size(); ++i) {
        const LogRecord& r = records[i];
        if (r.type == RecordType::Player || (r.type == RecordType::Whisper && !undone[i])) {
            players.insert(r.player);
        } else if (r.type == RecordType::Correction && !undone[i]) {
            players.insert(r.by);
        } else if (r.type == RecordType::Opening || r.type == RecordType::Closing) {
            session = true;
        }
    }
    for (const std::string& id : players) {
        if (std::find(game.players.begin(), game.players.end(), id) == game.players.end()) {
            report.add(CarryLine::Kind::Missing, id, "",
                       "it is a player's character in the story, and the experience does not list it in players now");
        }
    }
    if (session && !game.session) {
        report.add(CarryLine::Kind::Missing, kSessionTable, "",
                   "the story has an opening or a closing turn, and experience.toml has no [session] now");
    }
}

bool is_scene(const Entities& entities, const std::string& id) {
    const auto e = entities.find(id);
    return e != entities.end() && e->second.kind == kSceneKind;
}

// The scene the new save starts on (choice 8): the old one's while it is a scene, and otherwise the one
// being played, which the experience's scene value names. With neither, the scene being played is missing.
std::string start_scene(const Game& game, const Entities& entities, const std::string& before, Report& report) {
    if (is_scene(entities, before)) return before;
    const Value* named = game.scene ? value_in(entities, {game.scene->of, game.scene->value}) : nullptr;
    const auto* ref = named != nullptr ? std::get_if<Ref>(&named->data) : nullptr;
    if (ref != nullptr && is_scene(entities, ref->id)) return ref->id;
    report.add(CarryLine::Kind::Missing, before, "",
               "it is the scene being played, and the experience has no such scene now");
    return before;
}

}  // namespace

Carried carry(const Game& game, const LoadedSave& old) {
    const std::vector<bool> undone = undone_lines(old.records);
    const OldState before = old_state(old, undone);
    const Played played = what_play_did(old, undone, before.entities);

    Carried out;
    Report report;

    // The files come first, whole; then what play made and changed goes in.
    Entities files;
    for (const Entity& e : game.entities) files.emplace(e.id, e);
    Entities entities = files;

    // What a reference may name: anything the new store is to hold, or an action. An entity from play that
    // cannot be kept is reported as missing, so what refers to it is not at fault.
    const Exists exists = [&](std::string_view id) {
        const std::string name(id);
        return files.count(name) != 0 || game.schema.actions.contains(id) ||
               (played.made.count(name) != 0 && before.entities.count(name) != 0);
    };

    for (const auto& [id, e] : before.entities) {
        const auto file = entities.find(id);
        if (played.made.count(id) != 0) {
            const auto kind = game.schema.kinds.find(e.kind);
            if (file != entities.end()) {
                report.add(CarryLine::Kind::Missing, id, "",
                           "it was made in play, and a file of the experience has its ID now");
            } else if (kind == game.schema.kinds.end()) {
                report.add(CarryLine::Kind::Missing, id, "",
                           "it was made in play, and the experience has no kind " + in_quotes(e.kind) + " now");
            } else {
                entities.emplace(id, made_entity(e, kind->second, exists, report));
                ++out.entities_made;
            }
            continue;
        }
        for (const auto& [name, from_play] : e.values) {
            if (played.changed.count({id, name}) == 0) continue;
            if (file == entities.end()) {
                report.add(CarryLine::Kind::LeftOut, id, name, "the experience has no " + in_quotes(id) + " now");
                continue;
            }
            const ValueDecl* decl = game.schema.find(e.kind, name);
            if (decl == nullptr) {
                report.add(CarryLine::Kind::LeftOut, id, name, not_a_value(name, e.kind));
                continue;
            }
            Value kept = as_declared(*decl, from_play, exists);
            const std::string reason = check_value(*decl, kept, exists);
            if (!reason.empty()) {
                report.add(CarryLine::Kind::LeftOut, id, name, reason);
                continue;
            }
            // Choice 4: what the files said then against what they say now; without it, what play made.
            Value& now = file->second.values.at(name);
            const Value* then = old.start ? value_in(old.start->entities, {id, name}) : nullptr;
            if (as_declared(*decl, then != nullptr ? *then : from_play, exists) != now) {
                report.add(CarryLine::Kind::Kept, id, name,
                           shown(kept) + " from play; the files now start it at " + shown(now) +
                               (then != nullptr ? ", not " + shown(*then) : ""));
            }
            now = std::move(kept);
            ++out.values_changed;
        }
    }

    check_story(game, old.records, undone, report);
    const std::string scene = start_scene(game, entities, old.header.start_scene, report);

    out.lines = report.lines();
    out.possible = !report.has(CarryLine::Kind::Missing);
    out.header = SaveHeader{kSaveFormat, game.name, game.content_hash, scene};
    out.records = old.records;
    LogRecord carried;
    carried.type = RecordType::Carried;
    carried.from_format = old.header.format;
    carried.from_hash = old.header.content_hash;
    out.records.push_back(std::move(carried));
    out.snapshot = Snapshot{out.records.size(), before.dice, std::move(entities)};
    out.start = Snapshot{0, before.dice, std::move(files)};
    return out;
}

}  // namespace engine
