// include/engine/store.hpp
#pragma once
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "engine/schema.hpp"
#include "engine/value.hpp"

namespace engine {

struct Entity {
    std::string id;                        // "character.marcus"
    std::string kind;                      // "character"
    std::map<std::string, Value> values;   // by value name
    friend bool operator==(const Entity&, const Entity&) = default;
};

enum class OpType { Set, Adjust, Add, Remove };

// One change to state (design section 8).
struct Op {
    OpType type = OpType::Set;
    std::string entity;  // entity ID
    std::string value;   // value name
    Value arg;           // Set: the new value; Adjust: an Integer amount; Add/Remove: one list element
    friend bool operator==(const Op&, const Op&) = default;
};

// Checks `v` against `decl`. Returns "" if it fits, otherwise a reason such as "0 is below the minimum 1".
// `exists` says whether an entity ID exists; it is used for references and lists of references.
std::string check_value(const ValueDecl& decl, const Value& v,
                        const std::function<bool(std::string_view)>& exists);

class Store {
public:
    explicit Store(Schema schema);

    // Adds an entity when a session starts or a snapshot loads. Not an operation and not logged.
    // Checks the kind has a schema, every declared value is present, no undeclared value is present,
    // and every value fits (references are not checked here). Returns "" or the reason it was refused.
    std::string insert(Entity e);

    const Schema& schema() const;
    const Entity* find(std::string_view id) const;                       // nullptr if absent
    const Value* get(std::string_view id, std::string_view value) const; // nullptr if absent
    std::vector<std::string> ids() const;                                // sorted

    // Checks `op` against the schema and current state. If it fits, applies it and returns "".
    // Otherwise returns the reason and changes nothing.
    std::string apply(const Op& op);

    // Transactions: between begin() and commit()/rollback(), applied operations are recorded.
    // commit() returns them in order; rollback() restores the state at begin(). Not nestable.
    void begin();
    std::vector<Op> commit();
    void rollback();
    bool in_transaction() const;

    // Fingerprint of the whole state: to_hex16 of fnv1a64 over the lines "<id>.<value> = <to_display>\n"
    // for every entity in ID order and every value in name order.
    std::string digest() const;

private:
    Schema schema_;
    std::map<std::string, Entity, std::less<>> entities_;
    std::optional<std::map<std::string, Entity, std::less<>>> saved_;  // state at begin()
    std::vector<Op> pending_;
};

}  // namespace engine
