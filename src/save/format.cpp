#include "format.hpp"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <json.hpp>

#include "engine/hash.hpp"

namespace engine::save_detail {

namespace {

using json = nlohmann::json;           // reading: lookups by key
using ojson = nlohmann::ordered_json;  // writing: keys in the order they are set

struct OpName {
    OpType type;
    const char* name;
};

constexpr OpName kOpNames[] = {
    {OpType::Set, "set"},
    {OpType::Adjust, "adjust"},
    {OpType::Add, "add"},
    {OpType::Remove, "remove"},
    {OpType::Create, "create"},
};

const char* op_name(OpType type) {
    for (const auto& n : kOpNames) {
        if (n.type == type) return n.name;
    }
    throw FormatError("unknown operation type " + std::to_string(static_cast<int>(type)));
}

bool parse_op_name(std::string_view name, OpType& out) {
    for (const auto& n : kOpNames) {
        if (name == n.name) {
            out = n.type;
            return true;
        }
    }
    return false;
}

// The words a usage record's "call" holds.
constexpr const char* kSummaryCall = "summary";
constexpr const char* kTurnCall = "turn";
constexpr const char* kNarratorCall = "narrator";  // stage six (D-081)

// The kinds of narration flag (design section 17, D-082).
constexpr std::string_view kFlagKinds[] = {"possible_leak", "unrecorded"};

bool known_flag_kind(std::string_view kind) {
    for (std::string_view k : kFlagKinds) {
        if (kind == k) return true;
    }
    return false;
}

FormatError unknown_flag_kind(const std::string& kind) {
    return FormatError("unknown flag kind '" + kind + "'");
}

// What a summary, usage, player or stage-six record may not hold, refused alike when it is written
// and when it is read.
FormatError below_one(const char* name) {
    return FormatError("'" + std::string(name) + "' must be at least 1");
}

FormatError negative_tokens(const char* name) {
    return FormatError("'" + std::string(name) + "' must not be negative");
}

FormatError empty_text(const char* name) {
    return FormatError("'" + std::string(name) + "' must not be empty");
}

// The cached and the written tokens are parts of the input. None of the three is negative.
void check_token_kinds(std::int64_t input, std::int64_t cached, std::int64_t written) {
    if (cached > input || written > input - cached) {
        throw FormatError("'cached' and 'written' together must not be more than 'input'");
    }
}

// nlohmann's messages start with "[json.exception.<kind>.<id>] "; the rest is kept.
std::string json_message(const nlohmann::json::exception& e) {
    std::string m = e.what();
    if (!m.empty() && m.front() == '[') {
        const std::size_t end = m.find("] ");
        if (end != std::string::npos) m.erase(0, end + 2);
    }
    return m;
}

// Runs an encoder, turning nlohmann's errors (text that is not UTF-8) into FormatError.
template <typename F>
std::string guarded(F&& encode) {
    try {
        return encode();
    } catch (const nlohmann::json::exception& e) {
        throw FormatError(json_message(e));
    }
}

// ---- Writing ----

ojson encode_value(const Value& v, bool element) {
    if (const auto* i = std::get_if<std::int64_t>(&v.data)) return ojson(*i);
    if (const auto* b = std::get_if<bool>(&v.data)) return ojson(*b);
    if (const auto* s = std::get_if<std::string>(&v.data)) return ojson(*s);
    if (const auto* r = std::get_if<Ref>(&v.data)) {
        ojson j = ojson::object();
        j["ref"] = r->id;
        return j;
    }
    if (const auto* list = std::get_if<List>(&v.data)) {
        if (element) throw FormatError("a list cannot contain a list");
        ojson j = ojson::array();
        for (const Value& e : *list) j.push_back(encode_value(e, true));
        return j;
    }
    throw FormatError("a value holds nothing");
}

// A create's values, by name in byte order (the map's), each written as the snapshot writes one.
ojson encode_values(const std::map<std::string, Value>& values) {
    ojson j = ojson::object();
    for (const auto& [name, v] : values) {
        try {
            j[name] = encode_value(v, false);
        } catch (const FormatError& x) {
            throw FormatError("value '" + name + "': " + x.what());
        }
    }
    return j;
}

std::string quote(const std::string& s) {
    return ojson(s).dump();
}

// One entity of a snapshot, as SnapshotEncoder::encode shows it, without the comma or the line end
// after it.
std::string encode_entity(const std::string& id, const Entity& e) {
    std::string out = "    " + quote(id) + ": {\n";
    out += "      \"kind\": " + quote(e.kind) + ",\n";
    out += "      \"values\": {";
    bool first_value = true;
    for (const auto& [name, v] : e.values) {
        out += first_value ? "\n" : ",\n";
        first_value = false;
        ojson value;
        try {
            value = encode_value(v, false);
        } catch (const FormatError& x) {
            throw FormatError("entity '" + id + "': value '" + name + "': " + x.what());
        }
        out += "        " + quote(name) + ": " + value.dump();
    }
    out += first_value ? "}\n" : "\n      }\n";
    out += "    }";
    return out;
}

// JSON that a record holds as text, an action's arguments or its result, with its keys in the order
// the text gives them.
ojson embedded_json(const std::string& text, const char* name) {
    try {
        return ojson::parse(text);
    } catch (const nlohmann::json::exception& e) {
        throw FormatError("'" + std::string(name) + "' is not JSON: " + json_message(e));
    }
}

// ---- Reading ----

json parse_object(std::string_view text) {
    json j;
    try {
        j = json::parse(text.begin(), text.end());
    } catch (const json::exception& e) {  // parse_error, or out_of_range for a number like 1e400
        throw FormatError("malformed JSON: " + json_message(e));
    }
    if (!j.is_object()) throw FormatError("expected a JSON object");
    return j;
}

std::string field_name(std::string_view name) {
    return "field '" + std::string(name) + "'";
}

const json& field(const json& obj, const char* name) {
    const auto it = obj.find(name);
    if (it == obj.end()) throw FormatError(field_name(name) + " is missing");
    return *it;
}

// Every key of `obj` must be one of `names`.
void only_fields(const json& obj, std::initializer_list<std::string_view> names) {
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        bool known = false;
        for (std::string_view n : names) known = known || it.key() == n;
        if (!known) throw FormatError("unknown " + field_name(it.key()));
    }
}

std::string string_field(const json& obj, const char* name) {
    const json& f = field(obj, name);
    if (!f.is_string()) throw FormatError(field_name(name) + " must be a string");
    return f.get<std::string>();
}

bool bool_field(const json& obj, const char* name) {
    const json& f = field(obj, name);
    if (!f.is_boolean()) throw FormatError(field_name(name) + " must be a boolean");
    return f.get<bool>();
}

// A list of strings, in order, empty ones included: what may be in it is the record's to say.
std::vector<std::string> strings_field(const json& obj, const char* name) {
    const json& f = field(obj, name);
    const std::string bad = field_name(name) + " must be an array of strings";
    if (!f.is_array()) throw FormatError(bad);
    std::vector<std::string> out;
    for (const json& e : f) {
        if (!e.is_string()) throw FormatError(bad);
        out.push_back(e.get<std::string>());
    }
    return out;
}

// A log position: a whole number of 0 or more, in the words a snapshot's log_position is refused in.
std::size_t position_field(const json& obj, const char* name) {
    const json& f = field(obj, name);
    if (!f.is_number_unsigned() || f.get<std::uint64_t>() > std::numeric_limits<std::size_t>::max()) {
        throw FormatError(field_name(name) + " must be a non-negative integer");
    }
    return static_cast<std::size_t>(f.get<std::uint64_t>());
}

bool as_int(const json& j, int& out) {
    if (j.is_number_unsigned()) {
        const auto u = j.get<std::uint64_t>();
        if (u > static_cast<std::uint64_t>(std::numeric_limits<int>::max())) return false;
        out = static_cast<int>(u);
        return true;
    }
    if (j.is_number_integer()) {
        const auto i = j.get<std::int64_t>();
        if (i < std::numeric_limits<int>::min() || i > std::numeric_limits<int>::max()) return false;
        out = static_cast<int>(i);
        return true;
    }
    return false;
}

int int_field(const json& obj, const char* name) {
    int out = 0;
    if (!as_int(field(obj, name), out)) throw FormatError(field_name(name) + " must be an integer");
    return out;
}

// A token count: a whole number from 0 to 2^63 - 1. A number past that is refused as int_field
// refuses one past an int.
std::int64_t token_field(const json& obj, const char* name) {
    const json& f = field(obj, name);
    if (f.is_number_unsigned()) {
        const auto u = f.get<std::uint64_t>();
        if (u <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            return static_cast<std::int64_t>(u);
        }
    } else if (f.is_number_integer()) {
        const auto i = f.get<std::int64_t>();
        if (i < 0) throw negative_tokens(name);
        return i;
    }
    throw FormatError(field_name(name) + " must be an integer");
}

// A summary's turn count, or a player line's turn number (format 3): a whole number from 1 to the
// largest int. Any integer below 1 is refused as below 1, however far below, as token_field refuses
// any negative count; one past an int is refused as int_field refuses it.
int at_least_one_field(const json& obj, const char* name) {
    const json& f = field(obj, name);
    if (f.is_number_integer() && !f.is_number_unsigned() && f.get<std::int64_t>() < 1) {
        throw below_one(name);
    }
    int out = 0;
    if (!as_int(f, out)) throw FormatError(field_name(name) + " must be an integer");
    if (out < 1) throw below_one(name);
    return out;
}

std::uint64_t hex_word(const json& obj, const char* name) {
    const std::string s = string_field(obj, name);
    const std::string bad = field_name(name) + " must be 16 lower-case hexadecimal digits";
    if (s.size() != 16) throw FormatError(bad);
    std::uint64_t v = 0;
    for (char c : s) {
        std::uint64_t d = 0;
        if (c >= '0' && c <= '9') {
            d = static_cast<std::uint64_t>(c - '0');
        } else if (c >= 'a' && c <= 'f') {
            d = static_cast<std::uint64_t>(c - 'a' + 10);
        } else {
            throw FormatError(bad);
        }
        v = (v << 4) | d;
    }
    return v;
}

Value decode_value(const json& j, bool element) {
    Value v;
    switch (j.type()) {
    case json::value_t::number_unsigned: {
        const auto u = j.get<std::uint64_t>();
        if (u > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            throw FormatError("the integer " + j.dump() + " does not fit in 64 bits");
        }
        v.data.emplace<std::int64_t>(static_cast<std::int64_t>(u));
        return v;
    }
    case json::value_t::number_integer:
        v.data.emplace<std::int64_t>(j.get<std::int64_t>());
        return v;
    case json::value_t::boolean:
        v.data.emplace<bool>(j.get<bool>());
        return v;
    case json::value_t::string:
        v.data.emplace<std::string>(j.get<std::string>());
        return v;
    case json::value_t::object: {
        const auto it = j.find("ref");
        if (j.size() != 1 || it == j.end() || !it->is_string()) {
            throw FormatError("an object value must be {\"ref\": \"<entity ID>\"}");
        }
        v.data.emplace<Ref>(Ref{it->get<std::string>()});
        return v;
    }
    case json::value_t::array: {
        if (element) throw FormatError("a list cannot contain a list");
        List list;
        for (const json& e : j) list.push_back(decode_value(e, true));
        v.data.emplace<List>(std::move(list));
        return v;
    }
    default:
        throw FormatError(j.dump() + " is not a value (an integer, a boolean, a string, " +
                          "{\"ref\": \"<entity ID>\"} or a list)");
    }
}

// The values of a snapshot's entity or of a create, by name, each read as decode_value reads one.
std::map<std::string, Value> values_field(const json& obj) {
    const json& values = field(obj, "values");
    if (!values.is_object()) throw FormatError(field_name("values") + " must be an object");
    std::map<std::string, Value> out;
    for (auto v = values.begin(); v != values.end(); ++v) {
        try {
            out.emplace(v.key(), decode_value(v.value(), false));
        } catch (const FormatError& x) {
            throw FormatError("value '" + v.key() + "': " + x.what());
        }
    }
    return out;
}

}  // namespace

std::string encode_header(const SaveHeader& h) {
    if (h.format != kSaveFormat) throw FormatError("unsupported save format " + std::to_string(h.format));
    return guarded([&] {
        ojson j = ojson::object();
        j["format"] = kSaveFormat;
        j["experience"] = h.experience;
        j["content_hash"] = h.content_hash;
        j["start_scene"] = h.start_scene;
        return j.dump() + "\n";
    });
}

// One value per line, each written compactly, so a snapshot reads and diffs well:
//   {
//     "log_position": 12,
//     "rng": {"state":"0123456789abcdef","inc":"00000000000000ff"},
//     "entities": {
//       "character.marcus": {
//         "kind": "character",
//         "values": {
//           "attitude": 1,
//           "name": "Marcus"
//         }
//       }
//     }
//   }
std::string SnapshotEncoder::encode(const Snapshot& s) {
    return guarded([&] {
        // First the kept texts are brought up to date. Both maps are in the order of the IDs, so one
        // pass over the two finds each entity's text, and drops that of an entity no longer there.
        std::size_t size = 0;
        auto kept = kept_.begin();
        for (const auto& [id, e] : s.entities) {
            if (e.id != id) {
                throw FormatError("the entity stored under '" + id + "' has the ID '" + e.id + "'");
            }
            while (kept != kept_.end() && kept->first < id) kept = kept_.erase(kept);
            if (kept == kept_.end() || kept->first != id) kept = kept_.emplace_hint(kept, id, Kept{});
            Kept& k = kept->second;
            if (k.text.empty() || k.entity != e) {
                std::string text = encode_entity(id, e);
                text.shrink_to_fit();
                k.entity = e;
                k.text = std::move(text);
            }
            size += k.text.size() + 2;  // and the comma and the line end before the next
            ++kept;
        }
        kept_.erase(kept, kept_.end());

        // Then they are joined, in a string of the right size, which matters in a large store.
        ojson rng = ojson::object();
        rng["state"] = to_hex16(s.rng.state);
        rng["inc"] = to_hex16(s.rng.inc);
        std::string out;
        out.reserve(size + 256);  // 256 for the lines before and after the entities
        out += "{\n";
        out += "  \"log_position\": " + std::to_string(s.log_position) + ",\n";
        out += "  \"rng\": " + rng.dump() + ",\n";
        out += "  \"entities\": {";
        bool first_entity = true;
        for (const auto& [id, k] : kept_) {
            out += first_entity ? "\n" : ",\n";
            first_entity = false;
            out += k.text;
        }
        out += first_entity ? "}\n" : "\n  }\n";
        out += "}\n";
        return out;
    });
}

std::string encode_record(const LogRecord& r) {
    return guarded([&] {
        ojson j = ojson::object();
        switch (r.type) {
        case RecordType::Op:
            j["t"] = "op";
            j["op"] = op_name(r.op.type);
            j["entity"] = r.op.entity;
            if (r.op.type == OpType::Create) {
                // Everything the new entity starts with (format 3, D-075). A create has no `value`
                // and no `arg`, so they are not written, as no record writes another's fields.
                j["kind"] = r.op.kind;
                j["values"] = encode_values(r.op.values);
            } else {
                j["value"] = r.op.value;
                j["arg"] = encode_value(r.op.arg, false);
            }
            break;
        case RecordType::Roll:
            j["t"] = "roll";
            j["count"] = r.count;
            j["sides"] = r.sides;
            j["tag"] = r.tag;
            j["dice"] = r.dice;
            break;
        case RecordType::Player:
            if (r.turn < 1) throw below_one("turn");
            j["t"] = "player";
            j["turn"] = r.turn;  // straight after "t" (format 3)
            j["player"] = r.player;
            j["text"] = r.text;
            break;
        case RecordType::Whisper:
            j["t"] = "whisper";
            j["player"] = r.player;
            j["text"] = r.text;
            break;
        case RecordType::Narration:
            j["t"] = "narration";
            j["text"] = r.text;
            break;
        case RecordType::Summary:
            if (r.folded < 1) throw below_one("folded");
            j["t"] = "summary";
            j["folded"] = r.folded;
            j["text"] = r.text;
            break;
        case RecordType::Usage:
            if (r.summary_call && r.narrator_call) {
                throw FormatError("a usage line is for one call: 'summary_call' and 'narrator_call' are both set");
            }
            if (r.input_tokens < 0) throw negative_tokens("input");
            if (r.output_tokens < 0) throw negative_tokens("output");
            if (r.by_kind) {
                if (r.cached_tokens < 0) throw negative_tokens("cached");
                if (r.written_tokens < 0) throw negative_tokens("written");
                check_token_kinds(r.input_tokens, r.cached_tokens, r.written_tokens);
            }
            j["t"] = "usage";
            j["call"] = r.summary_call ? kSummaryCall : r.narrator_call ? kNarratorCall : kTurnCall;
            if (r.by_kind) j["model"] = r.model;
            j["input"] = r.input_tokens;
            if (r.by_kind) {
                j["cached"] = r.cached_tokens;
                j["written"] = r.written_tokens;
            }
            j["output"] = r.output_tokens;
            break;
        // ---- Stage six (design section 9, BRIEF-S6-09) ----
        case RecordType::Brief:
            j["t"] = "brief";
            j["text"] = r.text;
            j["thinker"] = r.thinker;
            break;
        case RecordType::Flag:
            if (r.turn < 1) throw below_one("turn");
            if (!known_flag_kind(r.flag_kind)) throw unknown_flag_kind(r.flag_kind);
            if (r.words.empty()) throw FormatError("'words' must hold at least one word");
            for (const std::string& w : r.words) {
                if (w.empty()) throw FormatError("'words' must not hold an empty word");
            }
            j["t"] = "flag";
            j["turn"] = r.turn;
            j["kind"] = r.flag_kind;
            j["words"] = r.words;
            break;
        case RecordType::Opening:
        case RecordType::Closing:
            if (r.turn < 1) throw below_one("turn");
            j["t"] = r.type == RecordType::Opening ? "opening" : "closing";
            j["turn"] = r.turn;
            break;
        case RecordType::Correction:
            if (r.turn < 1) throw below_one("turn");
            if (r.by.empty()) throw FormatError("'by' must not be empty");
            if (r.note.empty()) throw FormatError("'note' must not be empty");
            j["t"] = "correction";
            j["turn"] = r.turn;
            j["by"] = r.by;
            j["note"] = r.note;
            j["rewrite"] = r.rewrite;
            break;
        case RecordType::Replaced:
            if (r.turn < 1) throw below_one("turn");
            j["t"] = "replaced";
            j["turn"] = r.turn;
            j["from"] = static_cast<std::uint64_t>(r.from);
            break;
        // ---- Stage seven (design section 9, format 4) ----
        case RecordType::Action: {
            if (r.name.empty()) throw empty_text("name");
            ojson args = embedded_json(r.args_json, "args");
            if (!args.is_object()) throw FormatError("'args' must be an object");
            j["t"] = "action";
            j["name"] = r.name;
            j["args"] = std::move(args);
            if (r.error.empty()) {
                j["result"] = embedded_json(r.result_json, "result");
            } else {
                j["error"] = r.error;
            }
            break;
        }
        case RecordType::PutBack:
            if (r.turn < 1) throw below_one("turn");
            if (r.reason.empty()) throw empty_text("reason");
            j["t"] = "put_back";
            j["turn"] = r.turn;
            j["from"] = static_cast<std::uint64_t>(r.from);
            j["reason"] = r.reason;
            break;
        case RecordType::Carried:
            if (r.from_format < 1) throw below_one("format");
            j["t"] = "carried";
            j["format"] = r.from_format;
            j["content_hash"] = r.from_hash;
            break;
        default:
            throw FormatError("unknown record type " + std::to_string(static_cast<int>(r.type)));
        }
        return j.dump() + "\n";
    });
}

SaveHeader decode_header(std::string_view text, bool older_too) {
    const json j = parse_object(text);
    // The format comes first: another format may lay out the other fields differently, so nothing
    // after it is read unless it is one read here. Format 3 has the same fields.
    const json& format = field(j, "format");
    if (!format.is_number_integer()) throw FormatError(field_name("format") + " must be an integer");
    const auto is_format = [&](int n) {
        return format.is_number_unsigned() ? format.get<std::uint64_t>() == static_cast<std::uint64_t>(n)
                                           : format.get<std::int64_t>() == n;
    };
    const std::string known = std::to_string(kSaveFormat);
    const std::string only = "; this engine reads only format " + known;
    if (is_format(1)) throw FormatError("save format 1 was made before stage four" + only, SaveProblem::Older);
    if (is_format(2)) throw FormatError("save format 2 was made before stage six" + only, SaveProblem::Older);
    if (is_format(3) && !older_too) {
        throw FormatError("save format 3 was made before stage seven; 'mythosline carry' makes a new save from it",
                          SaveProblem::Older);
    }
    // A number of 0 or more is read as unsigned, whatever its size.
    if (format.is_number_unsigned() && format.get<std::uint64_t>() > static_cast<std::uint64_t>(kSaveFormat)) {
        throw FormatError("save format " + format.dump() + " was made by a newer version; this one reads format " + known,
                          SaveProblem::Newer);
    }
    if (!is_format(3) && !is_format(kSaveFormat)) throw FormatError("unsupported save format " + format.dump());

    SaveHeader h;
    h.format = format.get<int>();
    h.experience = string_field(j, "experience");
    h.content_hash = string_field(j, "content_hash");
    h.start_scene = string_field(j, "start_scene");
    only_fields(j, {"format", "experience", "content_hash", "start_scene"});
    return h;
}

Snapshot decode_snapshot(std::string_view text) {
    const json j = parse_object(text);
    Snapshot s;

    const json& position = field(j, "log_position");
    if (!position.is_number_unsigned() ||
        position.get<std::uint64_t>() > std::numeric_limits<std::size_t>::max()) {
        throw FormatError(field_name("log_position") + " must be a non-negative integer");
    }
    s.log_position = static_cast<std::size_t>(position.get<std::uint64_t>());

    const json& rng = field(j, "rng");
    if (!rng.is_object()) throw FormatError(field_name("rng") + " must be an object");
    try {
        s.rng.state = hex_word(rng, "state");
        s.rng.inc = hex_word(rng, "inc");
        only_fields(rng, {"state", "inc"});
    } catch (const FormatError& e) {
        throw FormatError(field_name("rng") + ": " + e.what());
    }

    const json& entities = field(j, "entities");
    if (!entities.is_object()) throw FormatError(field_name("entities") + " must be an object");
    for (auto it = entities.begin(); it != entities.end(); ++it) {
        const std::string& id = it.key();
        try {
            const json& ej = it.value();
            if (!ej.is_object()) throw FormatError("must be an object");
            Entity e;
            e.id = id;
            e.kind = string_field(ej, "kind");
            e.values = values_field(ej);
            only_fields(ej, {"kind", "values"});
            s.entities.emplace(id, std::move(e));
        } catch (const FormatError& x) {
            throw FormatError("entity '" + id + "': " + x.what());
        }
    }

    only_fields(j, {"log_position", "rng", "entities"});
    return s;
}

LogRecord decode_record(std::string_view line) {
    const json j = parse_object(line);
    const std::string t = string_field(j, "t");
    LogRecord r;
    if (t == "op") {
        r.type = RecordType::Op;
        const std::string op = string_field(j, "op");
        if (!parse_op_name(op, r.op.type)) throw FormatError("unknown operation '" + op + "'");
        r.op.entity = string_field(j, "entity");
        if (r.op.type == OpType::Create) {
            // The values are read as they stand; the store checks them against the schema when
            // the session replays the line.
            r.op.kind = string_field(j, "kind");
            r.op.values = values_field(j);
            only_fields(j, {"t", "op", "entity", "kind", "values"});
        } else {
            r.op.value = string_field(j, "value");
            const json& arg = field(j, "arg");
            try {
                r.op.arg = decode_value(arg, false);
            } catch (const FormatError& e) {
                throw FormatError(field_name("arg") + ": " + e.what());
            }
            only_fields(j, {"t", "op", "entity", "value", "arg"});
        }
    } else if (t == "roll") {
        r.type = RecordType::Roll;
        r.count = int_field(j, "count");
        r.sides = int_field(j, "sides");
        r.tag = string_field(j, "tag");
        const json& dice = field(j, "dice");
        const std::string bad = field_name("dice") + " must be an array of integers";
        if (!dice.is_array()) throw FormatError(bad);
        for (const json& d : dice) {
            int die = 0;
            if (!as_int(d, die)) throw FormatError(bad);
            r.dice.push_back(die);
        }
        only_fields(j, {"t", "count", "sides", "tag", "dice"});
    } else if (t == "player") {
        // The player is stored as it was written, an empty one included: the session decides
        // whether it names a player character, and whether the turns are numbered in order.
        r.type = RecordType::Player;
        r.turn = at_least_one_field(j, "turn");
        r.player = string_field(j, "player");
        r.text = string_field(j, "text");
        only_fields(j, {"t", "turn", "player", "text"});
    } else if (t == "whisper") {
        r.type = RecordType::Whisper;
        r.player = string_field(j, "player");
        r.text = string_field(j, "text");
        only_fields(j, {"t", "player", "text"});
    } else if (t == "narration") {
        r.type = RecordType::Narration;
        r.text = string_field(j, "text");
        only_fields(j, {"t", "text"});
    } else if (t == "summary") {
        r.type = RecordType::Summary;
        r.folded = at_least_one_field(j, "folded");
        r.text = string_field(j, "text");
        only_fields(j, {"t", "folded", "text"});
    } else if (t == "usage") {
        r.type = RecordType::Usage;
        const std::string call = string_field(j, "call");
        if (call == kSummaryCall) {
            r.summary_call = true;
        } else if (call == kNarratorCall) {
            r.narrator_call = true;
        } else if (call != kTurnCall) {
            throw FormatError("unknown call '" + call + "'");
        }
        r.input_tokens = token_field(j, "input");
        r.output_tokens = token_field(j, "output");
        // The kinds are known together or not at all, as in every line of format 3.
        if (j.contains("model") || j.contains("cached") || j.contains("written")) {
            r.by_kind = true;
            r.model = string_field(j, "model");
            r.cached_tokens = token_field(j, "cached");
            r.written_tokens = token_field(j, "written");
            check_token_kinds(r.input_tokens, r.cached_tokens, r.written_tokens);
        }
        only_fields(j, {"t", "call", "model", "input", "cached", "written", "output"});
    } else if (t == "brief") {
        r.type = RecordType::Brief;
        r.text = string_field(j, "text");
        r.thinker = string_field(j, "thinker");
        only_fields(j, {"t", "text", "thinker"});
    } else if (t == "flag") {
        r.type = RecordType::Flag;
        r.turn = at_least_one_field(j, "turn");
        r.flag_kind = string_field(j, "kind");
        if (!known_flag_kind(r.flag_kind)) throw unknown_flag_kind(r.flag_kind);
        r.words = strings_field(j, "words");
        only_fields(j, {"t", "turn", "kind", "words"});
    } else if (t == "opening" || t == "closing") {
        r.type = t == "opening" ? RecordType::Opening : RecordType::Closing;
        r.turn = at_least_one_field(j, "turn");
        only_fields(j, {"t", "turn"});
    } else if (t == "correction") {
        // The player character and the note are stored as written, as a player line's player is:
        // the session decides what to make of them.
        r.type = RecordType::Correction;
        r.turn = at_least_one_field(j, "turn");
        r.by = string_field(j, "by");
        r.note = string_field(j, "note");
        r.rewrite = bool_field(j, "rewrite");
        only_fields(j, {"t", "turn", "by", "note", "rewrite"});
    } else if (t == "replaced") {
        // Whether `from` is before this line is load_save's to check: it alone knows the line's place.
        r.type = RecordType::Replaced;
        r.turn = at_least_one_field(j, "turn");
        r.from = position_field(j, "from");
        only_fields(j, {"t", "turn", "from"});
    } else if (t == "action") {
        // Whether the experience has an action of this name is the session's to say.
        r.type = RecordType::Action;
        r.name = string_field(j, "name");
        if (r.name.empty()) throw empty_text("name");
        if (!field(j, "args").is_object()) throw FormatError(field_name("args") + " must be an object");
        // Read again with the keys in the line's own order, which `j` does not keep.
        const ojson ordered = ojson::parse(line);
        r.args_json = ordered.at("args").dump();
        if (j.contains("error")) {
            if (j.contains("result")) throw FormatError("an action has 'result' or 'error', not both");
            r.error = string_field(j, "error");
            if (r.error.empty()) throw empty_text("error");
        } else {
            field(j, "result");
            r.result_json = ordered.at("result").dump();
        }
        only_fields(j, {"t", "name", "args", "result", "error"});
    } else if (t == "put_back") {
        // Whether `from` is before this line is load_save's to check, as for a replaced line.
        r.type = RecordType::PutBack;
        r.turn = at_least_one_field(j, "turn");
        r.from = position_field(j, "from");
        r.reason = string_field(j, "reason");
        if (r.reason.empty()) throw empty_text("reason");
        only_fields(j, {"t", "turn", "from", "reason"});
    } else if (t == "carried") {
        r.type = RecordType::Carried;
        r.from_format = at_least_one_field(j, "format");
        r.from_hash = string_field(j, "content_hash");
        only_fields(j, {"t", "format", "content_hash"});
    } else {
        throw FormatError("unknown record type '" + t + "'");
    }
    return r;
}

}  // namespace engine::save_detail
