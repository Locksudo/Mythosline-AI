// Group play in the session (BRIEF-S4-04): every turn names its player, the context marks each value
// some player may not see and begins each line with its player's ID, the Storyteller whispers to one
// player through engine.whisper, and a continued session reads players and whispers back from its
// save. The coterie fixture has two player characters; gate has one. Since stage six (BRIEF-S6-10)
// each turn ends with the thinker's call to engine.narrate and the narrator's reply.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "support.hpp"
#include "engine/dice.hpp"
#include "engine/game.hpp"
#include "engine/model.hpp"
#include "engine/save.hpp"
#include "engine/session.hpp"
#include "engine/store.hpp"
#include "engine/value.hpp"

using namespace session_test;

namespace {

using Lines = std::vector<std::string>;

constexpr std::uint64_t kSeed = 2026;
const std::string kWren = "character.wren";
const std::string kAsh = "character.ash";
const std::string kGuard = "character.guard";  // the gate fixture's one player character

const std::string kHowToAct =
    "You run the game, and a narrator writes what the players read. Anything the rules decide, ask the engine for "
    "with a tool call; never invent dice or results. If a tool call is rejected, read the reason and try again or "
    "work around it. No player reads your own text. When the turn's other calls are done, call engine.narrate once, "
    "with the brief: the narrator sees the brief and nothing else, so give it everything the narration needs and "
    "nothing a player must not learn. The engine adds to the brief the result of each action that every player may "
    "see, and of no other: for a hidden one, write only what the players' characters would notice. Never write into "
    "the brief words, choices or feelings for a player's character beyond what their own player's line gives, nor a "
    "secret that the players' characters do not know. Write no rules brackets, asides or status block. Each turn begins with the "
    "cards of the current scene, of everyone and everything it names, and of "
    "every player character, written by the engine from the game's state, so they are exact: where the story so far "
    "disagrees with a card, the card is right. Everything else is one line of the index, or of the entities made "
    "since the session began: call engine.look with an entity's ID, or with words, to read its card. A look-up that "
    "finds nothing means only that nothing was found under those words, not that the thing does not exist. When a "
    "player corrects a turn, the engine tells you at the start of the next turn: put it right in the story and with "
    "ordinary calls; the dice already rolled stand.\n";

const std::string kSecretsLine =
    "A value marked \"(seen by ...)\" is a secret from every player the mark does not name: never reveal it in "
    "narration to a player who may not see it.\n";

// The coterie's index (BRIEF-S6-06): no schema names an index value, so each line is an ID alone.
const std::string kCoterieIndex =
    "\n"
    "## The index\n"
    "- character.ash\n"
    "- character.marcus\n"
    "- character.wren\n"
    "- fact.prince\n"
    "- scene.alley\n";

// The coterie's system text: the players section names both players, says how to keep a secret
// and how to whisper; then the index. No value is in it (BRIEF-S6-06).
const std::string kGroupSystem =
    "You are the Storyteller of a Vampire: The Masquerade chronicle.\n"
    "\n"
    "## How to act\n" +
    kHowToAct +
    "\n"
    "## The players\n"
    "2 players play, one character each: character.wren and character.ash. Each player's line begins with the ID "
    "of the character who speaks it, such as \"character.wren: I wait.\" Everything you narrate is heard by every "
    "player.\n" +
    kSecretsLine + "To tell one player something privately, call engine.whisper: only that player hears it.\n" +
    kCoterieIndex;

// The coterie with Wren its only player character: a value is still seen by the Storyteller only,
// so the secrets line stays, and there is no whisper line.
const std::string kSoloSystem =
    "You are the Storyteller of a Vampire: The Masquerade chronicle.\n"
    "\n"
    "## How to act\n" +
    kHowToAct +
    "\n"
    "## The players\n"
    "One player plays character.wren.\n" +
    kSecretsLine + kCoterieIndex;

// The coterie's scene's card (BRIEF-S6-06, choice 1): its rumour under "Storyteller only".
const std::string kSceneCard =
    "### scene.alley\n"
    "title = \"The Alley\"\n"
    "Storyteller only:\n"
    "rumour = \"A hunter has been seen nearby.\"\n";

// A player character's card in the coterie: its clan marked as its own player's, its attitude under
// "Storyteller only".
std::string pc_card(const std::string& id, const std::string& name, int hunger, const std::string& clan,
                    int attitude = 0) {
    return "### " + id + "\nname = \"" + name + "\"\nhunger = " + std::to_string(hunger) + "\nclan = \"" + clan +
           "\" (seen by " + id + "'s player only)\nStoryteller only:\nattitude = " + std::to_string(attitude) + "\n";
}

// The start of the coterie's fresh part: the scene, and who is present: the scene, then Wren and
// Ash, who are the player characters (the alley names no one).
std::string present_start(int wren_hunger, int ash_hunger) {
    return "## Current scene: scene.alley\n\n## Present\n" + kSceneCard + "\n" +
           pc_card("character.wren", "Wren", wren_hunger, "Nosferatu") + "\n" +
           pc_card("character.ash", "Ash", ash_hunger, "Toreador") + "\n" + "## Made since the session began\n(Nothing yet.)\n";
}

const std::string kNothingYet = "(Nothing yet: every earlier turn follows in full.)";
const char* const kWhispersHeading = "\n## Whispers in the turns below\n";

// engine.narrate as render() writes it, the last of every turn's tools (BRIEF-S6-10, choice 3).
const std::string kNarrateTool =
    "engine.narrate () Hand over this turn's brief, once, after every other call of the turn: the narrator writes "
    "what the players read from the brief alone and sees nothing else. 'beat': what happens, in notes rather than "
    "prose. 'spoken': each line spoken, as \"Name says: ...\", with what it means and any key phrase to be used word "
    "for word. 'subtext': what lies under the surface, the only place the narrator may take an interpretation from. "
    "'never': what the narration must never do or say. Nothing a player must not learn belongs in the brief.\n";

// The coterie's tools in group play, as render() writes them.
const std::string kGroupTools =
    "tools:\n"
    "action.rouse (character reference,) The character calls on the blood, and their Hunger rises by 1.\n"
    "action.sense (character reference,) The character reads the auras around them: two ten-sided dice, and their "
    "Hunger rises by 1.\n"
    "action.spot (character reference,) Whether the character is spotted: one ten-sided die. It changes nothing.\n"
    "engine.set_value (entity reference,value text,to text,) Set a value that no rule decides, as you judge the "
    "story calls for, such as a character's attitude. Give the entity's ID in 'entity', the value's name in "
    "'value', and the new value written out in 'to', such as 2, true or wary. The values you may set: "
    "character.attitude (integer from -3 to 3).\n"
    "engine.whisper (player reference,text text,) Tell one player something privately, such as what only their "
    "character perceives: only the player of the character named in 'player' hears it. Give a player character's "
    "ID in 'player' and what you tell them in 'text'. The player characters: character.wren and character.ash.\n"
    "engine.look () Read cards: give an entity's ID in 'id' for its card, or words in 'words' for the cards of every "
    "entity whose ID, index line or aliases hold all of the words, whatever their case (at most 20). Give one or the "
    "other, not both. A look-up changes nothing. Finding nothing means only that nothing was found under those "
    "words, not that the thing does not exist.\n" +
    kNarrateTool;

const std::string kFoldInstructions =
    "Fold the turns below into the story so far. Write the new story so far in a few short paragraphs, in the past "
    "tense: who did what, what was agreed, promised, learned or left unresolved. Leave out dice, numbers and any value "
    "the engine keeps in the state; they are given to you exactly every turn. Do not call any tool. Reply with the new "
    "story so far and nothing else.";

const std::string kTooManyRejected = "Too many of the Storyteller's requests were refused; the turn has ended.";
const std::string kRefused = "The Storyteller could not continue this turn.";

// The narrator's Usage line when its reply reports nothing (BRIEF-S6-10, choice 11).
const std::string kNarratorUsage = R"({"t":"usage","call":"narrator","input":0,"output":0})";
// What briefs_marked() puts in place of a brief line.
const std::string kBriefMark = "(brief)";

bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

bool ends_with(const std::string& text, const std::string& end) {
    return text.size() >= end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
}

// The brief's cautious estimate of a text: its bytes divided by 3, rounded up.
std::int64_t est(const std::string& text) {
    return static_cast<std::int64_t>((text.size() + 2) / 3);
}

std::string rejection(const std::string& error) {
    return R"({"ok":false,"error":")" + error + R"("})";
}

std::string dice_text(const std::vector<int>& dice) {
    std::string out = "[";
    for (std::size_t i = 0; i < dice.size(); ++i) out += (i > 0 ? ", " : "") + std::to_string(dice[i]);
    return out + "]";
}

// The arguments of a call naming `character`, as every coterie action takes.
std::string on(const std::string& character) {
    return R"({"character":")" + character + R"("})";
}

std::string whisper_args(const std::string& player, const std::string& text) {
    return R"({"player":")" + player + R"(","text":")" + text + R"("})";
}

std::string set_args(const std::string& entity, const std::string& value, const std::string& to) {
    return R"({"entity":")" + entity + R"(","value":")" + value + R"(","to":)" + to + "}";
}

Response counted(Response r, int input, int output) {
    r.input_tokens = input;
    r.output_tokens = output;
    return r;
}

SessionOptions budget_of(std::int64_t context_tokens) {
    SessionOptions opts;
    opts.context_tokens = context_tokens;
    return opts;
}

// A request's tools as render() writes them.
std::string tools_text(const Request& r) {
    Request tools_only;
    tools_only.tools = r.tools;
    const std::string all = render(tools_only);
    const std::size_t at = all.find("tools:\n");
    const std::size_t end = all.find("max_tokens: ");
    return at == std::string::npos || end == std::string::npos ? all : all.substr(at, end - at);
}

std::vector<std::string> tool_names(const Request& r) {
    std::vector<std::string> names;
    for (const ToolDef& tool : r.tools) names.push_back(tool.name);
    return names;
}

// A summary call is sent one message, which starts with the fold instructions.
bool is_summary_request(const Request& r) {
    return r.messages.size() == 1 &&
           only_text(r.messages[0]).compare(0, kFoldInstructions.size(), kFoldInstructions) == 0;
}

void check_lines(const Lines& got, const Lines& expected, const char* expr, const char* file, int line) {
    if (got == expected) return;
    engine_test::fail(expr, file, line);
    std::cerr << "    got:\n";
    for (const std::string& l : got) std::cerr << "      " << l << '\n';
    std::cerr << "    expected:\n";
    for (const std::string& l : expected) std::cerr << "      " << l << '\n';
}

#define CHECK_LINES(got, expected) check_lines((got), (expected), #got " == " #expected, __FILE__, __LINE__)

// Two texts that must be equal, shown in full when they are not.
void check_text(const std::string& got, const std::string& expected, const char* expr, const char* file, int line) {
    if (got == expected) return;
    engine_test::fail(expr, file, line);
    std::cerr << "    got:\n" << got << "\n    expected:\n" << expected << '\n';
}

#define CHECK_TEXT(got, expected) check_text((got), (expected), #got " == " #expected, __FILE__, __LINE__)

const char* op_name(OpType type) {
    switch (type) {
        case OpType::Set: return "set";
        case OpType::Adjust: return "adjust";
        case OpType::Add: return "add";
        case OpType::Remove: return "remove";
        case OpType::Create: return "create";
    }
    return "?";
}

// Records every call a listener receives as one line of text, as listener_tests.cpp does, with each
// action's owner and each whisper; it keeps each action as it was told of it as well.
struct Recorder {
    Lines lines;
    std::vector<AppliedAction> actions;

    // A listener with every member set. The recorder must outlive it.
    TurnListener listener() {
        TurnListener l;
        l.on_summarising = [this](int turns) { lines.push_back("summarising " + std::to_string(turns)); };
        l.on_text = [this](int reply, std::string_view piece) {
            lines.push_back("text " + std::to_string(reply) + " \"" + std::string(piece) + "\"");
        };
        l.on_discard = [this](int reply) { lines.push_back("discard " + std::to_string(reply)); };
        l.on_action = [this](const AppliedAction& a) {
            std::string line = "action " + a.name + " " + a.args_json + " " + a.result_json;
            for (const RollRecord& r : a.rolls) {
                line += " roll " + r.tag + " " + std::to_string(r.count) + "d" + std::to_string(r.sides) + " " +
                        dice_text(r.dice);
            }
            if (!a.owner.empty()) line += " owner " + a.owner;
            lines.push_back(line);
            actions.push_back(a);
        };
        l.on_operation = [this](const Op& op, const Value& now) {
            lines.push_back(std::string("operation ") + op_name(op.type) + " " + op.entity + "." + op.value + " " +
                            to_display(op.arg) + " -> " + to_display(now));
        };
        l.on_notice = [this](const Notice& n) { lines.push_back("notice " + n.text); };
        l.on_whisper = [this](const std::string& player, const std::string& text) {
            lines.push_back("whisper " + player + " \"" + text + "\"");
        };
        return l;
    }

    Lines starting(std::string_view prefix) const {
        Lines out;
        for (const std::string& line : lines) {
            if (line.compare(0, prefix.size(), prefix) == 0) out.push_back(line);
        }
        return out;
    }
};

// The coterie fixture, or a copy of it with Wren its only player character: a solo game with secrets.
Game coterie() {
    return load_game("coterie");
}

Game solo_coterie() {
    Game game = load_game("coterie");
    game.players = {kWren};
    return game;
}

// A game, a scripted model and narrator and a session over them, kept in one place so that the
// session's pointers stay valid.
struct Coterie {
    Game game;
    ScriptedBackend model;
    ScriptedBackend narrator;
    std::optional<Session> session;

    explicit Coterie(Game g, Dice dice, SessionOptions opts = {}, const fs::path& save_dir = {})
        : game(std::move(g)) {
        session.emplace(game, roles(model, narrator), std::move(dice), std::move(opts), save_dir);
    }
    Coterie(const Coterie&) = delete;
    Coterie& operator=(const Coterie&) = delete;

    Session& s() { return *session; }
};

using session_test::push_narration;

void push_narration(Coterie& c, std::string_view text) {
    push_narration(c.model, c.narrator, text);
}

Lines log_lines(const fs::path& dir) {
    return lines_of(read_bytes(dir / "log.jsonl"));
}

// `lines` with each brief line as kBriefMark: its text is the whole brief the engine wrote, which
// thinker_narrator_tests.cpp checks.
Lines briefs_marked(Lines lines) {
    for (std::string& line : lines) {
        if (line.rfind(R"({"t":"brief",)", 0) == 0) line = kBriefMark;
    }
    return lines;
}

// The lines of a log that record whispers.
Lines whisper_lines(const fs::path& dir) {
    Lines out;
    for (const std::string& line : log_lines(dir)) {
        if (line.compare(0, 15, R"({"t":"whisper",)") == 0) out.push_back(line);
    }
    return out;
}

std::vector<std::string> rendered(const std::vector<Request>& requests, std::size_t from) {
    std::vector<std::string> out;
    for (std::size_t i = from; i < requests.size(); ++i) out.push_back(render(requests[i]));
    return out;
}

// ---- 1. The request of a group turn ----

void the_request_of_a_group_turn() {
    Coterie c(coterie(), Dice::from_list({}));
    push_narration(c, "Rain drips from the fire escape above you.");
    // Ash's turn raises his Hunger, which every player sees, changes Marcus's attitude, which no
    // player sees, and whispers to Ash.
    c.model.push(ask({call("c1", "action.rouse", on(kAsh)),
                      call("c2", "engine.set_value", set_args("character.marcus", "attitude", "-1")),
                      call("c3", "engine.whisper", whisper_args(kAsh, "Marcus is lying."))}));
    push_narration(c, "Marcus eyes you coldly.");
    push_narration(c, "He slips away down the alley.");
    c.s().play_turn(kWren, "I wait in the alley and watch the door.");
    c.s().play_turn(kAsh, "I ask Marcus what he knows.");
    c.s().play_turn(kWren, "I follow Marcus.");

    const std::vector<Request>& sent = c.model.requests();
    CHECK_EQ(sent.size(), std::size_t{4});
    if (sent.size() != 4) return;
    for (const Request& r : sent) CHECK_EQ(r.system, kGroupSystem);
    const Request& third = sent[3];
    CHECK_TEXT(third.system, kGroupSystem);

    // Marcus's attitude, changed in turn 2, is no player's to see; he is not present (the alley names no
    // one), so it is not in the fresh part: he is one line of the index, and his card is a look-up away.
    const std::string fresh = present_start(2, 2) +
                              "\n"
                              "## The story so far\n" +
                              kNothingYet +
                              "\n"
                              "\n"
                              "## Whispers in the turns below\n"
                              "To character.ash: Marcus is lying.\n";
    CHECK_TEXT(fresh_of(third), fresh);
    CHECK(!contains(fresh_of(third), "character.marcus"));
    CHECK(contains(third.system, "\n- character.marcus\n"));
    CHECK_TEXT(render_turns(third), "user text: character.wren: I wait in the alley and watch the door.\n"
                                    "assistant text: Rain drips from the fire escape above you.\n"
                                    "user text: character.ash: I ask Marcus what he knows.\n"
                                    "assistant text: Marcus eyes you coldly.\n"
                                    "user text: character.wren: I follow Marcus.\n");
    CHECK(tool_names(third) == (std::vector<std::string>{"action.rouse", "action.sense", "action.spot",
                                                         "engine.set_value", "engine.whisper", "engine.look",
                                                         "engine.narrate"}));
    CHECK_TEXT(tools_text(third), kGroupTools);
    if (third.tools.size() >= 3) {
        const ToolDef& whisper = third.tools[third.tools.size() - 3];
        CHECK_EQ(whisper.params.size(), std::size_t{2});
        if (whisper.params.size() == 2) {
            CHECK(whisper.params[0].name == "player" && whisper.params[0].kind == ValueKind::Reference);
            CHECK(whisper.params[1].name == "text" && whisper.params[1].kind == ValueKind::Text);
        }
    }

    // The whole request, as render() writes it: the window, then the newest player message, its fresh
    // part first.
    CHECK_TEXT(render(third), "system:\n" + kGroupSystem +
                                  "messages:\n"
                                  "--\n"
                                  "user text: character.wren: I wait in the alley and watch the door.\n"
                                  "--\n"
                                  "assistant text: Rain drips from the fire escape above you.\n"
                                  "--\n"
                                  "user text: character.ash: I ask Marcus what he knows.\n"
                                  "--\n"
                                  "assistant text: Marcus eyes you coldly.\n"
                                  "--\n"
                                  "user text: " +
                                  fresh +
                                  "\n"
                                  "user text: character.wren: I follow Marcus.\n" +
                                  kGroupTools + "max_tokens: 16000\n");

    // The first turn's fresh part: Ash's Hunger as it began, no whisper yet, the scene's rumour under
    // "Storyteller only".
    CHECK_TEXT(fresh_of(sent[0]), present_start(2, 1) + "\n## The story so far\n" + kNothingYet + "\n");

    // Three player characters: their IDs are joined as "a, b and c", Marcus is present as one of them,
    // and his clan is his own player's to see.
    Game three = coterie();
    three.players = {kWren, kAsh, "character.marcus"};
    Coterie t(std::move(three), Dice::from_list({}));
    push_narration(t, "Rain falls.");
    t.s().play_turn("character.marcus", "I wait.");
    CHECK_EQ(t.model.requests().size(), std::size_t{1});
    if (t.model.requests().empty()) return;
    const Request& of_three = t.model.requests()[0];
    CHECK(contains(of_three.system, "\n## The players\n3 players play, one character each: character.wren, "
                                    "character.ash and character.marcus. Each player's line begins with the ID of "
                                    "the character who speaks it, such as \"character.wren: I wait.\" Everything "
                                    "you narrate is heard by every player.\n"));
    CHECK(contains(card_in(present_of(fresh_of(of_three)), "character.marcus"),
                   "\nclan = \"Ventrue\" (seen by character.marcus's player only)\n"));
    CHECK(of_three.tools.size() >= 3 && of_three.tools[of_three.tools.size() - 3].name == "engine.whisper" &&
          ends_with(of_three.tools[of_three.tools.size() - 3].description,
                    " The player characters: character.wren, character.ash and character.marcus."));
    CHECK_TEXT(render_turns(of_three), "user text: character.marcus: I wait.\n");
}

// ---- 2. A solo request ----

void a_solo_request() {
    {
        Table t("gate", Dice::from_list({}));
        push_narration(t, "The guard watches.");
        push_narration(t, "He nods.");
        t.s().play_turn(kGuard, "I approach the gate.");
        t.s().play_turn(kGuard, "I wait.");
        const Request& last = t.model.requests().back();
        // As before BRIEF-S4-04: one player, no secrets line, no whisper line, nothing marked.
        CHECK(contains(last.system, "\n## How to act\n" + kHowToAct +
                                        "\n## The players\nOne player plays character.guard.\n\n## The index\n"));
        CHECK(!contains(last.system, "(seen by"));
        CHECK(!contains(last.system, "engine.whisper"));
        CHECK(!contains(fresh_of(last), "(seen by"));
        CHECK(!contains(fresh_of(last), "Storyteller only:"));
        CHECK(!contains(fresh_of(last), "## Whispers"));
        CHECK(tool_names(last) == (std::vector<std::string>{"action.check", "action.feed", "action.nickname",
                                                            "action.ritual", "action.rouse", "engine.set_value",
                                                            "engine.look", "engine.narrate"}));
        CHECK_TEXT(render_turns(last), "user text: I approach the gate.\n"
                                       "assistant text: The guard watches.\n"
                                       "user text: I wait.\n");
    }
    {
        // A solo game with secrets: the coterie with Wren alone. Her clan is her own player's, the one
        // player, so it is not marked; Ash is no player character now, so his clan is no player's to
        // see, and a look-up shows it under "Storyteller only".
        Coterie c(solo_coterie(), Dice::from_list({}));
        c.model.push(ask({call("c1", "engine.set_value", set_args("character.wren", "attitude", "2")),
                          call("c2", "engine.look", R"({"id":"character.ash"})")}));
        push_narration(c, "Rain falls.");
        push_narration(c, "Nothing stirs.");
        const TurnResult first = c.s().play_turn(kWren, "I wait in the alley.");
        c.s().play_turn(kWren, "I look around.");
        CHECK(first.call_results ==
              (std::vector<std::string>{R"({"ok":true})",
                                        R"({"ok":true,"text":"### character.ash\nname = \"Ash\"\nhunger = 1\n)"
                                        R"(Storyteller only:\nclan = \"Toreador\"\nattitude = 0\n\n"})"}));
        const Request& last = c.model.requests().back();
        CHECK_TEXT(last.system, kSoloSystem);
        CHECK_TEXT(fresh_of(last), "## Current scene: scene.alley\n\n## Present\n" + kSceneCard +
                                       "\n### character.wren\nname = \"Wren\"\nhunger = 2\nclan = \"Nosferatu\"\n"
                                       "Storyteller only:\nattitude = 2\n\n"
                                       "## Made since the session began\n(Nothing yet.)\n"
                                       "\n## The story so far\n" +
                                       kNothingYet + "\n");
        CHECK(tool_names(last) == (std::vector<std::string>{"action.rouse", "action.sense", "action.spot",
                                                            "engine.set_value", "engine.look", "engine.narrate"}));
        CHECK_TEXT(render_turns(last), "user text: I wait in the alley.\n"
                                       "assistant text: Rain falls.\n"
                                       "user text: I look around.\n");
    }
}

// ---- 3. A whisper ----

void a_whisper() {
    TempDir tmp("group_whisper");
    const fs::path dir = tmp / "save";
    Dice same = Dice::seeded(kSeed);
    const std::vector<int> dice = same.roll(2, 10);  // what action.sense rolls, as the first roll of the session
    const std::string best = std::to_string(std::max(dice.at(0), dice.at(1)));
    const std::string secret = "Marcus smells of fresh blood.";

    std::vector<Request> sent;
    {
        Coterie c(coterie(), Dice::seeded(kSeed), {}, dir);
        // The first reply has no text, so that what the listener hears of it is its calls alone.
        c.model.push(
            ask({call("c1", "action.sense", on(kAsh)), call("c2", "engine.whisper", whisper_args(kAsh, secret))}));
        push_narration(c, "The alley is quiet.");
        Recorder r;
        const TurnResult turn = c.s().play_turn(kAsh, "I study Marcus.", r.listener());
        CHECK_LINES(r.lines, (Lines{"action action.sense " + on(kAsh) + R"( {"best":)" + best + "} roll sense 2d10 " +
                                        dice_text(dice) + " owner character.ash",
                                    "operation adjust character.ash.hunger 1 -> 2",
                                    "whisper character.ash \"" + secret + "\"", R"(text 3 "The ")",
                                    R"(text 3 "alley ")", R"(text 3 "is ")", R"(text 3 "quiet.")"}));
        const std::string rolls = R"([{"sides":10,"tag":"sense","dice":[)" + std::to_string(dice.at(0)) + "," +
                                  std::to_string(dice.at(1)) + "]}]";
        CHECK(turn.call_results ==
              (std::vector<std::string>{R"({"ok":true,"result":{"best":)" + best + R"(},"rolls":)" + rolls + "}",
                                        R"({"ok":true})"}));
        CHECK_EQ(turn.applied_calls, 2);
        CHECK_EQ(turn.rejected_calls, 0);
        CHECK_EQ(turn.narration, std::string("The alley is quiet."));

        // Within the turn the model sees the whisper as its own call and the answer to it.
        CHECK_EQ(c.model.requests().size(), std::size_t{2});
        if (c.model.requests().size() == 2) {
            const Request& second = c.model.requests()[1];
            const std::vector<ToolResult> results = results_in(second.messages.back());
            CHECK(results.size() == 2 && results[1].call_id == "c2" && !results[1].is_error &&
                  results[1].content == R"({"ok":true})");
            CHECK(!contains(fresh_of(second), "## Whispers"));
        }

        push_narration(c, "Rain falls.");
        c.s().play_turn(kWren, "I wait.");
        sent = c.model.requests();
    }

    // The Whisper record comes after the action's records and before the brief and the Narration.
    CHECK_LINES(briefs_marked(log_lines(dir)),
                (Lines{R"({"t":"player","turn":1,"player":"character.ash","text":"I study Marcus."})",
                       R"({"t":"usage","call":"turn","input":0,"output":0})",
                       R"({"t":"roll","count":2,"sides":10,"tag":"sense","dice":[)" + std::to_string(dice.at(0)) +
                           "," + std::to_string(dice.at(1)) + "]}",
                       R"({"t":"op","op":"adjust","entity":"character.ash","value":"hunger","arg":1})",
                       R"({"t":"whisper","player":"character.ash","text":")" + secret + R"("})",
                       R"({"t":"usage","call":"turn","input":0,"output":0})", kBriefMark, kNarratorUsage,
                       R"({"t":"narration","text":"The alley is quiet."})",
                       R"({"t":"player","turn":2,"player":"character.wren","text":"I wait."})",
                       R"({"t":"usage","call":"turn","input":0,"output":0})", kBriefMark, kNarratorUsage,
                       R"({"t":"narration","text":"Rain falls."})"}));

    // The next turn lists the whisper after the story so far, and never as the model's own narration;
    // Ash's card holds his Hunger as it is now.
    CHECK_EQ(sent.size(), std::size_t{3});
    if (sent.size() != 3) return;
    CHECK(contains(card_in(present_of(fresh_of(sent[2])), kAsh), "\nhunger = 2\n"));
    CHECK(ends_with(fresh_of(sent[2]), "\n## The story so far\n" + kNothingYet +
                                           "\n\n## Whispers in the turns below\nTo character.ash: " + secret + "\n"));
    for (const Message& m : sent[2].messages) {
        if (m.role == Role::Assistant) CHECK(!contains(render(m), secret));
    }
    CHECK_TEXT(render_turns(sent[2]), "user text: character.ash: I study Marcus.\n"
                                      "assistant text: The alley is quiet.\n"
                                      "user text: character.wren: I wait.\n");
}

// ---- 4. Rejected whispers ----

// One whisper call with `args`, which must be rejected with `reason`, with nothing saved or heard.
void expect_whisper_rejected(const Game& game, const std::string& args, const std::string& reason, int line) {
    TempDir tmp("group_rejected");
    const fs::path dir = tmp / "save";
    {
        Coterie c(game, Dice::seeded(kSeed), {}, dir);
        c.model.push(ask({call("c1", "engine.whisper", args)}));
        push_narration(c, "Nothing is said.");
        Recorder r;
        const TurnResult turn = c.s().play_turn(kWren, "I wait.", r.listener());
        if (turn.call_results != std::vector<std::string>{rejection(reason)}) {
            std::cerr << "expect_whisper_rejected at line " << line << ": " << args << '\n';
        }
        CHECK(turn.call_results == std::vector<std::string>{rejection(reason)});
        CHECK_EQ(turn.rejected_calls, 1);
        CHECK_EQ(turn.applied_calls, 0);
        CHECK_LINES(r.lines, (Lines{R"(text 3 "Nothing ")", R"(text 3 "is ")", R"(text 3 "said.")"}));
        const std::vector<ToolResult> results = results_in(c.model.requests().back().messages.back());
        CHECK(results.size() == 1 && results[0].is_error && results[0].call_id == "c1");
    }
    CHECK_LINES(briefs_marked(log_lines(dir)),
                (Lines{R"({"t":"player","turn":1,"player":"character.wren","text":"I wait."})",
                       R"({"t":"usage","call":"turn","input":0,"output":0})",
                       R"({"t":"usage","call":"turn","input":0,"output":0})", kBriefMark, kNarratorUsage,
                       R"({"t":"narration","text":"Nothing is said."})"}));
}

#define WHISPER_REJECTED(game, args, reason) expect_whisper_rejected((game), (args), (reason), __LINE__)

// One whisper to Ash whose text, `escaped` in JSON, is `text`: accepted, and saved and heard as
// written, untrimmed.
void expect_whisper_kept(const std::string& escaped, const std::string& text, int line) {
    TempDir tmp("group_kept");
    const fs::path dir = tmp / "save";
    {
        Coterie c(coterie(), Dice::seeded(kSeed), {}, dir);
        c.model.push(ask({call("c1", "engine.whisper", whisper_args(kAsh, escaped))}));
        push_narration(c, "Nothing is said.");
        Recorder r;
        const TurnResult turn = c.s().play_turn(kWren, "I wait.", r.listener());
        if (turn.call_results != std::vector<std::string>{R"({"ok":true})"}) {
            std::cerr << "expect_whisper_kept at line " << line << ": " << escaped << '\n';
        }
        CHECK(turn.call_results == std::vector<std::string>{R"({"ok":true})"});
        CHECK_EQ(turn.applied_calls, 1);
        CHECK_EQ(turn.rejected_calls, 0);
        CHECK_LINES(r.starting("whisper"), (Lines{"whisper character.ash \"" + text + "\""}));
    }
    CHECK_LINES(whisper_lines(dir), (Lines{R"({"t":"whisper","player":"character.ash","text":")" + escaped + R"("})"}));
}

#define WHISPER_KEPT(escaped, text) expect_whisper_kept((escaped), (text), __LINE__)

void rejected_whispers() {
    const Game game = coterie();
    WHISPER_REJECTED(game, "[]", "the arguments are not a JSON object");
    WHISPER_REJECTED(game, "{", "the arguments are not a JSON object");
    WHISPER_REJECTED(game, R"("Psst.")", "the arguments are not a JSON object");
    WHISPER_REJECTED(game, R"({"text":"Psst."})", "missing parameter 'player'");
    WHISPER_REJECTED(game, R"({"to":"character.ash","text":"Psst."})", "missing parameter 'player'");
    WHISPER_REJECTED(game, R"({"player":"character.ash"})", "missing parameter 'text'");
    WHISPER_REJECTED(game, R"({"player":"character.ash","text":"Psst.","to":"x"})", "unknown parameter 'to'");
    WHISPER_REJECTED(game, R"({"player":3,"text":"Psst."})", "parameter 'player': expected a reference");
    WHISPER_REJECTED(game, R"({"player":["character.ash"],"text":"Psst."})",
                     "parameter 'player': expected a reference");
    WHISPER_REJECTED(game, whisper_args("character.marcus", "Psst."),
                     "parameter 'player': 'character.marcus' is not a player character");
    WHISPER_REJECTED(game, whisper_args("character.nobody", "Psst."),
                     "parameter 'player': 'character.nobody' is not a player character");
    WHISPER_REJECTED(game, whisper_args("scene.alley", "Psst."),
                     "parameter 'player': 'scene.alley' is not a player character");
    WHISPER_REJECTED(game, R"({"player":"character.ash","text":7})", "parameter 'text': expected a text");
    WHISPER_REJECTED(game, R"({"player":"character.ash","text":null})", "parameter 'text': expected a text");
    WHISPER_REJECTED(game, whisper_args(kAsh, ""), "parameter 'text': the whisper is empty");
    WHISPER_REJECTED(game, whisper_args(kAsh, R"( \t\r\n  )"), "parameter 'text': the whisper is empty");
    // A call with two faults is rejected for the one checked first: the keys, then `player`'s kind,
    // then whether it is a player character, then `text`.
    WHISPER_REJECTED(game, R"({"player":3})", "missing parameter 'text'");
    WHISPER_REJECTED(game, R"({"player":3,"text":"Psst.","to":"x"})", "unknown parameter 'to'");
    WHISPER_REJECTED(game, R"({"player":3,"text":7})", "parameter 'player': expected a reference");
    WHISPER_REJECTED(game, R"({"player":"character.marcus","text":7})",
                     "parameter 'player': 'character.marcus' is not a player character");
    WHISPER_REJECTED(game, whisper_args("character.marcus", " "),
                     "parameter 'player': 'character.marcus' is not a player character");
    // Only spaces, tabs, line feeds and carriage returns make a whisper empty, and an accepted one is
    // kept as written: a form feed is text, and nothing is trimmed.
    WHISPER_KEPT(R"(\f)", "\f");
    WHISPER_KEPT(" Psst. ", " Psst. ");
    WHISPER_KEPT(R"(\tPsst.\r\n)", "\tPsst.\r\n");
    // Bytes that are not valid UTF-8, raw or as a lone surrogate escape: the JSON reader refuses them.
    WHISPER_REJECTED(game, "{\"player\":\"character.ash\",\"text\":\"caf\xe9\"}",
                     "the arguments are not a JSON object");
    WHISPER_REJECTED(game, whisper_args(kAsh, R"(\ud800)"), "the arguments are not a JSON object");
    WHISPER_REJECTED(game, whisper_args(kAsh, R"(a\udc00b)"), "the arguments are not a JSON object");
    // In a solo session engine.whisper is not offered, so it is an unknown action.
    WHISPER_REJECTED(solo_coterie(), whisper_args(kWren, "Psst."), "unknown action 'engine.whisper'");

    // Four rejected in one turn pass the default retry limit of 3.
    Coterie c(coterie(), Dice::from_list({}));
    c.model.push(ask({call("c1", "engine.whisper", "[]"), call("c2", "engine.whisper", whisper_args(kAsh, " ")),
                      call("c3", "engine.whisper", whisper_args("character.marcus", "Psst.")),
                      call("c4", "engine.whisper", R"({"player":"character.ash"})")}));
    c.model.push(narrate("Never sent."));
    Recorder r;
    const TurnResult turn = c.s().play_turn(kAsh, "I wait.", r.listener());
    CHECK(turn.notices == (std::vector<Notice>{{NoticeKind::TooManyRejected, kTooManyRejected}}));
    CHECK_EQ(turn.rejected_calls, 4);
    CHECK_EQ(turn.applied_calls, 0);
    CHECK(r.starting("whisper").empty());
    CHECK_EQ(c.model.remaining(), std::size_t{1});
}

// ---- 5. A refused reply ----

void a_refused_reply_whispers_nothing() {
    TempDir tmp("group_refused");
    const fs::path dir = tmp / "save";
    Recorder r;
    TurnResult turn;
    {
        Coterie c(coterie(), Dice::seeded(kSeed), {}, dir);
        Response refused;
        refused.content.emplace_back(TextBlock{"I will not."});
        refused.content.emplace_back(call("c1", "engine.whisper", whisper_args(kAsh, "Marcus is lying.")));
        refused.stop = StopReason::Refused;
        c.model.push(std::move(refused));
        turn = c.s().play_turn(kAsh, "I ask Marcus.", r.listener());
    }
    CHECK(r.starting("whisper").empty());
    CHECK_LINES(r.starting("notice"), (Lines{"notice " + kRefused}));
    CHECK(turn.call_results.empty());
    CHECK_EQ(turn.applied_calls, 0);
    CHECK(whisper_lines(dir).empty());
    CHECK_EQ(log_lines(dir).size(), std::size_t{4});  // Player, Usage, the thinker's empty brief, Narration
}

// ---- 6. The owner of an action ----

void the_owner_of_an_action() {
    Coterie c(coterie(), Dice::from_list({4, 7, 2, 3, 8, 1, 9}));
    c.model.push(ask({call("c1", "action.sense", on(kWren)), call("c2", "action.spot", on(kWren)),
                      call("c3", "action.rouse", on(kWren))}));
    push_narration(c, "The night goes on.");
    Recorder r;
    const TurnResult turn = c.s().play_turn(kWren, "I look about.", r.listener());
    CHECK_EQ(turn.applied_calls, 3);
    CHECK_EQ(r.actions.size(), std::size_t{3});
    if (r.actions.size() != 3) return;
    CHECK_EQ(r.actions[0].name, std::string("action.sense"));
    CHECK_EQ(r.actions[0].owner, kWren);  // seen by its owner: the character its owner parameter named
    CHECK_EQ(r.actions[1].name, std::string("action.spot"));
    CHECK_EQ(r.actions[1].owner, std::string());  // seen by the Storyteller only
    CHECK_EQ(r.actions[2].name, std::string("action.rouse"));
    CHECK_EQ(r.actions[2].owner, std::string());  // seen by everyone
    // The session filters nothing: every action and operation is reported.
    CHECK_EQ(r.starting("operation").size(), std::size_t{2});
    CHECK_EQ(integer_of(c.s().store(), kWren, "hunger"), 4);

    // The owner is the character the owner parameter names, not the turn's player, and Marcus, whom
    // no player plays, is still named.
    c.model.push(ask({call("c4", "action.sense", on(kWren)), call("c5", "action.sense", on("character.marcus"))}));
    push_narration(c, "Ash watches them both.");
    Recorder ash;
    const TurnResult second = c.s().play_turn(kAsh, "I watch the others.", ash.listener());
    CHECK_EQ(second.applied_calls, 2);
    CHECK_EQ(ash.actions.size(), std::size_t{2});
    if (ash.actions.size() == 2) {
        CHECK_EQ(ash.actions[0].owner, kWren);
        CHECK_EQ(ash.actions[1].owner, std::string("character.marcus"));
    }
    CHECK_EQ(integer_of(c.s().store(), kWren, "hunger"), 5);
    CHECK_EQ(integer_of(c.s().store(), "character.marcus", "hunger"), 2);
}

// ---- 7. A line from no player ----

void a_line_from_no_player() {
    TempDir tmp("group_no_player");
    const fs::path dir = tmp / "save";
    Coterie c(coterie(), Dice::seeded(kSeed), {}, dir);
    push_narration(c, "Rain falls.");
    c.s().play_turn(kWren, "I wait.");
    const std::string log = read_bytes(dir / "log.jsonl");
    const std::size_t sent = c.model.requests().size();

    CHECK_EQ(ERROR_FROM(std::invalid_argument, c.s().play_turn("character.marcus", "I watch them.")),
             std::string("'character.marcus' is not a player character of this experience"));
    CHECK_EQ(ERROR_FROM(std::invalid_argument, c.s().play_turn("", "I watch them.")),
             std::string("'' is not a player character of this experience"));
    // The player is checked before the line: this one is not valid UTF-8 either.
    CHECK_EQ(ERROR_FROM(std::invalid_argument, c.s().play_turn("character.marcus", "caf\xe9")),
             std::string("'character.marcus' is not a player character of this experience"));
    CHECK_EQ(ERROR_FROM(std::invalid_argument, c.s().play_turn(kAsh, "caf\xe9")),
             std::string("the player's input is not valid UTF-8 (byte 4)"));
    CHECK_EQ(read_bytes(dir / "log.jsonl"), log);
    CHECK_EQ(c.model.requests().size(), sent);

    // The session plays on with no trace of the refused lines.
    push_narration(c, "Still raining.");
    c.s().play_turn(kAsh, "I wait too.");
    CHECK_TEXT(render_turns(c.model.requests().back()), "user text: character.wren: I wait.\n"
                                                        "assistant text: Rain falls.\n"
                                                        "user text: character.ash: I wait too.\n");

    // A solo session refuses a line from anyone but its one player character the same way.
    Table t("gate", Dice::from_list({}));
    CHECK_EQ(ERROR_FROM(std::invalid_argument, t.s().play_turn("character.marcus", "I wait.")),
             std::string("'character.marcus' is not a player character of this experience"));
    CHECK(t.model.requests().empty());
}

// ---- 8. Save and continue ----

// Five turns of two players, with whispers in turns 2 and 3; every reply reports what it used, so
// each turn's estimate grows from the last.
const std::vector<std::pair<std::string, std::string>> kGroupInputs = {
    {"character.wren", "I wait in the alley."}, {"character.ash", "I study Marcus."},
    {"character.wren", "I listen at the door."}, {"character.ash", "I knock."},
    {"character.wren", "I try the handle."},
};

void push_group_turn(Scripted& model, int n) {
    switch (n) {
        case 1:
            push_narration(model, "Rain falls.", 400, 20);
            break;
        case 2:
            model.push(counted(ask({call("t2a", "action.sense", on(kAsh)),
                                    call("t2b", "engine.whisper", whisper_args(kAsh, "Marcus smells of blood."))}),
                               300, 10));
            push_narration(model, "Marcus says nothing.", 450, 20);
            break;
        case 3:
            model.push(counted(ask({call("t3", "engine.whisper", whisper_args(kWren, "You hear two voices."))}), 300,
                               10));
            push_narration(model, "The door stays shut.", 500, 20);
            break;
        case 4:
            push_narration(model, "Nobody answers.", 550, 20);
            break;
        case 5:
            push_narration(model, "It is locked.", 600, 20);
            break;
    }
}

std::vector<TurnResult> play_group(Session& session, Scripted& model, int from, int to) {
    std::vector<TurnResult> out;
    for (int n = from; n <= to; ++n) {
        push_group_turn(model, n);
        const auto& [player, line] = kGroupInputs[static_cast<std::size_t>(n - 1)];
        out.push_back(session.play_turn(player, line));
    }
    return out;
}

void save_and_continue() {
    const Game game = coterie();
    TempDir tmp("group_save_and_continue");
    const fs::path a = tmp / "a";

    Scripted whole_model;
    Session whole(game, whole_model.roles(), Dice::seeded(kSeed), {}, a);
    std::vector<TurnResult> whole_turns;
    std::vector<std::size_t> requests_after;
    for (int n = 1; n <= 5; ++n) {
        whole_turns.push_back(play_group(whole, whole_model, n, n).front());
        requests_after.push_back(whole_model.requests().size());
    }
    // The estimate grew from turn 4's figure by the new line, its player's ID included, and turn 4's
    // narration alone: turn 4's opening block held both whispers, as turn 5's does.
    CHECK_EQ(whole_turns[4].context_estimate, 570 + est("character.wren: I try the handle.") + est("Nobody answers."));

    // Ended after four turns, as the brief has it, and after three, whose last turn whispered, so
    // that the opening block it grows from must leave that turn's own whisper out.
    for (const int stop : {4, 3}) {
        const fs::path b = tmp / ("b" + std::to_string(stop));
        {
            Scripted model;
            Session first(game, model.roles(), Dice::seeded(kSeed), {}, b);
            play_group(first, model, 1, stop);
        }  // ended
        const std::size_t done = static_cast<std::size_t>(stop);
        Scripted model;
        Session resumed = Session::resume(game, model.roles(), b);
        const std::vector<TurnResult> split = play_group(resumed, model, stop + 1, 5);

        // The same requests, system text, messages and tools, and the same estimates.
        CHECK(rendered(model.requests(), 0) == rendered(whole_model.requests(), requests_after[done - 1]));
        CHECK(rendered(model.narrator.requests(), 0) == rendered(whole_model.narrator.requests(), done));
        CHECK_EQ(split.size(), whole_turns.size() - done);
        for (std::size_t i = 0; i < split.size() && done + i < whole_turns.size(); ++i) {
            CHECK_EQ(split[i].context_estimate, whole_turns[done + i].context_estimate);
            CHECK_EQ(split[i].narration, whole_turns[done + i].narration);
            CHECK(split[i].call_results == whole_turns[done + i].call_results);
        }
        CHECK_EQ(resumed.tokens_used(), whole.tokens_used());
        CHECK_EQ(resumed.store().digest(), whole.store().digest());
        CHECK_EQ(read_bytes(b / "log.jsonl"), read_bytes(a / "log.jsonl"));
        CHECK_EQ(read_bytes(b / "snapshot.json"), read_bytes(a / "snapshot.json"));
        if (!model.requests().empty()) {
            const Request& r = model.requests().back();
            CHECK(ends_with(fresh_of(r), "\n## Whispers in the turns below\n"
                                           "To character.ash: Marcus smells of blood.\n"
                                           "To character.wren: You hear two voices.\n"));
            CHECK_STARTS(render_turns(r), "user text: character.wren: I wait in the alley.\n");
        }
    }

    // The Player records name their players, and the Whisper records theirs.
    std::vector<std::string> players;
    std::vector<std::string> heard;
    for (const LogRecord& r : load_save(a).records) {
        if (r.type == RecordType::Player) players.push_back(r.player);
        if (r.type == RecordType::Whisper) heard.push_back(r.player);
    }
    CHECK(players == (std::vector<std::string>{kWren, kAsh, kWren, kAsh, kWren}));
    CHECK(heard == (std::vector<std::string>{kAsh, kWren}));
}

// ---- 9. Saves that do not replay ----

void saves_that_do_not_replay() {
    const Game game = coterie();
    TempDir tmp("group_no_replay");
    const fs::path dir = tmp / "save";
    {
        Scripted model;
        Session first(game, model.roles(), Dice::seeded(kSeed), {}, dir);
        model.push(ask({call("c1", "engine.whisper", whisper_args(kAsh, "Psst."))}));
        push_narration(model, "Rain falls.");
        first.play_turn(kAsh, "I wait.");
    }
    const Lines lines = log_lines(dir);
    CHECK_LINES(briefs_marked(lines), (Lines{R"({"t":"player","turn":1,"player":"character.ash","text":"I wait."})",
                                             R"({"t":"usage","call":"turn","input":0,"output":0})",
                                             R"({"t":"whisper","player":"character.ash","text":"Psst."})",
                                             R"({"t":"usage","call":"turn","input":0,"output":0})", kBriefMark,
                                             kNarratorUsage, R"({"t":"narration","text":"Rain falls."})"}));
    if (lines.size() != 7) return;
    const auto refused = [&](const Lines& edited) {
        std::string log;
        for (const std::string& line : edited) log += line + "\n";
        write_bytes(dir / "log.jsonl", log);
        Scripted model;
        return ERROR_FROM(SaveError, Session::resume(game, model.roles(), dir));
    };

    Lines edited = lines;
    edited[0] = replaced(edited[0], kAsh, "character.marcus");
    CHECK_EQ(refused(edited),
             std::string("the save does not replay: log line 1: 'character.marcus' is not a player character"));

    edited = lines;
    edited[0] = replaced(edited[0], kAsh, "");
    CHECK_EQ(refused(edited), std::string("the save does not replay: log line 1: '' is not a player character"));

    edited = lines;
    edited.insert(edited.begin(), R"({"t":"whisper","player":"character.ash","text":"Early."})");
    CHECK_EQ(refused(edited),
             std::string("the save does not replay: log line 1: a whisper with no player input before it"));

    edited = lines;
    edited.push_back(R"({"t":"whisper","player":"character.ash","text":"Late."})");
    CHECK_EQ(refused(edited),
             std::string("the save does not replay: log line 8: a whisper with no player input before it"));

    edited = lines;
    edited[2] = replaced(edited[2], kAsh, "character.marcus");
    CHECK_EQ(refused(edited),
             std::string("the save does not replay: log line 3: 'character.marcus' is not a player character"));

    // As saved, it replays, whisper and all.
    std::string log;
    for (const std::string& line : lines) log += line + "\n";
    write_bytes(dir / "log.jsonl", log);
    Scripted model;
    Session resumed = Session::resume(game, model.roles(), dir);
    push_narration(model, "Still raining.");
    resumed.play_turn(kWren, "I wait too.");
    CHECK(ends_with(fresh_of(model.requests().back()),
                    "\n## Whispers in the turns below\nTo character.ash: Psst.\n"));
}

// ---- 10. Folding in group play ----

// Four turns, the first three with whispers, the fourth reporting past a budget of 1000, so that the
// fifth folds the first two; the sixth plays on from there.
const std::vector<std::pair<std::string, std::string>> kFoldInputs = {
    {"character.wren", "I wait."},        {"character.ash", "I look around."}, {"character.wren", "I listen."},
    {"character.ash", "I wait longer."}, {"character.wren", "I knock."},      {"character.ash", "I go in."},
};

const std::string kFoldedStory = "Wren and Ash waited in the rain, each told something alone.";

void push_fold_turn(Scripted& model, int n) {
    switch (n) {
        case 1:
            model.push(counted(ask({call("f1", "engine.whisper", whisper_args(kWren, "A cold wind finds you."))}), 300,
                               10));
            push_narration(model, "Rain falls.", 400, 20);
            break;
        case 2:
            model.push(counted(ask({call("f2a", "engine.whisper", whisper_args(kAsh, "Someone watches you.")),
                                    call("f2b", "engine.whisper", whisper_args(kWren, "You feel eyes on Ash."))}),
                               300, 10));
            push_narration(model, "The street is empty.", 420, 20);
            break;
        case 3:
            model.push(counted(ask({call("f3", "engine.whisper", whisper_args(kWren, "Footsteps above."))}), 300, 10));
            push_narration(model, "Silence.", 450, 20);
            break;
        case 4:
            push_narration(model, "Nothing happens.", 1100, 40);
            break;
        case 5:
            // After the summary, a whisper that grows the sixth turn's fresh part, so that the sixth
            // turn's estimate shows which whispers the fifth's fresh part held.
            model.push(counted(say(kFoldedStory), 600, 15));
            model.push(counted(ask({call("f5", "engine.whisper", whisper_args(kAsh, "The latch is loose."))}), 650,
                               10));
            push_narration(model, "The door creaks.", 700, 30);
            break;
        case 6:
            push_narration(model, "It is dark inside.", 750, 20);
            break;
    }
}

std::vector<TurnResult> play_fold(Session& session, Scripted& model, int from, int to) {
    std::vector<TurnResult> out;
    for (int n = from; n <= to; ++n) {
        push_fold_turn(model, n);
        const auto& [player, line] = kFoldInputs[static_cast<std::size_t>(n - 1)];
        out.push_back(session.play_turn(player, line));
    }
    return out;
}

// What the summary call of the fifth turn is sent.
const std::string kGroupFoldPrompt =
    kFoldInstructions +
    " A whisper was heard by one player alone: if the story so far keeps what was whispered, say who heard it.\n"
    "\n"
    "## The story so far\n"
    "(Nothing yet.)\n"
    "\n"
    "## The turns to fold\n"
    "### Turn 1\n"
    "Player (character.wren): I wait.\n"
    "Storyteller: Rain falls.\n"
    "Whispered to character.wren: A cold wind finds you.\n"
    "### Turn 2\n"
    "Player (character.ash): I look around.\n"
    "Storyteller: The street is empty.\n"
    "Whispered to character.ash: Someone watches you.\n"
    "Whispered to character.wren: You feel eyes on Ash.\n";

void folding_in_group_play() {
    const Game game = coterie();
    TempDir tmp("group_folding");
    const fs::path a = tmp / "a";
    const fs::path b = tmp / "b";

    Scripted whole_model;
    Session whole(game, whole_model.roles(), Dice::seeded(kSeed), budget_of(1000), a);
    play_fold(whole, whole_model, 1, 4);
    const std::size_t before = whole_model.requests().size();
    const TurnResult fifth = play_fold(whole, whole_model, 5, 5).front();
    CHECK(fifth.summary_call);
    CHECK_EQ(fifth.folded_turns, 2);
    CHECK_EQ(whole.summary(), kFoldedStory);

    const std::vector<Request> sent = whole_model.requests();
    CHECK_EQ(sent.size(), before + 3);
    if (sent.size() != before + 3) return;

    // Each line counts as it is sent, its player's ID included, both in the estimate and in what
    // folding a turn takes off it; and so do the whispers the fresh part lists. Before the fold it
    // lists those of turns 1 to 3, as the fourth turn's request did (turn 4 whispered nothing): the
    // heading (32 bytes) and four lines (42, 39, 41 and 36), 190 bytes, an estimate of 64. After it,
    // the heading and turn 3's line, 68 bytes, an estimate of 23: the fold takes 41 off. With the
    // 1140 reported by turn 4, the new line (24 bytes, 8), turn 4's narration, which the thinker did
    // not write (16 bytes, 6), the lines and narrations of turns 1 and 2 (8, 4, 10 and 7) and the
    // story (59 bytes, 20): 1140 + 8 + 6 - 8 - 4 - 10 - 7 - 41 + 20 = 1104.
    const std::string listed_before = std::string(kWhispersHeading) + "To character.wren: A cold wind finds you.\n" +
                                      "To character.ash: Someone watches you.\n" +
                                      "To character.wren: You feel eyes on Ash.\n" +
                                      "To character.wren: Footsteps above.\n";
    const std::string listed_after = std::string(kWhispersHeading) + "To character.wren: Footsteps above.\n";
    CHECK(ends_with(fresh_of(sent[before - 1]), listed_before));
    CHECK_EQ(fifth.context_estimate, 1140 + est("character.wren: I knock.") + est("Nothing happens.") -
                                         est("character.wren: I wait.") - est("Rain falls.") -
                                         est("character.ash: I look around.") - est("The street is empty.") -
                                         (est(listed_before) - est(listed_after)) + est(kFoldedStory));
    CHECK_EQ(fifth.context_estimate, 1104);
    CHECK(is_summary_request(sent[before]));
    CHECK_EQ(sent[before].messages.size(), std::size_t{1});
    CHECK_TEXT(only_text(sent[before].messages.at(0)), kGroupFoldPrompt);

    // After the fold, the window holds turns 3 and 4, and lists turn 3's whisper alone.
    const Request& own = sent[before + 1];
    CHECK_TEXT(fresh_of(own), present_start(2, 1) + "\n## The story so far\n" + kFoldedStory +
                                  "\n"
                                  "\n## Whispers in the turns below\n"
                                  "To character.wren: Footsteps above.\n");
    CHECK_TEXT(render_turns(own), "user text: character.wren: I listen.\n"
                                  "assistant text: Silence.\n"
                                  "user text: character.ash: I wait longer.\n"
                                  "assistant text: Nothing happens.\n"
                                  "user text: character.wren: I knock.\n");

    const std::size_t after_five = whole_model.requests().size();
    const TurnResult sixth = play_fold(whole, whole_model, 6, 6).front();
    CHECK(!sixth.summary_call);
    // From the fifth turn's last figure, the new line, the fifth turn's narration and the growth of
    // the fresh part by the fifth turn's whisper: the whispers of turns 1 and 2 left the fifth turn's
    // fresh part with the fold.
    CHECK_EQ(sixth.context_estimate, 730 + est("character.ash: I go in.") + est("The door creaks.") +
                                         est(fresh_of(whole_model.requests().back())) - est(fresh_of(own)));
    CHECK(est(fresh_of(whole_model.requests().back())) > est(fresh_of(own)));

    // Continued from its save after the fifth turn, the sixth sends the same request.
    {
        Scripted model;
        Session first(game, model.roles(), Dice::seeded(kSeed), budget_of(1000), b);
        play_fold(first, model, 1, 5);
    }
    Scripted model;
    Session resumed = Session::resume(game, model.roles(), b, budget_of(1000));
    CHECK_EQ(resumed.summary(), kFoldedStory);
    const TurnResult again = play_fold(resumed, model, 6, 6).front();
    CHECK(rendered(model.requests(), 0) == rendered(whole_model.requests(), after_five));
    CHECK_EQ(model.requests().size(), std::size_t{1});
    CHECK_EQ(again.context_estimate, sixth.context_estimate);
    CHECK_EQ(again.summary_call, sixth.summary_call);
    CHECK_EQ(read_bytes(b / "log.jsonl"), read_bytes(a / "log.jsonl"));
    if (!model.requests().empty()) {
        CHECK(ends_with(fresh_of(model.requests()[0]), "\n## Whispers in the turns below\nTo character.wren: "
                                                       "Footsteps above.\nTo character.ash: The latch is loose.\n"));
    }
}

// Four turns under a budget of 1000, the first with a long narration and two long whispers, the only
// ones made, the fourth reporting past the budget; the fifth folds.
const std::string kWatched = "The man asleep by the bins is awake, and he has watched you since you came in.";
const std::string kBlood = "You smell fresh blood on the wind, and it is not human.";
const std::string kWatchedStory = "Wren was watched, and Ash smelled blood.";

// "Rain falls on the alley." `times` times, a space between each: times * 24 + times - 1 bytes.
std::string rain(int times) {
    std::string out;
    for (int i = 0; i < times; ++i) out += std::string(i > 0 ? " " : "") + "Rain falls on the alley.";
    return out;
}

// 27 * 24 + 26 = 674 bytes.
std::string long_rain() {
    return rain(27);
}

void push_counted_fold_turn(Scripted& model, int n) {
    switch (n) {
        case 1:
            model.push(counted(ask({call("w1", "engine.whisper", whisper_args(kWren, kWatched)),
                                    call("w2", "engine.whisper", whisper_args(kAsh, kBlood))}),
                               90, 10));
            push_narration(model, long_rain(), 100, 10);
            break;
        case 2:
            push_narration(model, "The street is empty.", 100, 10);
            break;
        case 3:
            push_narration(model, "Silence.", 100, 10);
            break;
        case 4:
            push_narration(model, "Nothing happens.", 994, 10);
            break;
        case 5:
            model.push(counted(say(kWatchedStory), 150, 10));
            push_narration(model, "The door creaks.", 160, 10);
            break;
    }
}

void a_fold_counts_whispers() {
    const Game game = coterie();
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed), budget_of(1000));
    std::vector<TurnResult> turns;
    for (int n = 1; n <= 5; ++n) {
        push_counted_fold_turn(model, n);
        const auto& [player, line] = kFoldInputs[static_cast<std::size_t>(n - 1)];
        turns.push_back(session.play_turn(player, line));
    }
    CHECK_EQ(turns.size(), std::size_t{5});
    if (turns.size() != 5) return;
    for (std::size_t i = 0; i < 4; ++i) CHECK(!turns[i].summary_call);

    // The fourth turn's opening block, as the fifth's is before the fold, lists turn 1's whispers:
    // the heading (32 bytes) and two lines (98 and 74), 204 bytes, an estimate of 68.
    const std::string listed = std::string(kWhispersHeading) + "To character.wren: " + kWatched + "\n" +
                               "To character.ash: " + kBlood + "\n";
    const std::vector<Request>& sent = model.requests();
    CHECK_EQ(sent.size(), std::size_t{7});
    if (sent.size() != 7) return;
    CHECK(ends_with(fresh_of(sent[4]), listed));

    // The fifth turn's estimate is the 1004 reported by turn 4, the new line (24 bytes, 8) and turn
    // 4's narration, which the thinker did not write (16 bytes, 6): 1018,
    // past the budget of 1000, so turns are folded until the estimate is 750 (three quarters of the
    // budget) or less, keeping the last two. Folding turn 1 takes off its line (23 bytes, 8), its
    // narration (674 bytes, 225) and its whispers, which leave the opening block with it, heading and
    // all, as no other turn of the window whispered (68): 1018 - 233 - 68 = 717, so the fold stops
    // after turn 1. Counting only the line and the narration, 785 would be left, and turn 2 would be
    // folded as well.
    const TurnResult& fifth = turns[4];
    CHECK(fifth.summary_call);
    CHECK_EQ(fifth.folded_turns, 1);
    // With the story (40 bytes, 14): 717 + 14 = 731.
    CHECK_EQ(fifth.context_estimate, 1004 + est("character.wren: I knock.") + est("Nothing happens.") -
                                         est("character.wren: I wait.") - est(long_rain()) - est(listed) +
                                         est(kWatchedStory));
    CHECK_EQ(fifth.context_estimate, 731);

    // The summary call folds turn 1 alone, and the turn's request lists no whisper.
    CHECK(is_summary_request(sent[5]));
    CHECK(contains(only_text(sent[5].messages.at(0)), "### Turn 1\n"));
    CHECK(!contains(only_text(sent[5].messages.at(0)), "### Turn 2\n"));
    CHECK(!contains(fresh_of(sent[6]), "## Whispers"));
    CHECK_STARTS(render_turns(sent[6]), "user text: character.ash: I look around.\n");
}

// Six turns under a budget of 1000: turn 1 whispers a little and turn 2 more, the only whispers made;
// turns 4 and 5 report past the budget, so the fifth folds turn 1 and the sixth folds again, from a
// window that starts at turn 2. A fold counts only the whispers its window lists, never those of
// turns folded before it.
const std::string kPsst = "Psst.";
const std::string kFirstStory = "Wren waited in the rain and was whispered to.";
const std::string kSecondStory = "Ash looked around and smelled blood on the wind.";

void push_second_fold_turn(Scripted& model, int n) {
    switch (n) {
        case 1:
            model.push(counted(ask({call("p1", "engine.whisper", whisper_args(kWren, kPsst))}), 90, 10));
            push_narration(model, rain(32), 100, 10);
            break;
        case 2:
            model.push(counted(ask({call("p2", "engine.whisper", whisper_args(kAsh, kBlood))}), 90, 10));
            push_narration(model, long_rain(), 100, 10);
            break;
        case 3:
            push_narration(model, "Silence.", 100, 10);
            break;
        case 4:
            push_narration(model, "Nothing happens.", 994, 10);
            break;
        case 5:
            model.push(counted(say(kFirstStory), 150, 10));
            push_narration(model, "The door creaks.", 994, 10);
            break;
        case 6:
            model.push(counted(say(kSecondStory), 150, 10));
            push_narration(model, "It is dark inside.", 100, 10);
            break;
    }
}

void a_second_fold_counts_its_window() {
    const Game game = coterie();
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed), budget_of(1000));
    std::vector<TurnResult> turns;
    for (int n = 1; n <= 6; ++n) {
        push_second_fold_turn(model, n);
        const auto& [player, line] = kFoldInputs[static_cast<std::size_t>(n - 1)];
        turns.push_back(session.play_turn(player, line));
    }
    const std::vector<Request>& sent = model.requests();
    CHECK_EQ(turns.size(), std::size_t{6});
    CHECK_EQ(sent.size(), std::size_t{10});
    if (turns.size() != 6 || sent.size() != 10) return;
    for (std::size_t i = 0; i < 4; ++i) CHECK(!turns[i].summary_call);

    // Wren's whisper is listed as 25 bytes and Ash's as 74. With the heading (32 bytes), both make
    // 131 bytes, an estimate of 44; Ash's alone makes 106, an estimate of 36. The fourth turn's
    // opening block, as the fifth's is before its fold, lists both.
    const std::string psst = "To character.wren: " + kPsst + "\n";
    const std::string blood = "To character.ash: " + kBlood + "\n";
    CHECK(ends_with(fresh_of(sent[5]), kWhispersHeading + psst + blood));

    // The first fold, from a window that starts at turn 1: the 1004 reported by turn 4, the new line
    // (24 bytes, 8) and turn 4's narration (16 bytes, 6) make 1018, past the budget, so turns are
    // folded until 750 or less is left.
    // Folding turn 1 takes off its line (23 bytes, 8), its narration (32 * 24 + 31 = 799 bytes, 267)
    // and its whisper, which leaves the listed whispers at 36 of 44 (8): 1018 - 275 - 8 = 735, so the
    // fold stops after turn 1. With the first story (45 bytes, 15): 750.
    const TurnResult& fifth = turns[4];
    CHECK(fifth.summary_call);
    CHECK_EQ(fifth.folded_turns, 1);
    CHECK_EQ(fifth.context_estimate, 750);
    CHECK(is_summary_request(sent[6]));
    // After it the window starts at turn 2 and lists Ash's whisper alone; the sixth turn's opening
    // block is the same until its own fold, as nothing changed and turn 5 whispered nothing.
    CHECK(ends_with(fresh_of(sent[7]), kWhispersHeading + blood));
    CHECK(!contains(fresh_of(sent[7]), psst));

    // The second fold, from a window that starts at turn 2: the 1004 reported by turn 5, the new line
    // (23 bytes, 8) and turn 5's narration (16 bytes, 6) make 1018, the opening block not having grown. Folding turn 2 takes off its
    // line (29 bytes, 10), its narration (674 bytes, 225) and its whisper, the last listed, which
    // takes the section with it (36): 1018 - 235 - 36 = 747, so this fold too stops after one turn.
    // With the second story (48 bytes, 16) in place of the first (15): 747 + 16 - 15 = 748. Had the
    // listed whispers been counted from turn 1 instead of from the window, folding turn 2 would take
    // off 44 - 36 = 8, the size of turn 1's whisper, already folded: 1018 - 235 - 8 = 775 would be
    // left, and turn 3 (line 25 bytes, 9; narration 8 bytes, 3) would be folded as well.
    const TurnResult& sixth = turns[5];
    CHECK(sixth.summary_call);
    CHECK_EQ(sixth.folded_turns, 1);
    CHECK_EQ(sixth.context_estimate, 1004 + est("character.ash: I go in.") + est("The door creaks.") -
                                         est("character.ash: I look around.") - est(long_rain()) -
                                         est(kWhispersHeading + blood) + est(kSecondStory) - est(kFirstStory));
    CHECK_EQ(sixth.context_estimate, 748);

    // The second summary call folds turn 2 alone, with its whisper, onto the first story.
    CHECK(is_summary_request(sent[8]));
    CHECK_EQ(sent[8].messages.size(), std::size_t{1});
    CHECK_TEXT(only_text(sent[8].messages.at(0)),
               kFoldInstructions +
                   " A whisper was heard by one player alone: if the story so far keeps what was whispered, say who "
                   "heard it.\n"
                   "\n"
                   "## The story so far\n" +
                   kFirstStory +
                   "\n"
                   "\n"
                   "## The turns to fold\n"
                   "### Turn 2\n"
                   "Player (character.ash): I look around.\n"
                   "Storyteller: " +
                   long_rain() +
                   "\n"
                   "Whispered to character.ash: " +
                   kBlood + "\n");

    // After it the window holds turns 3 to 5 and lists no whisper.
    CHECK(!contains(fresh_of(sent[9]), "## Whispers"));
    CHECK_TEXT(render_turns(sent[9]), "user text: character.wren: I listen.\n"
                                      "assistant text: Silence.\n"
                                      "user text: character.ash: I wait longer.\n"
                                      "assistant text: Nothing happens.\n"
                                      "user text: character.wren: I knock.\n"
                                      "assistant text: The door creaks.\n"
                                      "user text: character.ash: I go in.\n");
}

}  // namespace

int main() {
    run("the_request_of_a_group_turn", the_request_of_a_group_turn);
    run("a_solo_request", a_solo_request);
    run("a_whisper", a_whisper);
    run("rejected_whispers", rejected_whispers);
    run("a_refused_reply_whispers_nothing", a_refused_reply_whispers_nothing);
    run("the_owner_of_an_action", the_owner_of_an_action);
    run("a_line_from_no_player", a_line_from_no_player);
    run("save_and_continue", save_and_continue);
    run("saves_that_do_not_replay", saves_that_do_not_replay);
    run("folding_in_group_play", folding_in_group_play);
    run("a_fold_counts_whispers", a_fold_counts_whispers);
    run("a_second_fold_counts_its_window", a_second_fold_counts_its_window);
    return test_result();
}
