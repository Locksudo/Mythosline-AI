#include "engine/value.hpp"

#include <string_view>

namespace engine {

namespace {

struct KindName {
    ValueKind kind;
    const char* name;
};

constexpr KindName kKindNames[] = {
    {ValueKind::Integer, "integer"},
    {ValueKind::Boolean, "boolean"},
    {ValueKind::Text, "text"},
    {ValueKind::Reference, "reference"},
    {ValueKind::List, "list"},
};

void write_display(const Value& v, std::string& out) {
    if (const auto* i = std::get_if<std::int64_t>(&v.data)) {
        out += std::to_string(*i);
    } else if (const auto* b = std::get_if<bool>(&v.data)) {
        out += *b ? "true" : "false";
    } else if (const auto* s = std::get_if<std::string>(&v.data)) {
        out += '"';
        for (char c : *s) {
            if (c == '\\' || c == '"') out += '\\';
            out += c;
        }
        out += '"';
    } else if (const auto* r = std::get_if<Ref>(&v.data)) {
        out += r->id;
    } else if (const auto* list = std::get_if<List>(&v.data)) {
        out += '[';
        for (std::size_t n = 0; n < list->size(); ++n) {
            if (n > 0) out += ", ";
            write_display((*list)[n], out);
        }
        out += ']';
    }
}

}  // namespace

ValueKind Value::kind() const {
    if (std::holds_alternative<std::int64_t>(data)) return ValueKind::Integer;
    if (std::holds_alternative<bool>(data)) return ValueKind::Boolean;
    if (std::holds_alternative<std::string>(data)) return ValueKind::Text;
    if (std::holds_alternative<Ref>(data)) return ValueKind::Reference;
    return ValueKind::List;
}

const char* kind_name(ValueKind kind) {
    for (const auto& k : kKindNames) {
        if (k.kind == kind) return k.name;
    }
    return "";
}

bool parse_kind_name(std::string_view name, ValueKind& out) {
    for (const auto& k : kKindNames) {
        if (name == k.name) {
            out = k.kind;
            return true;
        }
    }
    return false;
}

std::string to_display(const Value& v) {
    std::string out;
    write_display(v, out);
    return out;
}

}  // namespace engine
