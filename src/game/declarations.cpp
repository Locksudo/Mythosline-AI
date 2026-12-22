// Values and declarations: turning TOML nodes into Values and ValueDecls, with a problem for every
// node that does not fit.
#include "builder.hpp"

#include <cstddef>
#include <cstdint>
#include <utility>
#include <variant>

#include "engine/store.hpp"

namespace engine::game_detail {
namespace {

void add(std::vector<Problem>& problems, const SourcePos& pos, std::string message) {
    problems.push_back(Problem{pos, std::move(message)});
}

std::string in_quotes(std::string_view text) {
    return "'" + std::string(text) + "'";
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

// Check 5 for one converted value that is not a list: a reference names an entity or an action.
bool reference_exists(const Node& node, const Value& v, const IdSet& ids, std::vector<Problem>& problems) {
    const auto* ref = std::get_if<Ref>(&v.data);
    if (ref == nullptr || ids.find(ref->id) != ids.end()) return true;
    add(problems, node.pos, "unknown reference " + in_quotes(ref->id));
    return false;
}

// A text node read as a value kind name, for `kind` and `items`.
std::optional<ValueKind> read_kind(const Node& node, std::vector<Problem>& problems) {
    const auto* name = std::get_if<std::string>(&node.data);
    if (name == nullptr) {
        add(problems, node.pos, expected(kind_name(ValueKind::Text), node));
        return std::nullopt;
    }
    ValueKind kind = ValueKind::Integer;
    if (!parse_kind_name(*name, kind)) {
        add(problems, node.pos, "unknown kind " + in_quotes(*name));
        return std::nullopt;
    }
    return kind;
}

}  // namespace

const char* toml_type_name(const Node& node) {
    if (std::holds_alternative<std::int64_t>(node.data)) return "integer";
    if (std::holds_alternative<double>(node.data)) return "float";
    if (std::holds_alternative<bool>(node.data)) return "boolean";
    if (std::holds_alternative<std::string>(node.data)) return "string";
    if (std::holds_alternative<NodeArray>(node.data)) return "array";
    return "table";
}

std::string expected(std::string_view what, const Node& node) {
    return "expected " + std::string(what) + ", got " + toml_type_name(node);
}

std::optional<std::int64_t> read_integer(const Node& node, std::vector<Problem>& problems) {
    std::optional<Value> v = read_scalar(node, ValueKind::Integer, problems);
    if (!v) return std::nullopt;
    return std::get<std::int64_t>(v->data);
}

std::optional<Audience> read_audience(const Node& node, std::vector<Problem>& problems) {
    const auto* word = std::get_if<std::string>(&node.data);
    if (word == nullptr) {
        add(problems, node.pos, expected(kind_name(ValueKind::Text), node));
        return std::nullopt;
    }
    if (*word == "everyone") return Audience::Everyone;
    if (*word == "owner") return Audience::Owner;
    if (*word == "storyteller") return Audience::Storyteller;
    add(problems, node.pos, "unknown audience " + in_quotes(*word) + ": it must be everyone, owner or storyteller");
    return std::nullopt;
}

std::optional<Value> read_value(const Node& node, const ValueDecl& decl, const IdSet& ids,
                                std::string_view prefix, std::vector<Problem>& problems) {
    // Checks 4 and 5 together, element by element, so that a list reports every wrong element and
    // every dangling reference, each at its own position, even when they sit side by side.
    Value v;
    bool converted = true;
    bool ok = true;
    if (decl.kind != ValueKind::List) {
        std::optional<Value> scalar = read_scalar(node, decl.kind, problems);
        if (!scalar) return std::nullopt;
        ok = reference_exists(node, *scalar, ids, problems);
        v = std::move(*scalar);
    } else {
        const auto* array = std::get_if<NodeArray>(&node.data);
        if (array == nullptr) {
            add(problems, node.pos, expected(kind_name(ValueKind::List), node));
            return std::nullopt;
        }
        if (!decl.items || *decl.items == ValueKind::List) return std::nullopt;  // not a usable declaration
        List items;
        for (const Node& element : array->items) {
            std::optional<Value> e = read_scalar(element, *decl.items, problems);
            if (!e) {
                converted = false;
                continue;
            }
            if (!reference_exists(element, *e, ids, problems)) ok = false;
            items.push_back(std::move(*e));
        }
        if (!converted) return std::nullopt;
        v.data.emplace<List>(std::move(items));
    }
    // References were resolved above, each at its own position; check_value is left the range.
    const std::function<bool(std::string_view)> any = [](std::string_view) { return true; };
    const std::string reason = check_value(decl, v, any);
    if (!reason.empty()) {
        add(problems, node.pos, std::string(prefix) + reason);
        ok = false;
    }
    if (!ok) return std::nullopt;
    return v;
}

Declared read_decl(const std::string& name, const Node& node, DeclRole role, bool report_missing,
                   const IdSet& ids, std::vector<Problem>& problems) {
    Declared out;
    out.decl.name = name;
    out.decl.pos = node.key_pos;
    const auto* table = std::get_if<NodeTable>(&node.data);
    if (table == nullptr) {
        add(problems, node.key_pos, in_quotes(name) + " must be a table");
        return out;
    }

    // The kind first: which other keys are allowed depends on it.
    bool kind_known = false;
    if (const Node* kind = table->find("kind")) {
        if (std::optional<ValueKind> k = read_kind(*kind, problems)) {
            out.decl.kind = *k;
            kind_known = true;
        }
    } else if (report_missing) {
        add(problems, node.key_pos, "missing key 'kind'");
    }
    const bool is_integer = kind_known && out.decl.kind == ValueKind::Integer;
    const bool is_list = kind_known && out.decl.kind == ValueKind::List;

    bool items_bad = false;
    const Node* min_node = nullptr;
    const Node* default_node = nullptr;
    const Node* alias_node = nullptr;
    for (std::size_t i = 0; i < table->keys.size() && i < table->values.size(); ++i) {
        const std::string& key = table->keys[i];
        const Node& value = table->values[i];
        if (key == "kind") continue;
        if (key == "min" || key == "max") {
            if (kind_known && !is_integer) {
                add(problems, value.key_pos, in_quotes(key) + " is only allowed for integers");
                continue;
            }
            if (std::optional<Value> v = read_scalar(value, ValueKind::Integer, problems)) {
                const std::int64_t n = std::get<std::int64_t>(v->data);
                if (key == "min") {
                    out.decl.min = n;
                    min_node = &value;
                } else {
                    out.decl.max = n;
                }
            }
        } else if (key == "items") {
            if (kind_known && !is_list) {
                add(problems, value.key_pos, "'items' is only allowed for lists");
                continue;
            }
            const std::optional<ValueKind> items = read_kind(value, problems);
            if (!items) {
                items_bad = true;
            } else if (*items == ValueKind::List) {
                add(problems, value.pos, "a list cannot contain a list");
                items_bad = true;
            } else {
                out.decl.items = *items;
            }
        } else if ((key == "default" || key == "storyteller" || key == "audience" || key == "alias" ||
                    key == "max_length" || key == "max_items") &&
                   role == DeclRole::Param) {
            add(problems, value.key_pos, in_quotes(key) + " is not allowed for parameters");
        } else if (key == "alias") {
            alias_node = &value;  // checked below: whether it is allowed depends on `items` too
        } else if (key == "max_length") {
            if (kind_known && out.decl.kind != ValueKind::Text) {
                add(problems, value.key_pos, "'max_length' is only allowed for text values");
                continue;
            }
            if (std::optional<std::int64_t> n = read_integer(value, problems)) {
                if (*n < 1) {
                    add(problems, value.pos, "'max_length' must be at least 1");
                } else {
                    out.decl.max_length = *n;
                }
            }
        } else if (key == "max_items") {
            if (kind_known && !is_list) {
                add(problems, value.key_pos, "'max_items' is only allowed for lists");
                continue;
            }
            if (std::optional<std::int64_t> n = read_integer(value, problems)) {
                if (*n < 0) {
                    add(problems, value.pos, "'max_items' must be at least 0");
                } else {
                    out.decl.max_items = *n;
                }
            }
        } else if (key == "audience") {
            out.audience = read_audience(value, problems);  // any kind, and independent of `storyteller`
        } else if (key == "storyteller") {
            if (is_list) {
                add(problems, value.key_pos, "'storyteller' is not allowed for lists");
                continue;
            }
            if (std::optional<Value> v = read_scalar(value, ValueKind::Boolean, problems)) {
                out.decl.storyteller = std::get<bool>(v->data);
            }
        } else if (key == "default") {
            default_node = &value;
            out.default_given = true;
        } else {
            add(problems, value.key_pos, "unknown key " + in_quotes(key));
        }
    }

    // `alias` (from stage six, D-091 item 3): a text value or a list of texts, which the look-up
    // matches by its words. A list whose items could not be read is not judged.
    if (alias_node != nullptr) {
        const bool texts = out.decl.kind == ValueKind::Text || (is_list && out.decl.items == ValueKind::Text);
        if (kind_known && !(is_list && !out.decl.items) && !texts) {
            add(problems, alias_node->key_pos, "'alias' is only allowed for text values and lists of texts");
        } else if (std::optional<Value> v = read_scalar(*alias_node, ValueKind::Boolean, problems)) {
            out.decl.alias = std::get<bool>(v->data);
        }
    }

    out.usable = kind_known;
    if (is_list && !out.decl.items) {
        if (!items_bad && report_missing) add(problems, node.key_pos, "missing key 'items'");
        out.usable = false;
    }
    if (out.decl.min && out.decl.max && *out.decl.min > *out.decl.max) {
        add(problems, min_node->pos,
            "'min' " + std::to_string(*out.decl.min) + " is above 'max' " + std::to_string(*out.decl.max));
        out.usable = false;
    }
    // A default can be checked only against a declaration that is itself usable.
    if (default_node != nullptr && out.usable) {
        if (std::optional<Value> v = read_value(*default_node, out.decl, ids, "", problems)) {
            out.decl.default_value = std::move(*v);
        }
    }
    return out;
}

}  // namespace engine::game_detail
