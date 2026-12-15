// The index (BRIEF-S6-06, test 3; design section 14): one line for every entity whose card is not in
// the call, "- <ID>" or "- <ID>: <index value>", cut after its 120th character. The system text ends
// with the index of the entities the session began with; the entities made since are listed in the
// fresh part from the turn after they are made. A kind with `index = false`, and an entity whose
// `fade` value is true, have no line. The system text of a continued save is the first run's.
#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include "look.hpp"

using namespace made_test;

namespace {

const std::string kFerryWords = "I will carry your debt across the river.";

Entity entity(const std::string& id, const std::string& kind, std::map<std::string, Value> values) {
    Entity e;
    e.id = id;
    e.kind = kind;
    e.values = std::move(values);
    return e;
}

Value text(const std::string& s) {
    return Value{s};
}

// Ten letters, then ten more, and so on: `n` of them.
std::string letters(std::size_t n) {
    std::string out;
    for (std::size_t i = 0; i < n; ++i) out += static_cast<char>('a' + i % 10);
    return out;
}

// A person's epithet of 130 characters, 131 bytes: "Café" (é is two bytes), a line feed, then
// "keeper " and 118 letters.
const std::string kLongEpithet = "Caf\xC3\xA9\nkeeper " + letters(118);

// The fixture, with skills left out of the index (`index = false`); a person whose epithet is 130
// characters long; a promise marked to fade and one not; and a promise's `faded` that the Storyteller
// may set, so that engine.set_value can mark one made in play.
Game indexed_game() {
    Game game = made_game();
    game.schema.kinds.at("skill").indexed = false;
    game.schema.kinds.at("promise").values.at("faded").storyteller = true;
    game.entities.push_back(entity("person.long", "person",
                                   {{"epithet", text(kLongEpithet)},
                                    {"pronoun", text("")},
                                    {"voice", text("")},
                                    {"attitude", Value{std::int64_t{0}}},
                                    {"notes", text("")}}));
    for (const auto& [name, faded] : {std::pair<const char*, bool>{"kept", false}, {"old", true}}) {
        game.entities.push_back(entity(std::string("promise.") + name, "promise",
                                       {{"words", text(std::string("I keep my word: ") + name + ".")},
                                        {"owed_to", Value{Ref{"character.marcus"}}},
                                        {"witnesses", Value{List{}}},
                                        {"faded", Value{faded}}}));
    }
    std::sort(game.entities.begin(), game.entities.end(),
              [](const Entity& a, const Entity& b) { return a.id < b.id; });
    return game;
}

// The system text's index: every entity of the game, in byte order of ID, but the skills and the
// promise marked to fade. No other schema names an index value, so their lines are IDs alone; the
// long epithet is cut after its 120th character, by characters and not bytes, with its line feed
// as a space.
const std::string kIndex =
    "\n## The index\n"
    "- attribute.charisma\n"
    "- attribute.resolve\n"
    "- attribute.wits\n"
    "- character.ash\n"
    "- character.marcus\n"
    "- character.wren\n"
    "- chronicle.main\n"
    "- fact.marcus_debt\n"
    "- fact.prince\n"
    "- person.long: Caf\xC3\xA9 keeper " +
    letters(108) +
    "\xE2\x80\xA6\n"
    "- promise.kept: I keep my word: kept.\n"
    "- scene.court\n"
    "- scene.elysium_gate\n";

// The fresh part's list of entities made since the session began, from its heading to the story so far.
std::string made_since(const Request& r) {
    const std::string fresh = fresh_of(r);
    const std::string from = "## Made since the session began\n";
    const std::size_t a = fresh.find(from);
    const std::size_t b = fresh.find("\n\n## The story so far\n");
    if (a == std::string::npos || b == std::string::npos || b < a) return "";
    return fresh.substr(a + from.size(), b + 1 - a - from.size());
}

void push_turn(ScriptedBackend& model, ScriptedBackend& narrator, int n) {
    switch (n) {
        case 1:
            model.push(ask({call("c1", "engine.create", create_args("person", "ilse", kIlseValues))}));
            break;
        case 2:
            model.push(ask(
                {call("c2", "action.swear", swear_promise(kWren, "character.marcus", "ferry_debt", kFerryWords))}));
            break;
        case 3:
            model.push(ask({call("c3", "engine.set_value", set_args("promise.ferry_debt", "faded", "true"))}));
            break;
        default:
            break;
    }
    push_narration(model, narrator, "Turn " + std::to_string(n) + " ends.");
}

void the_index() {
    const Game game = indexed_game();
    TempDir tmp("index");
    const fs::path dir = tmp / "save";
    ScriptedBackend model;
    ScriptedBackend narrator;
    std::vector<std::size_t> first_call;  // the index of each turn's first request
    {
        Session session(game, roles(model, narrator), Dice::seeded(kSeed), {}, dir);
        for (int n = 1; n <= 4; ++n) {
            first_call.push_back(model.requests().size());
            push_turn(model, narrator, n);
            const TurnResult turn = session.play_turn(n % 2 == 1 ? kWren : kAsh, "Turn " + std::to_string(n) + ".");
            CHECK_EQ(turn.rejected_calls, 0);
        }
    }
    const std::vector<Request>& sent = model.requests();
    CHECK_EQ(sent.size(), std::size_t{7});
    if (sent.size() != 7) return;

    // The system text ends with the index as the session began, and never changes.
    const std::string& system = sent[0].system;
    CHECK(ends_with(system, "\n" + kIndex));
    if (!ends_with(system, "\n" + kIndex)) std::cerr << "    system text:\n" << system << '\n';
    for (const Request& r : sent) CHECK_EQ(r.system, system);
    CHECK(!contains(system, "person.ilse"));
    CHECK(!contains(system, "promise.old"));
    CHECK(!contains(system, "- skill."));

    // Made in turn 1, Ilse is listed from turn 2, by her epithet; the promise sworn in turn 2 is listed
    // in turn 3 and, marked to fade in turn 3, has left the list in turn 4.
    const std::string ilse = "- person.ilse: the ferryman's widow\n";
    CHECK_TEXT(made_since(sent[first_call[0]]), "(Nothing yet.)\n");
    CHECK_TEXT(made_since(sent[first_call[1]]), ilse);
    CHECK_TEXT(made_since(sent[first_call[2]]), ilse + "- promise.ferry_debt: " + kFerryWords + "\n");
    CHECK_TEXT(made_since(sent[first_call[3]]), ilse);

    // Continued from its save, the session sends the same system text, byte for byte, and the same list.
    ScriptedBackend again;
    ScriptedBackend again_narrator;
    Session resumed = Session::resume(game, roles(again, again_narrator), dir);
    push_narration(again, again_narrator, "Turn 5 ends.");
    resumed.play_turn(kWren, "Turn 5.");
    CHECK_EQ(again.requests().size(), std::size_t{1});
    if (again.requests().empty()) return;
    CHECK(again.requests()[0].system == system);
    CHECK_TEXT(made_since(again.requests()[0]), ilse);
}

}  // namespace

int main() {
    run("the_index", the_index);
    return test_result();
}
