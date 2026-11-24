#include "engine/store.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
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
// list, and a reference names an existing entity.
std::string check_element(const ValueDecl& list_decl, const Value& e, const Exists& exists) {
    if (list_decl.items && e.kind() != *list_decl.items) return expected(*list_decl.items, e.kind());
    if (e.kind() == ValueKind::List) return "a list cannot contain a list";
    if (const auto* r = std::get_if<Ref>(&e.data)) {
        if (!exists(r->id)) return unknown_reference(r->id);
    }
    return "";
}

// Whether `a + b` fits in 64 bits, computed without overflowing.
bool add_fits(std::int64_t a, std::int64_t b) {
    if (b > 0) return a <= std::numeric_limits<std::int64_t>::max() - b;
    if (b < 0) return a >= std::numeric_limits<std::int64_t>::min() - b;
    return true;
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

std::string Store::apply(const Op& op) {
    const std::string where = op.entity + "." + op.value + ": ";
    const auto entity = entities_.find(op.entity);
    if (entity == entities_.end()) return where + "unknown entity '" + op.entity + "'";
    const ValueDecl* decl = schema_.find(entity->second.kind, op.value);
    const auto slot = entity->second.values.find(op.value);
    if (decl == nullptr || slot == entity->second.values.end()) {
        return where + "'" + op.value + "' is not a value of '" + op.entity + "'";
    }
    Value& current = slot->second;
    const Exists exists = [this](std::string_view id) { return find(id) != nullptr; };

    // Every check comes before the one change, so a refused operation changes nothing.
    switch (op.type) {
        case OpType::Set: {
            std::string reason = check_value(*decl, op.arg, exists);
            if (!reason.empty()) return where + reason;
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
            list->erase(it);
            break;
        }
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
