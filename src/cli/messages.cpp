// The messages of the front-end API that serve and chronicle share (messages.hpp).
#include "messages.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace engine::cli {

namespace {

// JSON text the engine holds (a call's arguments as the model gave them, a script's result as
// the engine wrote it), sent as JSON with its keys in the order written. Text that is not JSON,
// which it never holds, is sent as a string.
ojson parsed(const std::string& text) {
    ojson j = ojson::parse(text, nullptr, false);
    if (j.is_discarded()) return text;
    return j;
}

// A state message holding each value of `store` that `seen` says yes to, given its entity and name.
template <typename Seen>
ojson state_of(const Store& store, const std::string& viewer, Seen seen) {
    ojson entities = ojson::object();
    for (const std::string& id : store.ids()) {
        const Entity* entity = store.find(id);
        if (entity == nullptr) continue;
        ojson values = ojson::object();
        for (const auto& [name, value] : entity->values) {
            if (seen(*entity, name)) values[name] = value_json(value);
        }
        if (!values.empty()) entities[id] = std::move(values);
    }
    ojson m = message("state");
    m["viewer"] = viewer;
    m["entities"] = std::move(entities);
    return m;
}

}  // namespace

std::string json_line(const ojson& j) {
    return j.dump(-1, ' ', false, ojson::error_handler_t::replace) + "\n";
}

void send(Output& out, const ojson& message) {
    out.write(json_line(message));
    out.flush();
}

ojson message(const char* type) {
    ojson m = ojson::object();
    m["type"] = type;
    return m;
}

ojson addressed(const char* type) {
    ojson m = message(type);
    m["viewer"] = nullptr;
    return m;
}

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

ojson budget_json(std::int64_t used, std::optional<std::int64_t> ceiling, std::int64_t total) {
    ojson b = ojson::object();
    b["used"] = used;
    b["ceiling"] = ceiling ? ojson(*ceiling) : ojson(nullptr);
    b["spent"] = ceiling.has_value() && used >= *ceiling;
    b["total"] = total;
    return b;
}

ojson usage_json(const std::vector<RoleUsage>& usage) {
    ojson list = ojson::array();
    for (const RoleUsage& entry : usage) {
        ojson u = ojson::object();
        u["role"] = entry.role;
        u["model"] = entry.model;
        u["calls"] = entry.calls;
        u["fresh"] = entry.fresh;
        u["cached"] = entry.cached;
        u["written"] = entry.written;
        u["output"] = entry.output;
        list.push_back(std::move(u));
    }
    return list;
}

ojson waiting_json(const std::optional<WaitingTurn>& waiting, bool opening) {
    if (!waiting || opening) return nullptr;
    ojson w = ojson::object();
    if (waiting->kind == WaitingTurn::Kind::Closing) {
        w["kind"] = "closing";
    } else {
        w["kind"] = "turn";
        w["player"] = waiting->player;
        w["text"] = waiting->line;
    }
    return w;
}

ojson status_json(const Game& game, const Store& store, const std::string& viewer, const std::string& scene) {
    ojson lines = ojson::array();
    for (const StatusLine& line : visible_status(game, store, viewer, scene)) {
        ojson l = ojson::object();
        l["label"] = line.label;
        l["text"] = line.text;
        lines.push_back(std::move(l));
    }
    return lines;
}

ojson state_message(const Game& game, const Store& store, const std::string& viewer) {
    return state_of(store, viewer, [&](const Entity& entity, const std::string& name) {
        return among(viewers_of_value(game, store, entity, name), viewer);
    });
}

ojson whole_state_message(const Store& store, const std::string& viewer) {
    return state_of(store, viewer, [](const Entity&, const std::string&) { return true; });
}

ojson opening_message(int turn) {
    ojson m = addressed("opening");
    m["turn"] = turn;
    return m;
}

ojson closing_message(std::optional<int> turn) {
    ojson m = addressed("closing");
    m["turn"] = turn ? ojson(*turn) : ojson(nullptr);
    return m;
}

// From protocol 3 turn_start and turn_end carry the turn's number, straight after the viewer.
ojson turn_start_message(int turn, const std::string& player, const std::string& text) {
    ojson m = addressed("turn_start");
    m["turn"] = turn;
    m["player"] = player;
    m["text"] = text;
    return m;
}

ojson action_message(const AppliedAction& action) {
    ojson rolls = ojson::array();
    for (const RollRecord& roll : action.rolls) {
        ojson r = ojson::object();
        r["sides"] = roll.sides;
        r["tag"] = roll.tag;
        r["dice"] = roll.dice;
        rolls.push_back(std::move(r));
    }
    ojson m = addressed("action");
    m["name"] = action.name;
    m["args"] = parsed(action.args_json);
    m["result"] = parsed(action.result_json);  // "null" is null
    m["rolls"] = std::move(rolls);
    return m;
}

std::vector<std::string> viewers_of_action(const Game& game, const AppliedAction& action) {
    const auto decl = game.actions.find(action.name);
    if (decl == game.actions.end()) return {};
    return viewers_of(game, decl->second.audience, action.owner);
}

ojson whisper_message(const std::string& text, const std::string& heard_by) {
    ojson m = addressed("whisper");
    if (!heard_by.empty()) m["player"] = heard_by;
    m["text"] = text;
    return m;
}

ojson turn_end_message(int turn, const std::string& narration) {
    ojson m = addressed("turn_end");
    m["turn"] = turn;
    m["narration"] = narration;
    return m;
}

ojson flag_message(int turn, const NarrationFlag& flag) {
    ojson m = message("flag");
    m["turn"] = turn;
    m["kind"] = flag.kind;
    m["words"] = flag.words;
    return m;
}

ojson correction_message(int turn, const std::string& by, const std::string& note) {
    ojson m = addressed("correction");
    m["turn"] = turn;
    m["by"] = by;
    m["note"] = note;
    return m;
}

ojson error_message(const char* kind, const std::string& text) {
    ojson m = message("error");
    m["kind"] = kind;
    m["text"] = text;
    return m;
}

int not_started(Output& out, Output& err, StartReason reason, const std::vector<Problem>& problems,
                const std::string& text) noexcept {
    quietly([&] {
        for (const Problem& p : problems) err.line(format_problem(p));
        err.line(text);
        err.flush();
    });
    quietly([&] {
        ojson m = error_message("failed", text);
        m["reason"] = reason_word(reason);
        send(out, m);
    });
    return 1;
}

std::optional<CheckedExperience> runnable_experience(const std::filesystem::path& root, Output& out, Output& err) {
    std::optional<CheckedExperience> checked;
    try {
        checked.emplace(check_experience(root));
    } catch (const std::runtime_error& e) {  // it is not a readable directory
        not_started(out, err, StartReason::Experience, {}, e.what());
        return std::nullopt;
    }
    if (!checked->runnable) {
        not_started(out, err, StartReason::Experience, checked->problems, "the experience has problems");
        return std::nullopt;
    }
    return checked;
}

bool among(const std::vector<std::string>& viewers, std::string_view viewer) {
    return std::find(viewers.begin(), viewers.end(), viewer) != viewers.end();
}

}  // namespace engine::cli
