// The narration check (BRIEF-S6-12, test 1), over tests/session/fixtures/made (a copy of
// tests/game/fixtures/made) with Marcus's allegiance, which only the Storyteller sees, reading "the
// Prince of Vienna". After each turn's narration, with no model call, a name found only in what no
// player may see is flagged as a possible leak, and a name or a number found nowhere in the store,
// the brief or the players' own lines as unrecorded. Each flag is saved against its turn straight
// after the narration line, given to on_flag and to TurnResult::flags, and told to the Storyteller
// at the end of the next turn's fresh part, and only that turn's; a resumed session tells it the same.
// The words and the checked words of choices 1 and 2 are checked on their own first.
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "made.hpp"
#include "session_detail.hpp"
#include "engine/dice.hpp"

namespace {

using namespace made_test;
using engine::session_detail::check_words;
using engine::session_detail::checked_words;

using Words = std::vector<std::string>;

void check_words_list(const Words& got, const Words& expected, const char* expr, const char* file, int line) {
    if (got == expected) return;
    engine_test::fail(expr, file, line);
    std::cerr << "    got:";
    for (const std::string& w : got) std::cerr << " [" << w << "]";
    std::cerr << "\n    expected:";
    for (const std::string& w : expected) std::cerr << " [" << w << "]";
    std::cerr << '\n';
}
#define CHECK_WORDS(got, expected) check_words_list((got), (expected), #got " == " #expected, __FILE__, __LINE__)

// ---- Choice 1: words ----

void words_split() {
    // The apostrophe and the hyphen separate words; letters above U+007F belong to them.
    CHECK_WORDS(check_words("Marcus's well-kept gate"), (Words{"Marcus", "s", "well", "kept", "gate"}));
    CHECK_WORDS(check_words("Café Noël, 1897."), (Words{"Café", "Noël", "1897"}));
    // The seven punctuation marks above U+007F separate words too.
    CHECK_WORDS(check_words("a\u2013b\u2014c\u2018d\u2019e\u201Cf\u201Dg\u2026h"),
                (Words{"a", "b", "c", "d", "e", "f", "g", "h"}));
    // Any other character above U+007F, such as a no-break space, belongs to a word.
    CHECK_WORDS(check_words("Herr\u00A0Vey"), (Words{"Herr\u00A0Vey"}));
    CHECK_WORDS(check_words(""), Words{});
    CHECK_WORDS(check_words(" .,;!? "), Words{});
}

// ---- Choice 2: what is checked ----

void names_and_numbers() {
    // The first word of the narration, of a line and of a sentence after . ! ? or : is not a name,
    // even with spaces and opening marks or brackets between; a word after ; or , is.
    CHECK_WORDS(checked_words("Marcus waits. Lisbon is far! (Vienna) too? [Rome] yes: Paris\nOslo; Bergen, Hull"),
                (Words{"Bergen", "Hull"}));
    CHECK_WORDS(checked_words("Then \"Ilse\" and \u201CVey\u201D and \u2018Anna\u2019 leave."), Words{});
    // The first word of a quotation: right after U+201C, U+2018 or an odd-numbered ASCII quotation mark.
    CHECK_WORDS(checked_words("He says \"Later\" and \u201CPerhaps\u201D and \u2018Maybe\u2019 to Ilse."),
                (Words{"Ilse"}));
    // The second ASCII quotation mark closes, so a word right after it is checked.
    CHECK_WORDS(checked_words("he said \"go\"Vienna and \"Rome\""), (Words{"Vienna"}));
    // One letter is not a name; a lower-case word is not; digits alone are a number, mixed are not.
    CHECK_WORDS(checked_words("and Q went to x 42 times, 3rd of 9x, and Émile left"), (Words{"42"}));
    // A date is checked through its parts, and each word once, at its first place where it is checked.
    CHECK_WORDS(checked_words("It was 12 March 1897, and March again, and 12 again."),
                (Words{"12", "March", "1897"}));
    CHECK_WORDS(checked_words("Vienna waits. He left for Vienna."), (Words{"Vienna"}));
}

// ---- The check in a session ----

const std::string kAllegiance = "the Prince of Vienna";

// The fixture's game with Marcus's allegiance as test 1 gives it.
Game vienna_game() {
    Game game = made_game();
    for (Entity& e : game.entities) {
        if (e.id == "character.marcus") e.values.at("allegiance") = Value{std::string(kAllegiance)};
    }
    return game;
}

// Turn 1 (Wren): the beat names Sergei; the narration names Wren Castell and the Prince, whom
// players see, Vienna, which only Marcus's allegiance holds, Lisbon, which nothing holds, Sergei,
// whom only the brief names, 7, which Ash's health_max holds, and 4127, which nothing holds; and
// capitalised words that begin the narration, a sentence or a quotation.
const std::string kLine1 = "I hand Marcus the letter and wait.";
const std::string kBeat1 = "Marcus reads the letter. Sergei watches from the door.";
const std::string kNarration1 =
    "Marcus reads the letter while Wren Castell waits. He speaks of the Prince, of Vienna, then of Lisbon, "
    "and of Sergei, who watches from the door; he says \"Later\" and then \u201CPerhaps\u201D, and nothing "
    "more. Tonight is long. He has kept the gate for 4127 nights under 7 lamps, and Vienna is far.";

// Turn 2 (Ash): the player's line names Lisbon and Vienna, so the narration may: a word of a player's
// own line is recorded and seen by a player, even when only a hidden value holds it too.
const std::string kLine2 = "I ask Marcus whether Lisbon is nearer than Vienna.";
const std::string kNarration2 = "Marcus tells Ash that Lisbon is nearer than Vienna, and says no more.";

// Turn 3 (Wren): nothing to flag.
const std::string kLine3 = "I thank him.";
const std::string kNarration3 = "Marcus nods.";

// The section of choice 6 that tells the Storyteller of turn 1's narration, played as turn `turn`.
std::string told_of(int turn) {
    const std::string n = std::to_string(turn);
    return "\n## Told since the last turn\n"
           "- Turn " + n + ": the narration check found words that may reveal a secret: Vienna\n"
           "- Turn " + n + ": the narration check found words recorded nowhere: Lisbon, 4127\n";
}
const std::string kToldSection = told_of(1);

const std::vector<NarrationFlag> kFlags1 = {
    NarrationFlag{"possible_leak", {"Vienna"}},
    NarrationFlag{"unrecorded", {"Lisbon", "4127"}},
};

bool ends_with(const std::string& text, const std::string& end) {
    return text.size() >= end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
}

// Pushes turn 1's replies: the thinker hands over kBeat1, and the narrator writes kNarration1.
void push_turn1(ScriptedBackend& model, ScriptedBackend& narrator) {
    model.push(narrate(kBeat1));
    narrator.push(say(kNarration1));
}

// What on_flag is told, one line each: "<turn> <kind>: <words joined by ' '>".
struct FlagRecorder {
    Lines lines;
    TurnListener listener() {
        TurnListener l;
        l.on_flag = [this](int turn, const std::string& kind, const std::vector<std::string>& words) {
            std::string line = std::to_string(turn) + " " + kind + ":";
            for (const std::string& w : words) line += " " + w;
            lines.push_back(line);
        };
        return l;
    }
};

void flags_in_a_session() {
    const Game game = vienna_game();
    TempDir dir("flags");
    ScriptedBackend model;
    ScriptedBackend narrator;
    Session session(game, roles(model, narrator), Dice::seeded(kSeed), {}, dir / "save");
    FlagRecorder told;

    // Turn 1: Vienna is a possible leak; Lisbon and 4127 are unrecorded; nothing else is flagged.
    push_turn1(model, narrator);
    const TurnResult t1 = session.play_turn(kWren, kLine1, told.listener());
    CHECK_EQ(t1.narration, kNarration1);
    CHECK(contains(t1.brief, "Sergei"));
    CHECK(t1.flags == kFlags1);
    CHECK_LINES(told.lines, (Lines{"1 possible_leak: Vienna", "1 unrecorded: Lisbon 4127"}));
    // Saved against the turn, in order, straight after its narration line.
    const Lines log1 = log_lines(dir / "save");
    CHECK(log1.size() >= 3);
    if (log1.size() >= 3) {
        CHECK(starts_with(log1[log1.size() - 3], R"({"t":"narration","text":"Marcus reads the letter)"));
        CHECK_EQ(log1[log1.size() - 2],
                 std::string(R"({"t":"flag","turn":1,"kind":"possible_leak","words":["Vienna"]})"));
        CHECK_EQ(log1[log1.size() - 1],
                 std::string(R"({"t":"flag","turn":1,"kind":"unrecorded","words":["Lisbon","4127"]})"));
    }
    const LoadedSave saved = load_save(dir / "save");
    std::vector<LogRecord> flags;
    for (const LogRecord& r : saved.records) {
        if (r.type == RecordType::Flag) flags.push_back(r);
    }
    CHECK_EQ(flags.size(), 2u);
    if (flags.size() == 2) {
        CHECK_EQ(flags[0].turn, 1);
        CHECK_EQ(flags[0].flag_kind, std::string("possible_leak"));
        CHECK(flags[0].words == (Words{"Vienna"}));
        CHECK_EQ(flags[1].turn, 1);
        CHECK_EQ(flags[1].flag_kind, std::string("unrecorded"));
        CHECK(flags[1].words == (Words{"Lisbon", "4127"}));
    }

    // Turn 2: the fresh part ends with what turn 1 flagged, after everything else; Lisbon, from
    // the player's own line, is not flagged, so the turn has none.
    push_narration(model, narrator, kNarration2);
    const TurnResult t2 = session.play_turn(kAsh, kLine2, told.listener());
    CHECK_EQ(model.requests().size(), 2u);
    const std::string fresh2 = model.requests().size() == 2 ? fresh_of(model.requests()[1]) : std::string();
    CHECK(ends_with(fresh2, kToldSection));
    CHECK(t2.flags.empty());
    CHECK_EQ(told.lines.size(), 2u);

    // Turn 3: nothing has been flagged since turn 2's narration, so the section is gone.
    push_narration(model, narrator, kNarration3);
    const TurnResult t3 = session.play_turn(kWren, kLine3, told.listener());
    CHECK_EQ(model.requests().size(), 3u);
    const std::string fresh3 = model.requests().size() == 3 ? fresh_of(model.requests()[2]) : std::string();
    CHECK(!contains(fresh3, "## Told since the last turn"));
    CHECK(t3.flags.empty());
    for (const std::string& line : log_lines(dir / "save")) {
        CHECK(!contains(line, R"("t":"flag","turn":2)") && !contains(line, R"("t":"flag","turn":3)"));
    }
}

// Pushes turn 2's replies: the thinker makes person.ilse, so that turn 3's fresh part grows by her
// index line, and hands over the narration as its beat.
void push_turn2(ScriptedBackend& model, ScriptedBackend& narrator) {
    model.push(ask({call("make", "engine.create", create_args("person", "ilse", kIlseValues))}));
    push_narration(model, narrator, kNarration2);
}

// The first thinker request of one turn: its fresh part and the turn's estimate.
struct Sent {
    std::string fresh;
    std::int64_t estimate = 0;
};

// A resumed session finds turn 1's flags in its save, and sends turn 2 the same fresh part, and the
// same estimate, as a session that never stopped; resumed again after turn 2, whose own fresh part
// told of them and whose narration was flagged for nothing, it tells turn 3 nothing, and turn 3's
// estimate grows from turn 2's fresh part as it was sent, the section included.
void resumed_session_tells_the_same() {
    const Game game = vienna_game();
    TempDir dir("resume");

    std::vector<Sent> straight;
    {
        ScriptedBackend model;
        ScriptedBackend narrator;
        Session session(game, roles(model, narrator), Dice::seeded(kSeed), {}, dir / "straight");
        push_turn1(model, narrator);
        straight.push_back(Sent{"", session.play_turn(kWren, kLine1).context_estimate});
        push_turn2(model, narrator);
        straight.push_back(Sent{"", session.play_turn(kAsh, kLine2).context_estimate});
        push_narration(model, narrator, kNarration3);
        straight.push_back(Sent{"", session.play_turn(kWren, kLine3).context_estimate});
        CHECK_EQ(model.requests().size(), 4u);  // turn 2 calls the thinker twice
        if (model.requests().size() == 4) {
            straight[0].fresh = fresh_of(model.requests()[0]);
            straight[1].fresh = fresh_of(model.requests()[1]);
            straight[2].fresh = fresh_of(model.requests()[3]);
        }
    }
    CHECK(!contains(straight[0].fresh, "## Told since the last turn"));
    CHECK(ends_with(straight[1].fresh, kToldSection));
    CHECK(!contains(straight[2].fresh, "## Told since the last turn"));
    CHECK(contains(straight[2].fresh, "- person.ilse"));

    {
        ScriptedBackend model;
        ScriptedBackend narrator;
        Session session(game, roles(model, narrator), Dice::seeded(kSeed), {}, dir / "stopped");
        push_turn1(model, narrator);
        CHECK(session.play_turn(kWren, kLine1).flags == kFlags1);
    }
    {
        ScriptedBackend model;
        ScriptedBackend narrator;
        Session resumed = Session::resume(game, roles(model, narrator), dir / "stopped");
        push_turn2(model, narrator);
        const TurnResult t2 = resumed.play_turn(kAsh, kLine2);
        CHECK_EQ(model.requests().size(), 2u);
        if (!model.requests().empty()) CHECK_EQ(fresh_of(model.requests()[0]), straight[1].fresh);
        CHECK_EQ(t2.context_estimate, straight[1].estimate);
        CHECK(t2.flags.empty());
    }
    {
        ScriptedBackend model;
        ScriptedBackend narrator;
        Session again = Session::resume(game, roles(model, narrator), dir / "stopped");
        push_narration(model, narrator, kNarration3);
        const TurnResult t3 = again.play_turn(kWren, kLine3);
        CHECK_EQ(model.requests().size(), 1u);
        if (model.requests().size() == 1) CHECK_EQ(fresh_of(model.requests()[0]), straight[2].fresh);
        CHECK_EQ(t3.context_estimate, straight[2].estimate);
    }
    CHECK_EQ(read_bytes(dir / "stopped" / "log.jsonl"), read_bytes(dir / "straight" / "log.jsonl"));
}

// A turn with no narration (the narrator wrote nothing) and a turn with no brief (the thinker handed
// none over, even when asked again) are not checked, so they flag nothing and clear what was told.
void unchecked_turns() {
    const Game game = vienna_game();
    ScriptedBackend model;
    ScriptedBackend narrator;
    Session session(game, roles(model, narrator), Dice::seeded(kSeed));
    FlagRecorder told;

    model.push(narrate("Vienna, Lisbon and 4127."));
    narrator.push(say(""));
    const TurnResult empty = session.play_turn(kWren, kLine1, told.listener());
    CHECK(empty.narration.empty());
    CHECK(empty.flags.empty());

    model.push(say("Lisbon."));
    model.push(say("Vienna."));
    const TurnResult no_brief = session.play_turn(kWren, kLine1, told.listener());
    CHECK(no_brief.brief.empty());
    CHECK(no_brief.flags.empty());
    CHECK(told.lines.empty());

    // A flagged turn, then a turn with no brief: that turn is told of the flags, and the next is not.
    push_turn1(model, narrator);
    CHECK(session.play_turn(kWren, kLine1, told.listener()).flags == kFlags1);
    model.push(say("Nothing."));
    model.push(say("Still nothing."));
    session.play_turn(kWren, kLine3, told.listener());
    push_narration(model, narrator, kNarration3);
    session.play_turn(kWren, kLine3, told.listener());
    const std::vector<Request>& requests = model.requests();
    CHECK(requests.size() >= 4);
    if (requests.size() >= 4) {
        CHECK(ends_with(fresh_of(requests[requests.size() - 3]), told_of(3)));
        CHECK(!contains(fresh_of(requests.back()), "## Told since the last turn"));
    }
}

}  // namespace

int main() {
    run("words_split", words_split);
    run("names_and_numbers", names_and_numbers);
    run("flags_in_a_session", flags_in_a_session);
    run("resumed_session_tells_the_same", resumed_session_tells_the_same);
    run("unchecked_turns", unchecked_turns);
    return test_result();
}
