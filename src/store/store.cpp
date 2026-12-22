#include "engine/store.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "engine/hash.hpp"

namespace engine {

namespace {

using Exists = std::function<bool(std::string_view)>;

std::string expected(ValueKind want, ValueKind got) {
    return std::string("expected ") + (want == ValueKind::Integer ? "an " : "a ") + kind_name(want) +
           ", got " + kind_name(got);
}

std::string unknown_reference(const std::string& id) {
    return "unknown reference '" + id + "'";
}

// Checks one element of a list declared by `list_decl`: its kind is `items`, it is not itself a
// list, and a reference names something `exists` knows.
std::string check_element(const ValueDecl& list_decl, const Value& e, const Exists& exists) {
    if (list_decl.items && e.kind() != *list_decl.items) return expected(*list_decl.items, e.kind());
    if (e.kind() == ValueKind::List) return "a list cannot contain a list";
    if (const auto* r = std::get_if<Ref>(&e.data)) {
        if (!exists(r->id)) return unknown_reference(r->id);
    }
    return "";
}

// The number of Unicode code points in UTF-8 `text`, as lint.toml's max_length counts them (design
// section 18): a byte that does not start a valid sequence (or one cut short, overlong, a surrogate
// or above U+10FFFF) counts as one on its own.
std::size_t code_points(std::string_view text) {
    std::size_t count = 0;
    std::size_t i = 0;
    while (i < text.size()) {
        const auto b0 = static_cast<unsigned char>(text[i]);
        std::size_t len = 0;
        std::uint32_t cp = 0;
        std::uint32_t least = 0;
        if (b0 < 0x80) {
            len = 1;
            cp = b0;
        } else if ((b0 & 0xE0) == 0xC0) {
            len = 2;
            cp = b0 & 0x1Fu;
            least = 0x80;
        } else if ((b0 & 0xF0) == 0xE0) {
            len = 3;
            cp = b0 & 0x0Fu;
            least = 0x800;
        } else if ((b0 & 0xF8) == 0xF0) {
            len = 4;
            cp = b0 & 0x07u;
            least = 0x10000;
        }
        bool ok = len != 0 && i + len <= text.size();
        for (std::size_t k = 1; ok && k < len; ++k) {
            const auto b = static_cast<unsigned char>(text[i + k]);
            if ((b & 0xC0) != 0x80) {
                ok = false;
            } else {
                cp = (cp << 6) | (b & 0x3Fu);
            }
        }
        if (ok && (cp < least || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))) ok = false;
        ++count;
        i += ok ? len : 1;
    }
    return count;
}

// [a-z][a-z0-9_]*: section 7's rule for file names, which a made entity's name follows too.
bool is_plain_name(std::string_view name) {
    if (name.empty() || name[0] < 'a' || name[0] > 'z') return false;
    for (char c : name) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
    }
    return true;
}

// The loader's words for a name that breaks the rule (src/loader/path_rules.cpp).
std::string bad_name(std::string_view name) {
    return "names must use lower-case letters, digits and underscores, starting with a letter: '" +
           std::string(name) + "'";
}

std::string over_items(std::size_t n, std::int64_t max, const char* verb) {
    return std::string("the list ") + verb + " " + std::to_string(n) + " items, above the maximum " +
           std::to_string(max);
}

// Whether `a + b` fits in 64 bits, computed without overflowing.
bool add_fits(std::int64_t a, std::int64_t b) {
    if (b > 0) return a <= std::numeric_limits<std::int64_t>::max() - b;
    if (b < 0) return a >= std::numeric_limits<std::int64_t>::min() - b;
    return true;
}

// The kind of the entity `id` names: the store's own record of it, or, for an ID the store does not
// hold, the part before its first dot (IDs are "<kind>.<name>", design section 7).
std::string kind_of(const std::map<std::string, Entity, std::less<>>& entities, const std::string& id) {
    const auto it = entities.find(id);
    if (it != entities.end()) return it->second.kind;
    return id.substr(0, id.find('.'));
}

// Whether some kind's `seen_through` names the list value `value` and the entity `id` is of that
// kind: then a player may have seen it through the list, and it must stay in it (design section 17).
bool kept_by_list(const Schema& schema, const std::map<std::string, Entity, std::less<>>& entities,
                  std::string_view value, const std::string& id) {
    const auto kind = schema.kinds.find(kind_of(entities, id));
    return kind != schema.kinds.end() && !kind->second.seen_through.empty() && kind->second.seen_through == value;
}

std::size_t count_of(const List& list, const Value& item) {
    std::size_t n = 0;
    for (const Value& v : list) {
        if (v == item) ++n;
    }
    return n;
}

// The first entity in `now`, in its order, that a list named by its kind's `seen_through` keeps and
// that `next` holds fewer times than `now` does; nullptr if none.
const Ref* first_dropped(const Schema& schema, const std::map<std::string, Entity, std::less<>>& entities,
                         std::string_view value, const List& now, const List& next) {
    for (const Value& item : now) {
        const auto* ref = std::get_if<Ref>(&item.data);
        if (ref == nullptr || !kept_by_list(schema, entities, value, ref->id)) continue;
        if (count_of(next, item) < count_of(now, item)) return ref;
    }
    return nullptr;
}

std::string kept_reason(const std::string& where, const Op& op, const std::string& id) {
    return where + "'" + id + "' cannot be taken out of " + op.entity + "." + op.value +
           ": a player who has seen it through this list keeps it";
}

// Every check of a Create (design section 8, D-075), in the order the first that applies is given:
// its kind, its name, whether its ID is taken, an undeclared value, a missing value, and each value
// against its declaration. `exists` does not yet know the new entity, so a value naming it is an
// unknown reference.
std::string create_problem(const Schema& schema, const std::map<std::string, Entity, std::less<>>& entities,
                           const Exists& exists, const Op& op) {
    const std::string where = op.entity + ": ";
    const auto kind = schema.kinds.find(op.kind);
    if (kind == schema.kinds.end()) return where + "no schema declares kind '" + op.kind + "'";
    const std::string prefix = op.kind + ".";
    const std::string_view entity = op.entity;
    const std::string_view name = entity.starts_with(prefix) ? entity.substr(prefix.size()) : entity;
    if (!entity.starts_with(prefix) || !is_plain_name(name)) return where + bad_name(name);
    if (entities.find(op.entity) != entities.end()) return where + "'" + op.entity + "' is already taken";
    const auto& decls = kind->second.values;
    for (const auto& [value, v] : op.values) {
        if (decls.find(value) == decls.end()) {
            return where + "'" + value + "' is not a value of kind '" + op.kind + "'";
        }
    }
    for (const auto& [value, decl] : decls) {
        if (op.values.find(value) == op.values.end()) return where + "missing value '" + value + "'";
    }
    for (const auto& [value, v] : op.values) {
        std::string reason = check_value(decls.at(value), v, exists);
        if (!reason.empty()) return where + value + ": " + reason;
    }
    return "";
}

}  // namespace

std::string check_value(const ValueDecl& decl, const Value& v, const Exists& exists) {
    if (v.kind() != decl.kind) return expected(decl.kind, v.kind());
    if (const auto* i = std::get_if<std::int64_t>(&v.data)) {
        if (decl.min && *i < *decl.min) {
            return std::to_string(*i) + " is below the minimum " + std::to_string(*decl.min);
        }
        if (decl.max && *i > *decl.max) {
            return std::to_string(*i) + " is above the maximum " + std::to_string(*decl.max);
        }
    } else if (const auto* r = std::get_if<Ref>(&v.data)) {
        if (!exists(r->id)) return unknown_reference(r->id);
    } else if (const auto* list = std::get_if<List>(&v.data)) {
        for (std::size_t n = 0; n < list->size(); ++n) {
            std::string reason = check_element(decl, (*list)[n], exists);
            if (!reason.empty()) return "element " + std::to_string(n + 1) + ": " + reason;
        }
    }
    // The size limits, after every other check (D-091, item 5).
    if (const auto* text = std::get_if<std::string>(&v.data); text != nullptr && decl.max_length) {
        const auto n = static_cast<std::int64_t>(code_points(*text));
        if (n > *decl.max_length) {
            return "the text is " + std::to_string(n) + " characters long, above the maximum " +
                   std::to_string(*decl.max_length);
        }
    } else if (const auto* list = std::get_if<List>(&v.data); list != nullptr && decl.max_items) {
        if (static_cast<std::int64_t>(list->size()) > *decl.max_items) {
            return over_items(list->size(), *decl.max_items, "has");
        }
    }
    return "";
}

Store::Store(Schema schema) : schema_(std::move(schema)) {}

std::string Store::insert(Entity e) {
    const auto kind = schema_.kinds.find(e.kind);
    if (kind == schema_.kinds.end()) return "no schema for kind '" + e.kind + "'";
    if (entities_.find(e.id) != entities_.end()) return "duplicate entity '" + e.id + "'";
    const auto& decls = kind->second.values;
    for (const auto& [name, decl] : decls) {
        if (e.values.find(name) == e.values.end()) return "missing value '" + name + "'";
    }
    for (const auto& [name, value] : e.values) {
        if (decls.find(name) == decls.end()) {
            return "'" + name + "' is not a value of kind '" + e.kind + "'";
        }
    }
    // Entities arrive one at a time, so references are not checked here.
    const Exists any = [](std::string_view) { return true; };
    for (const auto& [name, value] : e.values) {
        std::string reason = check_value(decls.at(name), value, any);
        if (!reason.empty()) return name + ": " + reason;
    }
    std::string id = e.id;
    entities_.emplace(std::move(id), std::move(e));
    return "";
}

const Schema& Store::schema() const {
    return schema_;
}

const Entity* Store::find(std::string_view id) const {
    const auto it = entities_.find(id);
    return it == entities_.end() ? nullptr : &it->second;
}

const Value* Store::get(std::string_view id, std::string_view value) const {
    const Entity* e = find(id);
    if (e == nullptr) return nullptr;
    const auto it = e->values.find(std::string(value));
    return it == e->values.end() ? nullptr : &it->second;
}

std::vector<std::string> Store::ids() const {
    std::vector<std::string> out;
    out.reserve(entities_.size());
    for (const auto& entry : entities_) out.push_back(entry.first);
    return out;
}

bool Store::may_refer_to(std::string_view id) const {
    return entities_.contains(id) || schema_.actions.contains(id);
}

std::string Store::make_create(std::string_view kind, std::string_view name,
                               const std::map<std::string, Value>& given, Op& out) const {
    Op op;
    op.type = OpType::Create;
    op.entity = std::string(kind) + "." + std::string(name);
    op.kind = std::string(kind);
    op.values = given;
    // Every value not given takes its schema default, as an authored entity's does; one with no
    // default stays missing, and is refused below.
    if (const auto k = schema_.kinds.find(op.kind); k != schema_.kinds.end()) {
        for (const auto& [value, decl] : k->second.values) {
            if (decl.default_value && op.values.find(value) == op.values.end()) {
                op.values.emplace(value, *decl.default_value);
            }
        }
    }
    const Exists exists = [this](std::string_view id) { return may_refer_to(id); };
    std::string reason = create_problem(schema_, entities_, exists, op);
    if (!reason.empty()) return reason;
    out = std::move(op);
    return "";
}

std::string Store::apply(const Op& op) {
    const Exists exists = [this](std::string_view id) { return may_refer_to(id); };
    if (op.type == OpType::Create) {
        std::string reason = create_problem(schema_, entities_, exists, op);
        if (!reason.empty()) return reason;
        entities_.emplace(op.entity, Entity{op.entity, op.kind, op.values});
        if (saved_) pending_.push_back(op);
        return "";
    }
    const std::string where = op.entity + "." + op.value + ": ";
    const auto entity = entities_.find(op.entity);
    if (entity == entities_.end()) return where + "unknown entity '" + op.entity + "'";
    const ValueDecl* decl = schema_.find(entity->second.kind, op.value);
    const auto slot = entity->second.values.find(op.value);
    if (decl == nullptr || slot == entity->second.values.end()) {
        return where + "'" + op.value + "' is not a value of '" + op.entity + "'";
    }
    Value& current = slot->second;

    // Every check comes before the one change, so a refused operation changes nothing.
    switch (op.type) {
        case OpType::Set: {
            std::string reason = check_value(*decl, op.arg, exists);
            if (!reason.empty()) return where + reason;
            const auto* now = std::get_if<List>(&current.data);
            const auto* next = std::get_if<List>(&op.arg.data);
            if (now != nullptr && next != nullptr) {
                if (const Ref* dropped = first_dropped(schema_, entities_, op.value, *now, *next)) {
                    return kept_reason(where, op, dropped->id);
                }
            }
            current = op.arg;
            break;
        }
        case OpType::Adjust: {
            const auto* now = std::get_if<std::int64_t>(&current.data);
            if (decl->kind != ValueKind::Integer || now == nullptr) {
                return where + "cannot adjust '" + op.value + "': it is not an integer";
            }
            const auto* amount = std::get_if<std::int64_t>(&op.arg.data);
            if (amount == nullptr) {
                return where + "expected an integer amount, got " + kind_name(op.arg.kind());
            }
            if (!add_fits(*now, *amount)) {
                return where + "adjusting " + std::to_string(*now) + " by " + std::to_string(*amount) +
                       " overflows a 64-bit integer";
            }
            Value result{*now + *amount};
            std::string reason = check_value(*decl, result, exists);
            if (!reason.empty()) return where + reason;
            current = std::move(result);
            break;
        }
        case OpType::Add: {
            auto* list = std::get_if<List>(&current.data);
            if (decl->kind != ValueKind::List || list == nullptr) {
                return where + "cannot add to '" + op.value + "': it is not a list";
            }
            std::string reason = check_element(*decl, op.arg, exists);
            if (!reason.empty()) return where + reason;
            if (decl->max_items && static_cast<std::int64_t>(list->size()) + 1 > *decl->max_items) {
                return where + over_items(list->size() + 1, *decl->max_items, "would have");
            }
            list->push_back(op.arg);
            break;
        }
        case OpType::Remove: {
            auto* list = std::get_if<List>(&current.data);
            if (decl->kind != ValueKind::List || list == nullptr) {
                return where + "cannot remove from '" + op.value + "': it is not a list";
            }
            auto it = list->begin();
            while (it != list->end() && !(*it == op.arg)) ++it;
            if (it == list->end()) {
                return where + "'" + to_display(op.arg) + "' is not in " + op.entity + "." + op.value;
            }
            const auto* ref = std::get_if<Ref>(&op.arg.data);
            if (ref != nullptr && kept_by_list(schema_, entities_, op.value, ref->id)) {
                return kept_reason(where, op, ref->id);
            }
            list->erase(it);
            break;
        }
        case OpType::Create:
            break;  // handled above
    }
    if (saved_) pending_.push_back(op);
    return "";
}

void Store::begin() {
    if (saved_) throw std::logic_error("Store::begin: a transaction is already open");
    saved_ = entities_;
    pending_.clear();
}

std::vector<Op> Store::commit() {
    if (!saved_) throw std::logic_error("Store::commit: no transaction is open");
    saved_.reset();
    std::vector<Op> ops = std::move(pending_);
    pending_.clear();
    return ops;
}

void Store::rollback() {
    if (!saved_) throw std::logic_error("Store::rollback: no transaction is open");
    entities_ = std::move(*saved_);
    saved_.reset();
    pending_.clear();
}

bool Store::in_transaction() const {
    return saved_.has_value();
}

std::string Store::digest() const {
    std::uint64_t h = fnv1a64("");
    std::string line;
    for (const auto& [id, entity] : entities_) {
        for (const auto& [name, value] : entity.values) {
            line = id;
            line += '.';
            line += name;
            line += " = ";
            line += to_display(value);
            line += '\n';
            h = fnv1a64(line, h);
        }
    }
    return to_hex16(h);
}

}  // namespace engine
