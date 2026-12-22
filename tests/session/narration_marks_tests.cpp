// The narration check reads past marks and counts earlier narration (BRIEF-S7-07, test 2; D-111). The
// words it checks are asked for on their own first: a word that begins a sentence or a quotation is
// not a name, whatever marks some models put around it, and any other still is. Then in a session, over
// tests/session/fixtures/made (a copy of tests/game/fixtures/made) with Marcus's allegiance, which only
// the Storyteller sees, reading "the Prince of Vienna", and over tests/game/fixtures/sessions (read
// where it is): a word that a turn still standing has used is flagged in no later turn; a secret name
// that none has used is a possible leak, with marks around it or without; and a narration that a
// rewrite replaced does not count. Each session is played straight through and again continued from its
// save before every turn, and gives the same flags.
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "session_detail.hpp"
#include "sessions.hpp"

namespace {

using namespace sessions_test;
using engine::session_detail::check_narration;
using engine::session_detail::check_words;
using engine::session_detail::checked_words;

using Words = std::vector<std::string>;
using Flags = std::vector<NarrationFlag>;

std::string shown(const Words& words) {
    std::string out;
    for (const std::string& w : words) out += "[" + w + "]";
    return out;
}

std::string shown(const Flags& flags) {
    std::string out;
    for (const NarrationFlag& f : flags) out += f.kind + shown(f.words) + " ";
    return out;
}

#define CHECK_SHOWN(got, expected) CHECK_EQ(shown(got), shown(expected))

const std::vector<std::string> kMarks = {"*", "_", "`", "~", "#", ">", "-"};

// ---- The words that are checked ----

void first_words() {
    // The first word of a line, as without the mark. In "# The Gate" that is The; Gate is checked
    // either way.
    for (const std::string before : {"", "He waits\n", "He waits. ", "He waits: "}) {
        for (const char* marked : {"**Marcus** nods", "*Marcus* nods", "> Marcus nods", "- Marcus nods",
                                   "# Marcus nods", "***Marcus*** nods", "> - **Marcus** nods"}) {
            CHECK_SHOWN(checked_words(before + marked), Words{});
        }
        CHECK_SHOWN(checked_words(before + "# The Gate"), checked_words(before + "The Gate"));
        CHECK_SHOWN(checked_words(before + "# The Gate"), Words{"Gate"});
    }
    // Each mark alone, and one that closes the sentence before.
    for (const std::string& mark : kMarks) {
        CHECK_SHOWN(checked_words(mark + "Marcus" + mark + " nods"), Words{});
        CHECK_SHOWN(checked_words(mark + "He waits." + mark + " Marcus nods"), Words{});
    }
    // Marks beside the quotation marks and brackets a sentence may open with.
    CHECK_SHOWN(checked_words("**\"Marcus\"** nods. (*Marcus* nods.) _\u201CMarcus\u201D_ nods."), Words{});
}

void first_words_of_quotations() {
    CHECK_SHOWN(checked_words("\"**Wait**, he says\""), Words{});
    CHECK_SHOWN(checked_words("he says \"**Wait**\" and \u201C*Later*\u201D and \u2018_Maybe_\u2019 again"), Words{});
    // An ASCII quotation mark is counted over the whole text, marks between it and the word or not: the
    // second closes, so a word after it is checked, and the third opens.
    CHECK_SHOWN(checked_words("he says \"go\"**Vienna** and \"_Rome_\""), Words{"Vienna"});
    for (const std::string& mark : kMarks) {
        CHECK_SHOWN(checked_words("he says \"" + mark + "Wait" + mark + "\" again"), Words{});
    }
    // Only marks are passed over: a space between the quotation mark and the word is not.
    CHECK_SHOWN(checked_words("he says \" *Wait*\" again"), Words{"Wait"});
}

void words_inside_a_sentence() {
    CHECK_SHOWN(checked_words("He sees **Marcus** nod"), Words{"Marcus"});
    for (const std::string& mark : kMarks) {
        CHECK_SHOWN(checked_words("He sees " + mark + "Marcus" + mark + " nod"), Words{"Marcus"});
        // A mark that joins two words, and one that stands alone between them, begin no sentence.
        CHECK_SHOWN(checked_words("a well" + mark + "Known face " + mark + " Marcus"), (Words{"Known", "Marcus"}));
        // Marks separate words, as they always have.
        CHECK_SHOWN(check_words(mark + "Marcus" + mark + "Vey" + mark), (Words{"Marcus", "Vey"}));
    }
    // A number is checked wherever it stands.
    CHECK_SHOWN(checked_words("**1897** and - 12"), (Words{"1897", "12"}));

    // Where Marcus is nowhere, he is flagged, in marks or not; seen in an earlier narration, he is not.
    const Game empty{};
    const Store nothing(empty.schema);
    const Flags unrecorded = {NarrationFlag{"unrecorded", {"Marcus"}}};
    for (const char* narration : {"He sees **Marcus** nod", "He sees Marcus nod"}) {
        CHECK_SHOWN(check_narration(empty, nothing, narration, "Beat:\nA man nods.\n", {}, {}), unrecorded);
        CHECK_SHOWN(check_narration(empty, nothing, narration, "Beat:\nA man nods.\n", {}, {"No one is here."}),
                    unrecorded);
        CHECK_SHOWN(check_narration(empty, nothing, narration, "", {}, {"No one is here.", "**Marcus** nods."}),
                    Flags{});
    }
}

// ---- The check in a session ----

// The fixture's game with Marcus's allegiance reading "the Prince of Vienna".
Game vienna_game() {
    Game game = made_game();
    for (Entity& e : game.entities) {
        if (e.id == "character.marcus") e.values.at("allegiance") = Value{std::string("the Prince of Vienna")};
    }
    return game;
}

const Flags kNone;
const Flags kViennaLeaks = {NarrationFlag{"possible_leak", {"Vienna"}}};
const Flags kLisbonUnrecorded = {NarrationFlag{"unrecorded", {"Lisbon"}}};

// A saved session that is played straight through, or stopped and continued from its save before
// every turn. No brief names what its narration does, so only the store, the players' lines and
// earlier narration decide what is flagged.
class Play {
public:
    Play(const Game& game, const std::string& name, bool stopped)
        : game_(game), dir_(name + (stopped ? "_stopped" : "_straight")), stopped_(stopped) {
        session_.emplace(game_, model_.roles(), Dice::seeded(kSeed), SessionOptions{}, dir_.path());
    }

    Flags turn(const std::string& narration) {
        Session& s = ready(narration);
        return s.play_turn(kWren, "I wait.").flags;
    }
    Flags open(const std::string& narration) { return ready(narration).open().flags; }

    // The closing, with a record made, so that the next opening empties the summary and the window.
    Flags close(const std::string& narration) {
        Session& s = continued();
        model_.push(ask({call("r", "engine.create", record_args("night_one", "The first night"))}));
        queue(narration);
        return s.close().flags;
    }

    // Wren corrects turn `number`, the latest, which is played again as `narration`.
    Flags rewrite(int number, const std::string& narration) {
        const CorrectionResult c = ready(narration).correct(kWren, number, "Not so.");
        CHECK(c.finished);
        CHECK_EQ(c.turn.narration, narration);
        return c.turn.flags;
    }

    // Wren corrects turn `number`, the latest, and the replay hands over no brief, so the turn stands.
    void failed_rewrite(int number) {
        Session& s = continued();
        model_.push(say("Nothing."));
        model_.push(say("Still nothing."));
        const CorrectionResult c = s.correct(kWren, number, "Not so.");
        CHECK(c.rewrite && !c.finished);
    }

    // Ends this run of the save and continues it, as a table's next evening does.
    void next_run() {
        session_.reset();
        session_.emplace(Session::resume(game_, model_.roles(), dir_.path()));
    }

    std::string log() const { return read_bytes(dir_ / "log.jsonl"); }

private:
    Session& continued() {
        if (stopped_) next_run();
        return *session_;
    }
    void queue(const std::string& narration) {
        model_.push(narrate("The night goes on."));
        model_.narrator.push(say(narration));
    }
    Session& ready(const std::string& narration) {
        Session& s = continued();
        queue(narration);
        return s;
    }

    const Game& game_;
    TempDir dir_;  // before the session, so that its log is closed before the directory goes
    bool stopped_;
    Scripted model_;
    std::optional<Session> session_;
};

// Plays `script` straight through and with a stop before every turn: the same flags, and the same log.
void both_ways(const Game& game, const std::string& name, const std::function<void(Play&)>& script) {
    Play straight(game, name, false);
    script(straight);
    Play stopped(game, name, true);
    script(stopped);
    CHECK_EQ(stopped.log(), straight.log());
}

void flagged_once() {
    const Game game = vienna_game();
    // Unrecorded in turn 1, and seen from then on, with marks or without, however many turns later.
    both_ways(game, "unrecorded", [](Play& p) {
        CHECK_SHOWN(p.turn("They speak of **Lisbon** all night."), kLisbonUnrecorded);
        CHECK_SHOWN(p.turn("They speak of Lisbon again."), kNone);
        CHECK_SHOWN(p.turn("They speak of the sea."), kNone);
        CHECK_SHOWN(p.turn("They speak of *Lisbon* once more, and of Oslo."),
                    (Flags{NarrationFlag{"unrecorded", {"Oslo"}}}));
    });
    // A secret that has slipped is known: it is a possible leak in the turn that let it slip alone.
    both_ways(game, "slipped", [](Play& p) {
        CHECK_SHOWN(p.turn("They speak of Vienna."), kViennaLeaks);
        CHECK_SHOWN(p.turn("They speak of Vienna again."), kNone);
    });
}

void secrets_still_leak() {
    const Game game = vienna_game();
    both_ways(game, "secret", [](Play& p) {
        CHECK_SHOWN(p.turn("They speak of Lisbon."), kLisbonUnrecorded);
        CHECK_SHOWN(p.turn("They speak of Vienna."), kViennaLeaks);
    });
    both_ways(game, "secret_marked", [](Play& p) {
        CHECK_SHOWN(p.turn("They speak of Lisbon."), kLisbonUnrecorded);
        CHECK_SHOWN(p.turn("They speak of **Vienna**."), kViennaLeaks);
    });
}

void rewritten_narration() {
    const Game game = vienna_game();
    // The narration a rewrite replaced does not count, for the replay itself or for a later turn; the
    // replay's does.
    both_ways(game, "rewritten", [](Play& p) {
        CHECK_SHOWN(p.turn("They speak of Vienna and of Lisbon."),
                    (Flags{kViennaLeaks[0], kLisbonUnrecorded[0]}));
        CHECK_SHOWN(p.rewrite(1, "They speak of Lisbon."), kLisbonUnrecorded);
        CHECK_SHOWN(p.turn("They speak of Vienna and of Lisbon."), kViennaLeaks);
        CHECK_SHOWN(p.turn("They speak of Vienna and of Lisbon."), kNone);
    });
    // A turn whose rewrite could not finish stands, and so does its narration.
    both_ways(game, "not_rewritten", [](Play& p) {
        CHECK_SHOWN(p.turn("They speak of Vienna."), kViennaLeaks);
        p.failed_rewrite(1);
        CHECK_SHOWN(p.turn("They speak of Vienna."), kNone);
    });
}

// The narration of an opening counts, and so does that of an earlier session, which the window no
// longer holds once the next one opens.
void earlier_sessions() {
    const Game game = sessions_game();
    both_ways(game, "sessions", [](Play& p) {
        CHECK_SHOWN(p.open("They wake and speak of Lisbon."), kLisbonUnrecorded);
        CHECK_SHOWN(p.turn("They speak of Lisbon and of Oslo."), (Flags{NarrationFlag{"unrecorded", {"Oslo"}}}));
        CHECK_SHOWN(p.close("They part, still speaking of Lisbon and of Bergen."),
                    (Flags{NarrationFlag{"unrecorded", {"Bergen"}}}));
        p.next_run();
        CHECK_SHOWN(p.open("They wake and speak of Oslo."), kNone);
        CHECK_SHOWN(p.turn("They speak of Lisbon, of Oslo, of Bergen and of Hull."),
                    (Flags{NarrationFlag{"unrecorded", {"Hull"}}}));
    });
}

}  // namespace

int main() {
    run("first_words", first_words);
    run("first_words_of_quotations", first_words_of_quotations);
    run("words_inside_a_sentence", words_inside_a_sentence);
    run("flagged_once", flagged_once);
    run("secrets_still_leak", secrets_still_leak);
    run("rewritten_narration", rewritten_narration);
    run("earlier_sessions", earlier_sessions);
    return test_result();
}
