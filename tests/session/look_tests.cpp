// engine.look (BRIEF-S6-06, test 4; design section 14, D-077): by ID, that entity's card; by words,
// the cards of every entity whose ID, index value and alias values hold every word, whatever the case
// of the letters A to Z, at most 20 and then "and N more"; "nothing found under: " when nothing is;
// a faded entity found like any other; each rejection with its reason. A look-up is never applied
// or rejected: it does not count towards the retry limit, and nothing of it reaches the listener or
// the save.
#include <cstddef>
#include <string>
#include <vector>

#include "look.hpp"

using namespace made_test;

namespace {

const std::string kMarcus = "character.marcus";
const std::string kFerryWords = "I will carry your debt across the river.";
const std::string kTooManyRejected = "Too many of the Storyteller's requests were refused; the turn has ended.";

// The fixture, with a list of texts that the look-up also matches (`alias = true`) on people, and a
// promise's `faded` that the Storyteller may set.
Game look_game() {
    Game game = made_game();
    KindSchema& person = game.schema.kinds.at("person");
    ValueDecl names;
    names.name = "names";
    names.kind = ValueKind::List;
    names.items = ValueKind::Text;
    names.default_value = Value{List{}};
    names.alias = true;
    person.values.emplace("names", names);
    person.order.push_back("names");
    game.schema.kinds.at("promise").values.at("faded").storyteller = true;
    return game;
}

const std::string kIlseCard =
    "### person.ilse\n"
    "pronoun = \"she\"\n"
    "voice = \"slow and dry\"\n"
    "epithet = \"the ferryman's widow\"\n"
    "names = [\"Ilse Brandt\"]\n"
    "Storyteller only:\n"
    "attitude = 0\n"
    "notes = \"\"\n"
    "\n";

std::string clerk(int n) {
    return std::string("clerk_") + (n < 10 ? "0" : "") + std::to_string(n);
}

void finds_by_id_and_by_words() {
    const Game game = look_game();
    ScriptedBackend model;
    ScriptedBackend narrator;
    Session session(game, roles(model, narrator), Dice::seeded(kSeed));

    // Ilse, with an alias list; 25 clerks; a promise to Marcus, marked to fade.
    std::vector<ToolCall> make;
    make.push_back(call("m0", "engine.create",
                        create_args("person", "ilse",
                                    R"({"epithet":"the ferryman's widow","pronoun":"she","voice":"slow and dry",)"
                                    R"("names":["Ilse Brandt"]})")));
    for (int n = 1; n <= 25; ++n) {
        make.push_back(call("m" + std::to_string(n), "engine.create",
                            create_args("person", clerk(n), R"({"epithet":"a clerk of the court"})")));
    }
    make.push_back(call("s1", "action.swear", swear_promise(kWren, kMarcus, "ferry_debt", kFerryWords)));
    make.push_back(call("s2", "engine.set_value", set_args("promise.ferry_debt", "faded", "true")));
    model.push(ask(make));

    const std::vector<std::pair<std::string, std::string>> looks = {
        {"l1", look_id(kMarcus)},
        {"l2", look_words({"widow"})},
        {"l3", look_words({"ferryman", "widow"})},
        {"l4", look_words({"FERRYMAN"})},
        {"l5", look_words({"brandt"})},
        {"l6", look_words({"ferryman's"})},
        {"l7", look_words({"clerk"})},
        {"l8", look_words({"the", "hidden", "door"})},
        {"l9", look_words({"Ferry", "debt"})},
        {"l10", look_id("character.nobody")},
    };
    std::vector<ToolCall> look_calls;
    for (const auto& [id, args] : looks) look_calls.push_back(call(id, "engine.look", args));
    model.push(ask(look_calls));

    // Each rejection, with its reason.
    const std::vector<std::pair<std::string, std::string>> refused = {
        {R"({"id":"character.marcus","words":["gate"]})", "give either 'id' or 'words'"},
        {R"({})", "give either 'id' or 'words'"},
        {R"({"id":5})", "parameter 'id': expected a text"},
        {R"({"words":"widow"})", "parameter 'words': expected a list of texts"},
        {R"({"words":["widow",1]})", "parameter 'words': expected a list of texts"},
        {R"({"words":[]})", "parameter 'words': give at least one word"},
        {R"({"words":["...", " "]})", "parameter 'words': give at least one word"},
        {R"({"id":"character.marcus","where":"here"})", "unknown parameter 'where'"},
        {R"(["character.marcus"])", "the arguments are not a JSON object"},
    };
    std::vector<ToolCall> bad;
    for (std::size_t i = 0; i < refused.size(); ++i) {
        bad.push_back(call("r" + std::to_string(i + 1), "engine.look", refused[i].first));
    }
    model.push(ask(bad));
    push_narration(model, narrator, "The court is crowded.");

    const TurnResult turn = session.play_turn(kWren, "Who is here?");
    CHECK_EQ(turn.applied_calls, 28);
    CHECK_EQ(turn.rejected_calls, 0);  // a look-up is never rejected, whatever its answer
    CHECK(turn.notices.empty());
    CHECK_EQ(turn.model_calls, 4);
    CHECK_EQ(turn.call_results.size(), make.size() + looks.size() + refused.size());
    if (turn.call_results.size() != make.size() + looks.size() + refused.size()) return;
    const auto result = [&](std::size_t i) { return turn.call_results[make.size() + i]; };

    // By ID: Marcus's card, citing the promise just sworn to him.
    const std::string marcus = look_result(result(0));
    CHECK_LINES(headings(marcus), (Lines{kMarcus}));
    CHECK(ends_with(marcus, "\nCited by: promise.ferry_debt, scene.elysium_gate\n\n"));
    // By one word and by two, in any case, by her epithet (her index value), and by her alias list;
    // a word given with punctuation counts as the words it splits into ("ferryman" and "s").
    for (std::size_t i = 1; i <= 5; ++i) CHECK_TEXT(look_result(result(i)), kIlseCard);
    // 25 clerks: the first 20 in byte order of ID, then how many more.
    const std::string clerks = look_result(result(6));
    Lines first_twenty;
    for (int n = 1; n <= 20; ++n) first_twenty.push_back("person." + clerk(n));
    CHECK_LINES(headings(clerks), first_twenty);
    CHECK(ends_with(clerks, "\nepithet = \"a clerk of the court\"\nnames = []\nStoryteller only:\nattitude = 0\n"
                            "notes = \"\"\n\nand 5 more\n"));
    // Nothing found: never that the thing does not exist.
    CHECK_EQ(look_result(result(7)), std::string("nothing found under: the hidden door"));
    // A faded entity is found like any other, by the words of its ID.
    CHECK_TEXT(look_result(result(8)), "### promise.ferry_debt\n"
                                       "words = \"" + kFerryWords + "\"\n"
                                       "owed_to = character.marcus\n"
                                       "witnesses = [character.wren]\n"
                                       "faded = true\n"
                                       "\n");
    CHECK_EQ(look_result(result(9)), std::string("nothing found under: character.nobody"));

    for (std::size_t i = 0; i < refused.size(); ++i) {
        CHECK_EQ(result(looks.size() + i), rejection(refused[i].second));
    }
    // The model is sent each rejection as an error, and each look-up's result as an answer.
    const std::vector<Request>& sent = model.requests();
    CHECK_EQ(sent.size(), std::size_t{4});
    if (sent.size() == 4) {
        for (const ToolResult& r : results_in(sent[2].messages.back())) CHECK(!r.is_error);
        for (const ToolResult& r : results_in(sent[3].messages.back())) CHECK(r.is_error);
        CHECK_EQ(results_in(sent[3].messages.back()).size(), refused.size());
    }
}

// Five look-ups, one of them rejected, and a rejected engine.set_value, at a retry limit of 1: the
// turn goes on; the second rejected engine.set_value ends it. No look-up reaches the listener or the
// save.
void look_ups_never_count() {
    const Game game = made_game();
    TempDir tmp("look_retry");
    const fs::path dir = tmp / "save";
    SessionOptions opts;
    opts.retry_limit = 1;
    ScriptedBackend model;
    Recorder r;
    TurnResult turn;
    {
        Session session(game, model, Dice::seeded(kSeed), opts, dir);
        const std::string too_high = set_args(kMarcus, "attitude", "9");
        model.push(ask({call("l1", "engine.look", look_id(kMarcus)), call("l2", "engine.look", look_words({"wren"})),
                        call("l3", "engine.look", look_words({"nobody"})), call("l4", "engine.look", "{}"),
                        call("l5", "engine.look", look_id("scene.court")),
                        call("v1", "engine.set_value", too_high)}));
        model.push(ask({call("v2", "engine.set_value", too_high)}));
        model.push(say("Never sent."));
        turn = session.play_turn(kWren, "I look around.", r.listener());
    }
    CHECK_EQ(turn.model_calls, 2);
    CHECK_EQ(turn.rejected_calls, 2);
    CHECK_EQ(turn.applied_calls, 0);
    CHECK(turn.notices == (std::vector<Notice>{{NoticeKind::TooManyRejected, kTooManyRejected}}));
    CHECK_EQ(turn.call_results.size(), std::size_t{7});
    CHECK_EQ(model.remaining(), std::size_t{1});
    // The listener heard the notice alone, and the save holds no line of a look-up.
    CHECK_LINES(r.lines, (Lines{"notice " + kTooManyRejected}));
    CHECK_LINES(log_lines(dir),
                (Lines{player_line(1, kWren, "I look around."), kUsage, kUsage, brief_line("", ""), narration_line("")}));
}

}  // namespace

int main() {
    run("finds_by_id_and_by_words", finds_by_id_and_by_words);
    run("look_ups_never_count", look_ups_never_count);
    return test_result();
}
