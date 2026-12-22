// The thinker and the narrator (BRIEF-S6-10, test 1), on the coterie (examples/v5_coterie) with
// three scripted backends, one for each role. The character schema is changed in memory to name a
// pronoun and a voice, which the coterie's does not: Marcus has both, Wren a pronoun alone and Ash
// neither. One turn: the thinker calls action.sense and engine.whisper and then engine.narrate with
// all four fields, and the narrator replies. The narration is the narrator's text, streamed alone as
// reply 3; the narrator's request is the narrator's instructions with the coterie's style, the
// brief alone and no tools; the save holds the brief with the thinker's text, and the narrator's
// usage; no thinker text or whisper reaches the narrator or the narration; and a resumed session
// has the same total and makes the same next requests as one that never stopped.
//
// Run with --print to print the narrator's request of the first turn.
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <json.hpp>

#include "made.hpp"
#include "support.hpp"
#include "engine/dice.hpp"
#include "engine/game.hpp"
#include "engine/model.hpp"
#include "engine/scripted_backend.hpp"
#include "engine/session.hpp"

using namespace made_test;

namespace {

using json = nlohmann::json;

bool g_print = false;  // --print

const std::string kLine = "I let my senses open and watch Marcus.";
const std::string kSenseArgs =
    R"({"character":"character.ash","pool":["attribute.wits","skill.awareness"],"difficulty":2})";
const std::string kWhisper = "Under his calm, Marcus is afraid, and not of you.";
const std::string kThinkerFirst = "Ash uses Heightened Senses on Marcus; what he perceives goes to him alone.";
const std::string kThinkerSecond = "The brief keeps the fear out.";
const std::string kNarration = "Rain ticks on the lamp. Marcus keeps his hands folded and his eyes on the door.";

const std::string kBeat = "Ash watches Marcus from the shadows. Marcus does not move.";
const std::string kSpoken = "Marcus says: \"Your friend may come out too.\" (He means Ash; \"come out too\" word for word.)";
const std::string kSubtext = "Marcus knows he is being watched.";
const std::string kNever = "Say what Ash perceives.";

// The narrator's instructions of choice 9, with the line that asks for plain text (BRIEF-S7-07), then
// the coterie's style (BRIEF-S6-10, choice 15).
const std::string kNarratorSystem =
    "You are the narrator of a tabletop role-playing game. Write what the players read for this turn from the brief "
    "below, and from nothing else.\n"
    "\n"
    "- Put every spoken line in double quotes, and keep each key phrase the brief gives word for word.\n"
    "- Take an interpretation, of a look, a pause or a tone, only from Subtext.\n"
    "- Add nothing the brief does not give: no person, place, name, number or date, and no loyalty, debt, past, "
    "knowledge or want.\n"
    "- Never make a player's character speak, act, think or feel: end where their choice begins.\n"
    "- Write no rules brackets, no asides, no dice and no status block.\n"
    "- Write plain text: no asterisks, underscores or other marks for bold or italic type, and no headings or "
    "lists.\n"
    "- Do nothing that Never forbids.\n"
    "\n"
    "## The table's style\n"
    "Narrate in the present tense, in a few short paragraphs, calling each character by name, and end each reply "
    "with the scene open for both.\n";

// The check's result, as action.sense returns it for these dice (seeded with kSeed), keys in byte
// order (design section 10). Only Ash's player sees it, so the thinker is given it and the brief is
// not (BRIEF-S7-07, choice 1).
const std::string kSenseResult =
    R"({"bestial":false,"critical":false,"difficulty":2,"hunger":[8],"messy":false,"normal":[5,7,6,10,7],"passed":true,)"
    R"("successes":5,"total_failure":false})";

// The brief of choice 8 for the turn.
const std::string kBrief =
    "Scene: scene.elysium_gate\n"
    "Present:\n"
    "- character.marcus (he; low and unhurried)\n"
    "- character.wren (she)\n"
    "- character.ash\n"
    "Player: character.ash: " +
    kLine +
    "\n"
    "Results: none\n"
    "\n"
    "Beat:\n" +
    kBeat +
    "\n"
    "\n"
    "Spoken:\n"
    "- " +
    kSpoken +
    "\n"
    "\n"
    "Subtext:\n" +
    kSubtext +
    "\n"
    "\n"
    "Never:\n"
    "- " +
    kNever + "\n";

// The coterie, its character schema naming a pronoun and a voice, empty but for Marcus's two and
// Wren's pronoun.
Game coterie() {
    Game game = example_game("v5_coterie");
    KindSchema& character = game.schema.kinds.at("character");
    for (const char* name : {"pronoun", "voice"}) {
        ValueDecl decl;
        decl.name = name;
        decl.kind = ValueKind::Text;
        decl.default_value = Value{std::string()};
        character.values[name] = decl;
    }
    character.pronoun = "pronoun";
    character.voice = "voice";
    for (Entity& e : game.entities) {
        if (e.kind != "character") continue;
        e.values["pronoun"] = Value{std::string()};
        e.values["voice"] = Value{std::string()};
        if (e.id == "character.marcus") {
            e.values["pronoun"] = Value{std::string("he")};
            e.values["voice"] = Value{std::string("low and unhurried")};
        } else if (e.id == kWren) {
            e.values["pronoun"] = Value{std::string("she")};
        }
    }
    return game;
}

// A scripted backend for each role.
struct Three {
    ScriptedBackend thinker;
    ScriptedBackend narrator;
    ScriptedBackend summary;
    ModelRoles roles() { return ModelRoles{&thinker, &narrator, &summary}; }
};

Response counted(Response r, int input, int output) {
    r.input_tokens = input;
    r.output_tokens = output;
    return r;
}

// The first turn: Ash's, with figures on every reply.
void push_first_turn(Three& b) {
    b.thinker.push(counted(ask({call("c1", "action.sense", kSenseArgs),
                                call("c2", "engine.whisper",
                                     R"({"player":"character.ash","text":)" + json_text(kWhisper) + "}")},
                               kThinkerFirst),
                           1200, 80));
    const json args = {{"beat", kBeat}, {"spoken", {kSpoken}}, {"subtext", kSubtext}, {"never", {kNever}}};
    b.thinker.push(counted(ask({call("c3", "engine.narrate", args.dump())}, kThinkerSecond), 1500, 120));
    b.narrator.push(counted(say(kNarration), 900, 150));
}

// The second turn: Wren's, with a brief alone.
void push_second_turn(Three& b) {
    b.thinker.push(counted(narrate("Marcus waits for Wren's answer."), 1700, 60));
    b.narrator.push(counted(say("Marcus waits."), 400, 30));
}

// Writes down the narration's pieces and the whispers a listener is told of.
struct Heard {
    Lines lines;
    TurnListener listener() {
        TurnListener l;
        l.on_text = [this](int reply, std::string_view piece) {
            lines.push_back("text " + std::to_string(reply) + " " + std::string(piece));
        };
        l.on_discard = [this](int reply) { lines.push_back("discard " + std::to_string(reply)); };
        l.on_whisper = [this](const std::string& player, const std::string& text) {
            lines.push_back("whisper " + player + " " + text);
        };
        return l;
    }
};

void one_turn() {
    TempDir tmp("thinker_narrator_one_turn");
    const fs::path dir = tmp / "save";
    const Game game = coterie();
    Three b;
    push_first_turn(b);
    Heard heard;
    TurnResult turn;
    {
        Session session(game, b.roles(), Dice::seeded(kSeed), {}, dir);
        turn = session.play_turn(kAsh, kLine, heard.listener());
    }

    // The narration is the narrator's text, streamed alone as reply 3, after the thinker's two calls.
    CHECK_EQ(turn.narration, kNarration);
    CHECK_EQ(turn.model_calls, 2);
    CHECK(turn.notices.empty());
    CHECK_EQ(turn.applied_calls, 2);
    CHECK_EQ(turn.call_results.size(), std::size_t{2});
    if (!turn.call_results.empty()) CHECK_STARTS(turn.call_results[0], R"({"ok":true,"result":)" + kSenseResult);
    std::string streamed;
    for (const std::string& line : heard.lines) {
        if (starts_with(line, "text ")) {
            CHECK_STARTS(line, "text 3 ");
            streamed += line.substr(7);
        }
        CHECK(!starts_with(line, "discard "));
    }
    CHECK_EQ(streamed, kNarration);
    CHECK_LINES(Lines{heard.lines.front()}, (Lines{"whisper character.ash " + kWhisper}));

    // The brief, as the engine wrote it, and the thinker's text.
    CHECK_EQ(turn.brief, kBrief);
    CHECK_EQ(turn.thinker_text, kThinkerFirst + "\n\n" + kThinkerSecond);

    // The narrator's one request: its instructions and the coterie's style, the brief alone, no tools.
    CHECK_EQ(b.narrator.requests().size(), std::size_t{1});
    if (!b.narrator.requests().empty()) {
        const Request& r = b.narrator.requests()[0];
        CHECK_EQ(r.system, kNarratorSystem);
        CHECK_EQ(r.messages.size(), std::size_t{1});
        if (!r.messages.empty()) {
            CHECK(r.messages[0].role == Role::User);
            CHECK_EQ(r.messages[0].blocks.size(), std::size_t{1});
            CHECK_EQ(only_text(r.messages[0]), kBrief);
        }
        CHECK(r.tools.empty());
        CHECK_EQ(r.max_tokens, 16000);
        if (g_print) std::cout << render(r);
        // Nothing of the thinker's own text, nothing whispered, and nothing of a result that only one
        // player may see reaches the narrator.
        const std::string sent = render(r);
        for (const std::string& hidden :
             {kThinkerFirst, kThinkerSecond, kWhisper, kSenseResult, std::string("action.sense")}) {
            CHECK(!contains(sent, hidden));
            CHECK(!contains(turn.narration, hidden));
        }
    }
    CHECK_EQ(b.thinker.requests().size(), std::size_t{2});
    CHECK(b.summary.requests().empty());
    CHECK_EQ(b.thinker.remaining(), std::size_t{0});
    CHECK_EQ(b.narrator.remaining(), std::size_t{0});

    // The save: the thinker's usage lines and records, then the brief with the thinker's text, the
    // narrator's usage, and the narration.
    const Lines lines = log_lines(dir);
    CHECK_EQ(lines.size(), std::size_t{9});
    if (lines.size() != 9) return;
    CHECK_EQ(lines[0], player_line(1, kAsh, kLine));
    CHECK_EQ(lines[1], std::string(R"({"t":"usage","call":"turn","input":1200,"output":80})"));
    CHECK_EQ(lines[2], std::string(R"({"t":"roll","count":5,"sides":10,"tag":"normal","dice":[5,7,6,10,7]})"));
    CHECK_EQ(lines[3], std::string(R"({"t":"roll","count":1,"sides":10,"tag":"hunger","dice":[8]})"));
    CHECK_EQ(lines[4], std::string(R"({"t":"whisper","player":"character.ash","text":)") + json_text(kWhisper) + "}");
    CHECK_EQ(lines[5], std::string(R"({"t":"usage","call":"turn","input":1500,"output":120})"));
    CHECK_STARTS(lines[6], R"({"t":"brief","text":"Scene: scene.elysium_gate\nPresent:\n)");
    const json brief = json::parse(lines[6], nullptr, false);
    CHECK(brief.is_object() && brief.size() == 3);
    if (brief.is_object()) {
        CHECK_EQ(brief.value("text", ""), kBrief);
        CHECK_EQ(brief.value("thinker", ""), kThinkerFirst + "\n\n" + kThinkerSecond);
    }
    CHECK_EQ(lines[7], std::string(R"({"t":"usage","call":"narrator","input":900,"output":150})"));
    CHECK_EQ(lines[8], narration_line(kNarration));
}

// Ended after the first turn and resumed: the same total, and the same requests of the second turn,
// the thinker's and the narrator's, as a session that never stopped.
void resumed() {
    TempDir tmp("thinker_narrator_resumed");
    const Game game = coterie();

    Three whole;
    Session never_stopped(game, whole.roles(), Dice::seeded(kSeed), {}, tmp / "whole");
    push_first_turn(whole);
    never_stopped.play_turn(kAsh, kLine);
    const std::int64_t after_first = never_stopped.tokens_used();
    CHECK_EQ(after_first, 1200 + 80 + 1500 + 120 + 900 + 150);
    push_second_turn(whole);
    const TurnResult whole_second = never_stopped.play_turn(kWren, "I answer him.");

    {
        Three first;
        Session ended(game, first.roles(), Dice::seeded(kSeed), {}, tmp / "split");
        push_first_turn(first);
        ended.play_turn(kAsh, kLine);
    }
    Three second;
    Session resumed = Session::resume(game, second.roles(), tmp / "split");
    CHECK_EQ(resumed.tokens_used(), after_first);
    push_second_turn(second);
    const TurnResult split_second = resumed.play_turn(kWren, "I answer him.");

    CHECK_EQ(split_second.context_estimate, whole_second.context_estimate);
    CHECK_EQ(split_second.brief, whole_second.brief);
    CHECK_EQ(split_second.narration, whole_second.narration);
    CHECK_EQ(resumed.tokens_used(), never_stopped.tokens_used());
    CHECK_EQ(second.thinker.requests().size(), std::size_t{1});
    CHECK_EQ(second.narrator.requests().size(), std::size_t{1});
    if (second.thinker.requests().size() == 1 && whole.thinker.requests().size() == 3) {
        CHECK_EQ(render(second.thinker.requests()[0]), render(whole.thinker.requests()[2]));
    }
    if (second.narrator.requests().size() == 1 && whole.narrator.requests().size() == 2) {
        CHECK_EQ(render(second.narrator.requests()[0]), render(whole.narrator.requests()[1]));
    }
    CHECK_EQ(read_bytes(tmp / "split" / "log.jsonl"), read_bytes(tmp / "whole" / "log.jsonl"));
}

}  // namespace

int main(int argc, char** argv) {
    g_print = argc > 1 && std::string(argv[1]) == "--print";
    run("one_turn", one_turn);
    run("resumed", resumed);
    return test_result();
}
