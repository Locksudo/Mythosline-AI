// Checking a tool call's arguments, and writing the content of its result (BRIEF-S1-08). The
// whisper call is BRIEF-S4-04's, the create call BRIEF-S6-04's, and the look-up's result BRIEF-S6-06's.
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <json.hpp>

#include "session_detail.hpp"

namespace engine::session_detail {

namespace {

using json = nlohmann::json;           // reading the model's arguments: objects by key, sorted
using ojson = nlohmann::ordered_json;  // writing results: keys in the order they are set

const char* const kNotAnObject = "the arguments are not a JSON object";

std::string in_quotes(std::string_view s) {
    return "'" + std::string(s) + "'";
}

// As check_value words a kind: "expected an integer", "expected a text".
std::string expected(ValueKind kind) {
    return std::string("expected ") + (kind == ValueKind::Integer ? "an " : "a ") + kind_name(kind);
}

bool parse_object(const std::string& text, json& out) {
    try {
        out = json::parse(text);
    } catch (const json::exception&) {  // a parse error, or a number too large for a double
        return false;
    }
    return out.is_object();
}

// Every name in `names` is a key of `obj`, and `obj` has no other key. Missing ones are reported
// first, in the order of `names`; then unknown ones, in byte order.
std::string check_keys(const json& obj, const std::vector<std::string>& names) {
    for (const std::string& name : names) {
        if (!obj.contains(name)) return "missing parameter " + in_quotes(name);
    }
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        bool known = false;
        for (const std::string& name : names) known = known || it.key() == name;
        if (!known) return "unknown parameter " + in_quotes(it.key());
    }
    return "";
}

std::string convert(const json& j, ValueKind kind, const std::optional<ValueKind>& items, Value& out);

// One element of a list parameter: of kind `items`, or with no kind declared, by its JSON type.
std::string convert_element(const json& j, const std::optional<ValueKind>& items, Value& out) {
    if (items) {
        if (*items == ValueKind::List) return "a list cannot contain a list";
        return convert(j, *items, std::nullopt, out);
    }
    if (j.is_number_integer()) return convert(j, ValueKind::Integer, std::nullopt, out);
    if (j.is_boolean()) return convert(j, ValueKind::Boolean, std::nullopt, out);
    if (j.is_string()) return convert(j, ValueKind::Text, std::nullopt, out);
    return "expected an integer, a boolean or a text";
}

// A JSON value as a value of `kind`: a JSON integer for an integer, a boolean for a boolean, a
// string for text and references, and an array of such for a list.
std::string convert(const json& j, ValueKind kind, const std::optional<ValueKind>& items, Value& out) {
    switch (kind) {
        case ValueKind::Integer:
            if (j.is_number_unsigned()) {
                const auto u = j.get<std::uint64_t>();
                if (u > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
                    return "the integer " + j.dump() + " does not fit in 64 bits";
                }
                out.data.emplace<std::int64_t>(static_cast<std::int64_t>(u));
                return "";
            }
            if (j.is_number_integer()) {
                out.data.emplace<std::int64_t>(j.get<std::int64_t>());
                return "";
            }
            return expected(kind);
        case ValueKind::Boolean:
            if (!j.is_boolean()) return expected(kind);
            out.data.emplace<bool>(j.get<bool>());
            return "";
        case ValueKind::Text:
            if (!j.is_string()) return expected(kind);
            out.data.emplace<std::string>(j.get<std::string>());
            return "";
        case ValueKind::Reference:
            if (!j.is_string()) return expected(kind);
            out.data.emplace<Ref>(Ref{j.get<std::string>()});
            return "";
        case ValueKind::List: {
            if (!j.is_array()) return expected(kind);
            List list;
            for (std::size_t n = 0; n < j.size(); ++n) {
                Value element;
                const std::string reason = convert_element(j[n], items, element);
                if (!reason.empty()) return "element " + std::to_string(n + 1) + ": " + reason;
                list.push_back(std::move(element));
            }
            out.data.emplace<List>(std::move(list));
            return "";
        }
    }
    return expected(kind);
}

// engine.set_value's `to`: a JSON string read as a whole number for an integer and as true or
// false for a boolean, as itself for text and references; a JSON integer or boolean where it fits.
std::string read_to(const json& j, ValueKind kind, Value& out) {
    if (j.is_string()) {
        const std::string s = j.get<std::string>();
        if (kind == ValueKind::Integer) {
            std::int64_t n = 0;
            const char* const end = s.data() + s.size();
            const auto [ptr, ec] = std::from_chars(s.data(), end, n);
            if (ec == std::errc::result_out_of_range && ptr == end) {
                return "the integer " + s + " does not fit in 64 bits";
            }
            if (ec != std::errc() || ptr != end) return expected(kind);
            out.data.emplace<std::int64_t>(n);
            return "";
        }
        if (kind == ValueKind::Boolean) {
            if (s != "true" && s != "false") return expected(kind);
            out.data.emplace<bool>(s == "true");
            return "";
        }
    }
    return convert(j, kind, std::nullopt, out);
}

// One value of engine.create's `values`, by its declaration: as engine.set_value reads `to` (an
// integer as a JSON integer or a string of digits, a boolean as a JSON boolean or "true" or "false",
// a text or a reference as a string), and a list as an action's list parameter is read, each
// element by the declared item kind.
std::string read_given(const json& j, const ValueDecl& decl, Value& out) {
    if (decl.kind == ValueKind::List) return convert(j, decl.kind, decl.items, out);
    return read_to(j, decl.kind, out);
}

std::string dump(const ojson& j) {
    return j.dump(-1, ' ', false, ojson::error_handler_t::replace);
}

// [{"sides":10,"tag":"hunger","dice":[8,3]}, ...]
ojson rolls_json(const std::vector<RollRecord>& rolls) {
    ojson out = ojson::array();
    for (const RollRecord& roll : rolls) {
        ojson r = ojson::object();
        r["sides"] = roll.sides;
        r["tag"] = roll.tag;
        r["dice"] = roll.dice;
        out.push_back(std::move(r));
    }
    return out;
}

}  // namespace

std::string read_action_args(const ActionDecl& action, const std::string& args_json, const Store& store,
                             std::map<std::string, Value>& args) {
    json obj;
    if (!parse_object(args_json, obj)) return kNotAnObject;
    std::vector<std::string> names;
    for (const auto& [name, decl] : action.params) names.push_back(name);
    std::string reason = check_keys(obj, names);
    if (!reason.empty()) return reason;

    const std::function<bool(std::string_view)> exists = [&store](std::string_view id) {
        return store.may_refer_to(id);
    };
    for (const auto& [name, decl] : action.params) {
        Value v;
        reason = convert(obj.at(name), decl.kind, decl.items, v);
        if (reason.empty()) reason = check_value(decl, v, exists);
        if (!reason.empty()) return "parameter " + in_quotes(name) + ": " + reason;
        args.emplace(name, std::move(v));
    }
    return "";
}

std::string owner_in(const ActionDecl& action, const std::string& args_json) {
    json obj;
    if (action.audience != Audience::Owner || !parse_object(args_json, obj)) return "";
    // The game builder has checked that `owner` names a reference parameter, but a save may hold a call
    // made when the action's file was different: it was carried over.
    const auto found = obj.find(action.owner);
    return found != obj.end() && found->is_string() ? found->get<std::string>() : std::string();
}

std::string read_set_value(const std::string& args_json, const Store& store, Op& op) {
    json obj;
    if (!parse_object(args_json, obj)) return kNotAnObject;
    std::string reason = check_keys(obj, {"entity", "value", "to"});
    if (!reason.empty()) return reason;

    const json& entity = obj.at("entity");
    if (!entity.is_string()) return "parameter 'entity': " + expected(ValueKind::Reference);
    const std::string id = entity.get<std::string>();
    const Entity* found = store.find(id);
    if (found == nullptr) return "parameter 'entity': unknown reference " + in_quotes(id);

    const json& value = obj.at("value");
    if (!value.is_string()) return "parameter 'value': " + expected(ValueKind::Text);
    const std::string name = value.get<std::string>();
    const ValueDecl* decl = store.schema().find(found->kind, name);
    if (decl == nullptr || !decl->storyteller) return in_quotes(name) + " cannot be set by the Storyteller";
    if (decl->kind == ValueKind::List) return in_quotes(name) + " is a list and cannot be set by the Storyteller";

    Value to;
    reason = read_to(obj.at("to"), decl->kind, to);
    if (!reason.empty()) return "parameter 'to': " + reason;

    op.type = OpType::Set;
    op.entity = id;
    op.value = name;
    op.arg = std::move(to);
    return "";
}

std::string read_whisper(const std::string& args_json, const Game& game, std::string& player, std::string& text) {
    json obj;
    if (!parse_object(args_json, obj)) return kNotAnObject;  // the reader accepts only valid UTF-8
    std::string reason = check_keys(obj, {"player", "text"});
    if (!reason.empty()) return reason;

    const json& who = obj.at("player");
    if (!who.is_string()) return "parameter 'player': " + expected(ValueKind::Reference);
    const std::string id = who.get<std::string>();
    if (!is_player(game, id)) return "parameter 'player': " + in_quotes(id) + " is not a player character";

    const json& said = obj.at("text");
    if (!said.is_string()) return "parameter 'text': " + expected(ValueKind::Text);
    const std::string whispered = said.get<std::string>();
    if (whispered.find_first_not_of(" \t\n\r") == std::string::npos) return "parameter 'text': the whisper is empty";

    player = id;
    text = whispered;
    return "";
}

std::string read_create(const std::string& args_json, const Store& store, Op& op) {
    json obj;
    if (!parse_object(args_json, obj)) return kNotAnObject;
    std::string reason = check_keys(obj, {"kind", "name", "values"});
    if (!reason.empty()) return reason;

    const json& kind_arg = obj.at("kind");
    if (!kind_arg.is_string()) return "parameter 'kind': " + expected(ValueKind::Text);
    const json& name_arg = obj.at("name");
    if (!name_arg.is_string()) return "parameter 'name': " + expected(ValueKind::Text);
    const json& values_arg = obj.at("values");
    if (!values_arg.is_object()) return "parameter 'values': expected an object";
    const std::string kind = kind_arg.get<std::string>();
    const std::string name = name_arg.get<std::string>();

    // An undeclared kind has no declarations to convert by: the store gives its reason, first of all.
    std::map<std::string, Value> given;
    const auto schema = store.schema().kinds.find(kind);
    if (schema != store.schema().kinds.end()) {
        if (!schema->second.creatable) return "kind " + in_quotes(kind) + " cannot be made with engine.create";
        const std::string id = kind + "." + name;
        // json keeps an object's keys sorted, so the values are converted in byte order of their names.
        for (auto it = values_arg.begin(); it != values_arg.end(); ++it) {
            const auto decl = schema->second.values.find(it.key());
            if (decl == schema->second.values.end()) {
                return id + ": " + in_quotes(it.key()) + " is not a value of kind " + in_quotes(kind);
            }
            Value v;
            reason = read_given(it.value(), decl->second, v);
            if (!reason.empty()) return id + ": " + it.key() + ": " + reason;
            given.emplace(it.key(), std::move(v));
        }
    }
    return store.make_create(kind, name, given, op);
}

std::string rejection_json(const std::string& reason) {
    ojson j = ojson::object();
    j["ok"] = false;
    j["error"] = reason;
    return dump(j);
}

std::string outcome_json(const ActionOutcome& outcome) {
    if (outcome.ok) {
        // The script's own JSON, as the script host wrote it, byte for byte.
        const std::string& result = outcome.result_json.empty() ? std::string("null") : outcome.result_json;
        return "{\"ok\":true,\"result\":" + result + ",\"rolls\":" + dump(rolls_json(outcome.rolls)) + "}";
    }
    ojson j = ojson::object();
    j["ok"] = false;
    j["error"] = outcome.error;
    j["rolls"] = rolls_json(outcome.rolls);
    return dump(j);
}

std::string set_value_json() {
    return "{\"ok\":true}";
}

std::string whisper_json() {
    return "{\"ok\":true}";
}

std::string create_json(const std::string& id) {
    ojson j = ojson::object();
    j["ok"] = true;
    j["id"] = id;
    return dump(j);
}

std::string look_json(const std::string& text) {
    ojson j = ojson::object();
    j["ok"] = true;
    j["text"] = text;
    return dump(j);
}

}  // namespace engine::session_detail
