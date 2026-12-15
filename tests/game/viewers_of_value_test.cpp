// viewers_of_value (BRIEF-S6-01; design section 17, D-080) on the fixture `made` and its starting
// store: a fact's text, which only the Storyteller sees by its audience, reaches each player whose
// character's knows lists the fact, in the order of `players`, and no other; a value its audience
// already shows to a player is not widened; and an undeclared value is seen by no one.
//
// The fixture is the two-player sample, in which Wren and Ash both know fact.prince from the start
// and only Marcus, who is no player's, knows fact.marcus_debt. So fact.marcus_debt is the fact that
// starts unseen, and fact.prince the one both see.
#include <string>
#include <vector>

#include "check.hpp"
#include "engine/game.hpp"
#include "engine/loader.hpp"
#include "engine/store.hpp"
#include "support.hpp"

namespace {

using namespace engine;
using game_test::expect_problems;
using Ids = std::vector<std::string>;

Op add(const std::string& entity, const std::string& value, const std::string& id) {
    Op o;
    o.type = OpType::Add;
    o.entity = entity;
    o.value = value;
    o.arg = Value{Ref{id}};
    return o;
}

Ids viewers(const Game& game, const Store& store, const std::string& id, const std::string& value) {
    const Entity* entity = store.find(id);
    CHECK(entity != nullptr);
    if (entity == nullptr) return {"(no entity " + id + ")"};
    return viewers_of_value(game, store, *entity, value);
}

void test_made() {
    const Experience exp = load_experience("fixtures/made");
    std::vector<Problem> problems;
    const Game game = build_game(exp, problems);
    expect_problems(problems, {}, "made");
    Store store(game.schema);
    for (const Entity& e : game.entities) CHECK_EQ(store.insert(e), "");

    const Ids both = {"character.wren", "character.ash"};

    // No player's character knows Marcus's debt: only Marcus does, and he is no player's.
    CHECK(viewers(game, store, "fact.marcus_debt", "text").empty());
    CHECK(viewers(game, store, "fact.prince", "text") == both);

    // Wren learns it: she alone sees its text.
    CHECK_EQ(store.apply(add("character.wren", "knows", "fact.marcus_debt")), "");
    CHECK(viewers(game, store, "fact.marcus_debt", "text") == (Ids{"character.wren"}));

    // Ash learns it too: both, in the order of `players`, each once.
    CHECK_EQ(store.apply(add("character.ash", "knows", "fact.marcus_debt")), "");
    CHECK(viewers(game, store, "fact.marcus_debt", "text") == both);
    CHECK_EQ(store.apply(add("character.ash", "knows", "fact.marcus_debt")), "");  // a second copy
    CHECK(viewers(game, store, "fact.marcus_debt", "text") == both);

    // A non-player character's list widens nothing.
    CHECK_EQ(store.apply(add("character.marcus", "knows", "fact.prince")), "");
    CHECK(viewers(game, store, "fact.prince", "text") == both);

    // Audience everyone: unchanged by the list.
    CHECK(viewers(game, store, "character.marcus", "name") == both);
    CHECK(viewers(game, store, "character.wren", "hunger") == both);
    CHECK(viewers(game, store, "character.wren", "knows") == (Ids{"character.wren"}));  // knows is the owner's
    // Audience owner on a player character: its owner alone, as before.
    CHECK(viewers(game, store, "character.wren", "clan") == (Ids{"character.wren"}));
    CHECK(viewers(game, store, "character.ash", "clan") == (Ids{"character.ash"}));
    // Audience storyteller on a kind that names no seen_through list: no player.
    CHECK(viewers(game, store, "character.marcus", "attitude").empty());
    CHECK(viewers(game, store, "character.marcus", "clan").empty());  // owner, but no player's
    // Undeclared: no one.
    CHECK(viewers(game, store, "fact.prince", "colour").empty());
    CHECK(viewers(game, store, "character.wren", "").empty());

    // It agrees with viewers_of wherever no list is named.
    for (const std::string& id : store.ids()) {
        const Entity* e = store.find(id);
        if (e == nullptr || game.schema.kinds.at(e->kind).seen_through != "") continue;
        for (const auto& [name, decl] : game.schema.kinds.at(e->kind).values) {
            CHECK(viewers_of_value(game, store, *e, name) == viewers_of(game, decl.audience, e->id));
        }
    }
}

// A value its audience already shows to some player is not widened: an owner value on a player
// character whose kind names a seen_through list, built in memory.
void test_not_widened() {
    Game game;
    game.players = {"character.wren", "character.ash"};
    KindSchema character;
    character.kind = "character";
    ValueDecl clan;
    clan.name = "clan";
    clan.kind = ValueKind::Text;
    clan.audience = Audience::Owner;
    ValueDecl known;
    known.name = "known";
    known.kind = ValueKind::List;
    known.items = ValueKind::Reference;
    character.values = {{"clan", clan}, {"known", known}};
    character.seen_through = "known";
    game.schema.kinds.emplace("character", character);
    Store store(game.schema);
    CHECK_EQ(store.insert(Entity{"character.wren", "character",
                                 {{"clan", Value{std::string("Toreador")}}, {"known", Value{List{Value{Ref{"character.ash"}}}}}}}),
             "");
    CHECK_EQ(store.insert(Entity{"character.ash", "character",
                                 {{"clan", Value{std::string("Nosferatu")}}, {"known", Value{List{Value{Ref{"character.wren"}}}}}}}),
             "");
    // Wren knows Ash, but Ash's clan is Ash's own, so Wren does not see it.
    CHECK(viewers_of_value(game, store, *store.find("character.ash"), "clan") == (Ids{"character.ash"}));
    CHECK(viewers_of_value(game, store, *store.find("character.wren"), "clan") == (Ids{"character.wren"}));
}

}  // namespace

int main() {
    test_made();
    test_not_widened();
    return test_result();
}
