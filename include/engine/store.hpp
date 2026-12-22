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

enum class OpType { Set, Adjust, Add, Remove, Create };

// One change to state (design section 8). A Create (from stage six, D-075) makes a new entity: it
// holds everything the entity starts with, so replaying it needs no schema defaults.
struct Op {
    OpType type = OpType::Set;
    std::string entity;  // entity ID; for Create, the new entity's ID, "<kind>.<name>"
    std::string value;   // value name; empty for Create
    Value arg;           // Set: the new value; Adjust: an Integer amount; Add/Remove: one list element
    std::string kind{};                   // Create only: the new entity's kind
    std::map<std::string, Value> values{};  // Create only: every value it starts with, defaults filled in
    friend bool operator==(const Op&, const Op&) = default;
};

// Checks `v` against `decl`. Returns "" if it fits, otherwise a reason such as "0 is below the minimum 1".
// `exists` says whether a reference may name an ID; it is used for references and lists of references.
// Where there is a store, that is Store::may_refer_to.
// After those checks come the size limits (from stage six, D-091 item 5): a text longer than its
// `max_length`, counted in Unicode code points, and a list with more items than its `max_items`.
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

    // Whether a reference may name `id`: an entity in the store, or one of schema().actions (from
    // stage seven, D-105). Every check of a reference in play asks this: apply, make_create, a
    // loaded snapshot's and an action's arguments'. An action holds no values and is not an entity:
    // find() and get() do not know it.
    bool may_refer_to(std::string_view id) const;

    // Checks `op` against the schema and current state. If it fits, applies it and returns "".
    // Otherwise returns the reason and changes nothing. A Create is checked in full, as make_create
    // checks one, since one read back from a save never went through make_create. A Remove or a Set
    // that would take an entity out of a list named by its kind's `seen_through` is refused (design
    // section 17): what a player has seen through a list stays seen.
    std::string apply(const Op& op);

    // Builds a Create of an entity of `kind` named `name` from the values `given` (by value name),
    // filling in every value not given from its schema default. Returns "" and fills `out`, or the
    // reason it cannot be made, as apply would refuse it. Changes nothing.
    std::string make_create(std::string_view kind, std::string_view name,
                            const std::map<std::string, Value>& given, Op& out) const;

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
