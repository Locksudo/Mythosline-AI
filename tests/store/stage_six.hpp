// Helpers shared by the store's stage-six tests (BRIEF-S6-01): values, declarations and schemas
// built in memory, and a check that a refused operation changed nothing.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "check.hpp"
#include "engine/schema.hpp"
#include "engine/store.hpp"
#include "engine/value.hpp"

namespace store_test {

using namespace engine;

inline Value I(std::int64_t v) { return Value{v}; }
inline Value B(bool v) { return Value{v}; }
inline Value T(std::string v) { return Value{std::move(v)}; }
inline Value R(std::string id) { return Value{Ref{std::move(id)}}; }
inline Value L(List items) { return Value{std::move(items)}; }

inline ValueDecl decl(std::string name, ValueKind kind, std::optional<Value> default_value = std::nullopt) {
    ValueDecl d;
    d.name = std::move(name);
    d.kind = kind;
    d.default_value = std::move(default_value);
    return d;
}

inline ValueDecl integer(std::string name, std::int64_t min, std::int64_t max,
                         std::optional<Value> default_value = std::nullopt) {
    ValueDecl d = decl(std::move(name), ValueKind::Integer, std::move(default_value));
    d.min = min;
    d.max = max;
    return d;
}

inline ValueDecl text(std::string name, std::optional<std::int64_t> max_length = std::nullopt,
                      std::optional<Value> default_value = std::nullopt) {
    ValueDecl d = decl(std::move(name), ValueKind::Text, std::move(default_value));
    d.max_length = max_length;
    return d;
}

inline ValueDecl list_of(std::string name, ValueKind items, std::optional<std::int64_t> max_items = std::nullopt,
                         std::optional<Value> default_value = std::nullopt) {
    ValueDecl d = decl(std::move(name), ValueKind::List, std::move(default_value));
    d.items = items;
    d.max_items = max_items;
    return d;
}

// A kind's schema, its `order` the order `decls` are given in.
inline KindSchema kind_schema(std::string kind, std::vector<ValueDecl> decls) {
    KindSchema k;
    k.kind = std::move(kind);
    for (ValueDecl& d : decls) {
        k.order.push_back(d.name);
        std::string name = d.name;
        k.values.emplace(std::move(name), std::move(d));
    }
    return k;
}

inline void add_kind(Schema& s, KindSchema k) {
    std::string name = k.kind;
    s.kinds.emplace(std::move(name), std::move(k));
}

inline Op op(OpType type, std::string entity, std::string value, Value arg) {
    Op o;
    o.type = type;
    o.entity = std::move(entity);
    o.value = std::move(value);
    o.arg = std::move(arg);
    return o;
}

// A Create built by hand, as one read back from a save would be: nothing filled in.
inline Op create(std::string entity, std::string kind, std::map<std::string, Value> values) {
    Op o;
    o.type = OpType::Create;
    o.entity = std::move(entity);
    o.kind = std::move(kind);
    o.values = std::move(values);
    return o;
}

// Applies an operation that must be refused with `reason`, and checks that it changed nothing.
inline void refused(Store& s, const Op& o, const std::string& reason) {
    const std::string before = s.digest();
    const std::vector<std::string> ids = s.ids();
    const Entity* e = s.find(o.entity);
    const std::optional<Entity> copy = e ? std::optional<Entity>(*e) : std::nullopt;
    CHECK_EQ(s.apply(o), reason);
    CHECK_EQ(s.digest(), before);
    CHECK(s.ids() == ids);
    if (copy) {
        CHECK(s.find(o.entity) != nullptr);
        if (s.find(o.entity) != nullptr) CHECK(*s.find(o.entity) == *copy);
    } else {
        CHECK(s.find(o.entity) == nullptr);
    }
}

}  // namespace store_test
