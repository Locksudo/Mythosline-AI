// The Storyteller's engine.create refused (BRIEF-S6-04, test 2): each reason in the brief's table,
// one call to a turn so that no turn reaches the retry limit, answered with exactly that reason.
// Nothing is logged and no listener member is called for any, and each counts as a rejected call.
#include <cstddef>
#include <string>
#include <vector>

#include "made.hpp"

using namespace made_test;

namespace {

// A session over `game`, saved, so that each refusal can be shown to leave no line in the log.
struct Saved {
    Scripted model;
    Session session;
    fs::path dir;

    Saved(const Game& game, const fs::path& d) : session(game, model.roles(), Dice::seeded(kSeed), {}, d), dir(d) {}
};

// One turn whose one call is engine.create with `args`, which must be rejected with `reason`.
void expect_refused(Saved& s, const std::string& args, const std::string& reason, int line) {
    const std::string digest = s.session.store().digest();
    const std::size_t lines_before = log_lines(s.dir).size();
    s.model.push(ask({call("c1", "engine.create", args)}));
    push_narration(s.model, "Nothing comes of it.");
    Recorder r;
    const TurnResult turn = s.session.play_turn(kWren, "I wait.", r.listener());
    if (turn.call_results != std::vector<std::string>{rejection(reason)}) {
        std::cerr << "expect_refused at line " << line << ": " << args << '\n';
    }
    CHECK(turn.call_results == std::vector<std::string>{rejection(reason)});
    CHECK_EQ(turn.rejected_calls, 1);
    CHECK_EQ(turn.applied_calls, 0);
    CHECK(turn.notices.empty());
    CHECK_LINES(r.lines, Lines{});
    CHECK_EQ(s.session.store().digest(), digest);
    const std::vector<ToolResult> results = results_in(s.model.requests().back().messages.back());
    CHECK(results.size() == 1 && results[0].is_error && results[0].call_id == "c1");
    // The turn's Player, two Usage, Brief, the narrator's Usage and Narration records, and nothing else.
    CHECK_LINES(briefs_marked(log_lines_from(s.dir, lines_before)),
                (Lines{player_line(turn.turn, kWren, "I wait."), kUsage, kUsage, kBriefMark, kNarratorUsage,
                       narration_line("Nothing comes of it.")}));
}

#define REFUSED(saved, args, reason) expect_refused((saved), (args), (reason), __LINE__)

// A name of `length` letters, for a text past its limit.
std::string letters(std::size_t length) {
    return std::string(length, 'a');
}

void the_brief_s_reasons() {
    const Game game = made_game();
    TempDir tmp("create_refused");
    Saved s(game, tmp / "save");
    const std::string epithet = R"("epithet":"the boatman")";

    // As for every built-in tool, over kind, name and values in that order.
    REFUSED(s, "[]", "the arguments are not a JSON object");
    REFUSED(s, "not json", "the arguments are not a JSON object");
    REFUSED(s, R"({"name":"x","values":{}})", "missing parameter 'kind'");
    REFUSED(s, R"({"values":{}})", "missing parameter 'kind'");
    REFUSED(s, R"({"kind":"person","values":{}})", "missing parameter 'name'");
    REFUSED(s, R"({"kind":"person","name":"x"})", "missing parameter 'values'");
    REFUSED(s, R"({"kind":"person","name":"x","values":{},"pronoun":"he"})", "unknown parameter 'pronoun'");

    // A parameter of the wrong JSON type.
    REFUSED(s, R"({"kind":7,"name":"x","values":{}})", "parameter 'kind': expected a text");
    REFUSED(s, R"({"kind":null,"name":7,"values":7})", "parameter 'kind': expected a text");
    REFUSED(s, R"({"kind":"person","name":["x"],"values":{}})", "parameter 'name': expected a text");
    REFUSED(s, R"({"kind":"person","name":"x","values":[]})", "parameter 'values': expected an object");
    REFUSED(s, R"({"kind":"person","name":"x","values":"{}"})", "parameter 'values': expected an object");

    // A declared kind that is not creatable, and one not declared at all (the store's reason).
    REFUSED(s, create_args("promise", "oath", R"({"words":"I swear."})"),
            "kind 'promise' cannot be made with engine.create");
    REFUSED(s, create_args("vampire", "x", R"({"clan":7})"), "vampire.x: no schema declares kind 'vampire'");

    // A value that cannot be converted by its declaration.
    REFUSED(s, create_args("person", "x", R"({"attitude":"warm",)" + epithet + "}"),
            "person.x: attitude: expected an integer");
    REFUSED(s, create_args("person", "x", R"({"attitude":1.5,)" + epithet + "}"),
            "person.x: attitude: expected an integer");
    REFUSED(s, create_args("person", "x", R"({"attitude":"99999999999999999999",)" + epithet + "}"),
            "person.x: attitude: the integer 99999999999999999999 does not fit in 64 bits");
    REFUSED(s, create_args("person", "x", R"({"attitude":9223372036854775808,)" + epithet + "}"),
            "person.x: attitude: the integer 9223372036854775808 does not fit in 64 bits");
    REFUSED(s, create_args("person", "x", R"({"epithet":["the boatman"]})"), "person.x: epithet: expected a text");
    REFUSED(s, create_args("person", "x", R"({"epithet":null})"), "person.x: epithet: expected a text");

    // A key the kind does not declare, as the store words it.
    REFUSED(s, create_args("person", "x", R"({"colour":"grey",)" + epithet + "}"),
            "person.x: 'colour' is not a value of kind 'person'");

    // The values are converted in byte order of their names, and the first that fails is the reason.
    REFUSED(s, create_args("person", "x", R"({"voice":7,"attitude":"warm","colour":"grey"})"),
            "person.x: attitude: expected an integer");
    REFUSED(s, create_args("person", "x", R"({"voice":7,"attitude":1,"colour":"grey"})"),
            "person.x: 'colour' is not a value of kind 'person'");
    REFUSED(s, create_args("person", "x", R"({"voice":7,"attitude":1,"pronoun":"he"})"),
            "person.x: voice: expected a text");
    // Before the store's own checks, the name's included.
    REFUSED(s, create_args("person", "Bad Name", R"({"attitude":"warm"})"),
            "person.Bad Name: attitude: expected an integer");

    // The store's reasons, as make_create and apply give them.
    REFUSED(s, create_args("person", "Ilse", kIlseValues),
            "person.Ilse: names must use lower-case letters, digits and underscores, starting with a letter: 'Ilse'");
    REFUSED(s, create_args("person", "", kIlseValues),
            "person.: names must use lower-case letters, digits and underscores, starting with a letter: ''");
    REFUSED(s, create_args("person", "ilse", R"({"pronoun":"she"})"), "person.ilse: missing value 'epithet'");
    REFUSED(s, create_args("person", "ilse", R"({"notes":")" + letters(81) + R"(",)" + epithet + "}"),
            "person.ilse: notes: the text is 81 characters long, above the maximum 80");
    REFUSED(s, create_args("person", "ilse", R"({"attitude":"4",)" + epithet + "}"),
            "person.ilse: attitude: 4 is above the maximum 3");
    REFUSED(s, create_args("person", "ilse", R"({"attitude":-4,)" + epithet + "}"),
            "person.ilse: attitude: -4 is below the minimum -3");

    // A text at its limit is accepted; then the same name a second time is taken.
    s.model.push(ask({call("c1", "engine.create",
                           create_args("person", "ilse", R"({"notes":")" + letters(80) + R"(",)" + epithet + "}"))}));
    push_narration(s.model, "The boatman nods.");
    const TurnResult made = s.session.play_turn(kWren, "Who rows?");
    CHECK(made.call_results == std::vector<std::string>{R"({"ok":true,"id":"person.ilse"})"});
    REFUSED(s, create_args("person", "ilse", kIlseValues), "person.ilse: 'person.ilse' is already taken");
}

// Lists, references and a name an authored file holds, through kinds made creatable for this test.
void reasons_of_other_kinds() {
    Game game = made_game();
    game.schema.kinds.at("promise").creatable = true;
    game.schema.kinds.at("scene").creatable = true;
    TempDir tmp("create_refused_kinds");
    Saved s(game, tmp / "save");
    const std::string owed = R"("owed_to":"character.marcus","words":"I swear.")";

    REFUSED(s, create_args("promise", "oath", R"({"witnesses":["character.wren",7],)" + owed + "}"),
            "promise.oath: witnesses: element 2: expected a reference");
    REFUSED(s, create_args("promise", "oath", R"({"witnesses":"character.wren",)" + owed + "}"),
            "promise.oath: witnesses: expected a list");
    REFUSED(s, create_args("promise", "oath", R"({"witnesses":[["character.wren"]],)" + owed + "}"),
            "promise.oath: witnesses: element 1: expected a reference");
    REFUSED(s, create_args("promise", "oath", R"({"faded":"yes",)" + owed + "}"),
            "promise.oath: faded: expected a boolean");
    REFUSED(s, create_args("promise", "oath", R"({"owed_to":7,"words":"I swear."})"),
            "promise.oath: owed_to: expected a reference");
    REFUSED(s, create_args("promise", "oath", R"({"owed_to":"character.nobody","words":"I swear."})"),
            "promise.oath: owed_to: unknown reference 'character.nobody'");
    REFUSED(s,
            create_args("promise", "oath",
                        R"({"witnesses":["character.wren","character.ash","character.marcus"],)" + owed + "}"),
            "promise.oath: witnesses: the list has 3 items, above the maximum 2");
    REFUSED(s, create_args("scene", "court", R"({"title":"T","description":"D","characters":[]})"),
            "scene.court: 'scene.court' is already taken");

    // Each value read as engine.set_value reads `to`, and a list as an action's list parameter.
    s.model.push(ask({call("c1", "engine.create",
                           create_args("promise", "oath",
                                       R"({"faded":"true","witnesses":["character.ash"],)" + owed + "}"))}));
    push_narration(s.model, "The oath is sworn.");
    const TurnResult made = s.session.play_turn(kWren, "I swear.");
    CHECK(made.call_results == std::vector<std::string>{R"({"ok":true,"id":"promise.oath"})"});
    CHECK_EQ(display_of(s.session.store(), "promise.oath", "faded"), std::string("true"));
    CHECK_EQ(display_of(s.session.store(), "promise.oath", "witnesses"), std::string("[character.ash]"));
}

// A rejected create counts towards the retry limit like any rejected call.
void counts_towards_the_retry_limit() {
    Table t("made", Dice::seeded(kSeed));
    std::vector<ToolCall> calls;
    for (int i = 1; i <= 4; ++i) {
        calls.push_back(call("c" + std::to_string(i), "engine.create", create_args("vampire", "x", "{}")));
    }
    t.model.push(ask(calls));
    t.model.push(say("Never sent."));
    Recorder r;
    const TurnResult turn = t.s().play_turn(kWren, "I wait.", r.listener());
    CHECK_EQ(turn.rejected_calls, 4);
    CHECK_EQ(turn.model_calls, 1);
    CHECK_EQ(turn.notices.size(), std::size_t{1});
    if (!turn.notices.empty()) CHECK(turn.notices[0].kind == NoticeKind::TooManyRejected);
    CHECK_LINES(r.lines, (Lines{"notice " + turn.notices.at(0).text}));
}

// Where no kind is creatable the tool is not offered, and a call to it is an unknown action.
void not_offered_without_a_creatable_kind() {
    const Game game = example_game("v5_coterie");
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed));
    model.push(ask({call("c1", "engine.create", create_args("character", "ilse", "{}"))}));
    push_narration(model, "Rain falls.");
    const TurnResult turn = session.play_turn(kWren, "I wait.");
    CHECK(turn.call_results == std::vector<std::string>{rejection("unknown action 'engine.create'")});
    CHECK_EQ(turn.rejected_calls, 1);
}

}  // namespace

int main() {
    run("the_brief_s_reasons", the_brief_s_reasons);
    run("reasons_of_other_kinds", reasons_of_other_kinds);
    run("counts_towards_the_retry_limit", counts_towards_the_retry_limit);
    run("not_offered_without_a_creatable_kind", not_offered_without_a_creatable_kind);
    return test_result();
}
