// Cards (BRIEF-S6-06, test 1; design section 14, D-077): an entity written out by the engine from the
// store, its pronoun and voice first, then its other values in schema order, each that some player
// but not every player may see marked with who may, the values no player may see gathered under
// "Storyteller only", and the IDs of the entities that cite it. Each card is compared with its
// exact text, as the turn's fresh part or a look-up gives it.
#include <cstddef>
#include <string>
#include <vector>

#include "look.hpp"

using namespace made_test;

namespace {

const std::string kMarcus = "character.marcus";
const std::string kDebt = "fact.marcus_debt";
const std::string kDebtText =
    "Marcus, the Prince's gatekeeper, owes a blood debt to Lucien Grey, the Baron of the docks, who wants the "
    "Prince's Elysium for himself.";
const std::string kPrinceText =
    "The city's vampires answer to Prince Cornelius Vey, who has held the title for sixty years from the old Harrow "
    "Street opera house. He declared the opera house Elysium: inside it no vampire may harm another, and no one "
    "enters without his leave, which his gatekeepers grant or refuse in his name.";
const std::string kFerryWords = "I will carry your debt across the river.";

// Wren's card as the session begins: her clan and what she knows are her own player's to see; her
// attitude and allegiance no player's, under "Storyteller only". No entity cites her yet.
std::string wren_card(const std::string& knows, const std::string& cited) {
    return "### character.wren\n"
           "name = \"Wren Castell\"\n"
           "concept = \"A neonate courier carrying a sealed letter that must reach the Prince tonight\"\n"
           "clan = \"Toreador\" (seen by character.wren's player only)\n"
           "hunger = 2\n"
           "health_max = 6\n"
           "health_superficial = 0\n"
           "health_aggravated = 0\n"
           "willpower_max = 5\n"
           "willpower_superficial = 0\n"
           "willpower_aggravated = 0\n"
           "attribute.charisma = 3\n"
           "attribute.wits = 2\n"
           "attribute.resolve = 2\n"
           "skill.persuasion = 2\n"
           "skill.intimidation = 1\n"
           "skill.awareness = 1\n"
           "knows = " +
           knows +
           " (seen by character.wren's player only)\n"
           "Storyteller only:\n"
           "attitude = 0\n"
           "allegiance = \"\"\n" +
           cited;
}

// Marcus's card: he is no player's character, so his clan and what he knows are no player's to see,
// with his attitude and allegiance, all under "Storyteller only", in schema order.
std::string marcus_card(const std::string& cited) {
    return "### character.marcus\n"
           "name = \"Marcus\"\n"
           "concept = \"An old, patient vampire who keeps Elysium's gate for the Prince\"\n"
           "hunger = 1\n"
           "health_max = 6\n"
           "health_superficial = 0\n"
           "health_aggravated = 0\n"
           "willpower_max = 5\n"
           "willpower_superficial = 2\n"
           "willpower_aggravated = 0\n"
           "attribute.charisma = 2\n"
           "attribute.wits = 3\n"
           "attribute.resolve = 3\n"
           "skill.persuasion = 1\n"
           "skill.intimidation = 3\n"
           "skill.awareness = 3\n"
           "Storyteller only:\n"
           "clan = \"Ventrue\"\n"
           "attitude = 0\n"
           "allegiance = \"Lucien Grey, the Baron of the docks, to whom he owes a blood debt\"\n"
           "knows = [fact.prince, fact.marcus_debt]\n" +
           cited;
}

std::string card_of(const Request& r, const std::string& id) {
    return card_in(present_of(fresh_of(r)), id);
}

void cards() {
    Game game = made_game();
    ScriptedBackend model;
    ScriptedBackend narrator;
    Session session(game, roles(model, narrator), Dice::seeded(kSeed));

    // Turn 1: the cards of who is present, and two facts by look-up. Marcus's debt is known to Marcus
    // alone, so its text is no player's to see; the Prince is known to both player characters
    // (seen_through = "knows"), so its text is every player's and not marked.
    model.push(ask({call("c1", "engine.look", look_id(kDebt)), call("c2", "engine.look", look_id("fact.prince"))}));
    push_narration(model, narrator, "The rain keeps on.");
    const TurnResult first = session.play_turn(kWren, "I look at the gatekeeper.");
    CHECK_EQ(first.call_results.size(), std::size_t{2});
    if (first.call_results.size() == 2) {
        CHECK_TEXT(look_result(first.call_results[0]), "### fact.marcus_debt\n"
                                                       "Storyteller only:\n"
                                                       "text = \"" + kDebtText + "\"\n"
                                                       "Cited by: character.marcus\n"
                                                       "\n");
        CHECK_TEXT(look_result(first.call_results[1]), "### fact.prince\n"
                                                       "text = \"" + kPrinceText + "\"\n"
                                                       "Cited by: character.ash, character.marcus, character.wren\n"
                                                       "\n");
    }
    CHECK_EQ(model.requests().size(), std::size_t{2});
    if (model.requests().empty()) return;
    const Request& turn_one = model.requests().front();
    CHECK_TEXT(card_of(turn_one, kWren), wren_card("[fact.prince]", ""));
    CHECK_TEXT(card_of(turn_one, kMarcus), marcus_card("Cited by: scene.elysium_gate\n"));
    // Ash's clan is his own player's, as Wren's is hers.
    CHECK(contains(card_of(turn_one, kAsh), "\nclan = \"Nosferatu\" (seen by character.ash's player only)\n"));

    // Turn 2: Wren learns Marcus's secret, so the fact's text is now seen by her player alone; the
    // Storyteller makes Ilse; and Wren swears a promise to Marcus, which cites them both.
    model.push(ask({call("c3", "action.learn", R"({"character":"character.wren","fact":"fact.marcus_debt"})"),
                    call("c4", "engine.create", create_args("person", "ilse", kIlseValues)),
                    call("c5", "action.swear", swear_promise(kWren, kMarcus, "ferry_debt", kFerryWords))}));
    model.push(ask({call("c6", "engine.look", look_id(kDebt)), call("c7", "engine.look", look_id("person.ilse")),
                    call("c8", "engine.look", look_id("promise.ferry_debt"))}));
    push_narration(model, narrator, "Marcus says nothing.");
    const TurnResult second = session.play_turn(kWren, "I tell him I know.");
    CHECK_EQ(second.applied_calls, 3);
    CHECK_EQ(second.rejected_calls, 0);
    CHECK_EQ(second.call_results.size(), std::size_t{6});
    if (second.call_results.size() == 6) {
        CHECK_TEXT(look_result(second.call_results[3]), "### fact.marcus_debt\n"
                                                        "text = \"" + kDebtText +
                                                            "\" (seen by character.wren's player only)\n"
                                                            "Cited by: character.marcus, character.wren\n"
                                                            "\n");
        // A made person: pronoun and voice first, then her other values in schema order.
        CHECK_TEXT(look_result(second.call_results[4]), "### person.ilse\n"
                                                        "pronoun = \"she\"\n"
                                                        "voice = \"slow and dry\"\n"
                                                        "epithet = \"the ferryman's widow\"\n"
                                                        "Storyteller only:\n"
                                                        "attitude = 0\n"
                                                        "notes = \"\"\n"
                                                        "\n");
        CHECK_TEXT(look_result(second.call_results[5]), "### promise.ferry_debt\n"
                                                        "words = \"" + kFerryWords + "\"\n"
                                                        "owed_to = character.marcus\n"
                                                        "witnesses = [character.wren]\n"
                                                        "faded = false\n"
                                                        "\n");
    }

    // Turn 3: the promise is listed on the cards of those it names, in byte order with the scene.
    push_narration(model, narrator, "The door stays shut.");
    session.play_turn(kAsh, "I wait.");
    const Request& turn_three = model.requests().back();
    CHECK_TEXT(card_of(turn_three, kMarcus), marcus_card("Cited by: promise.ferry_debt, scene.elysium_gate\n"));
    CHECK_TEXT(card_of(turn_three, kWren),
               wren_card("[fact.prince, fact.marcus_debt]", "Cited by: promise.ferry_debt\n"));
}

}  // namespace

int main() {
    run("cards", cards);
    return test_result();
}
