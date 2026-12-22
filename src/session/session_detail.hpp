// Private to engine_session (BRIEF-S1-08): the parts of a turn that need no Session, so that
// session.cpp holds only the turn loop, starting and resuming. nlohmann/json stays in the .cpp files.
#pragma once
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/dice.hpp"
#include "engine/game.hpp"
#include "engine/model.hpp"
#include "engine/save.hpp"
#include "engine/schema.hpp"
#include "engine/script_host.hpp"
#include "engine/session.hpp"
#include "engine/store.hpp"
#include "engine/value.hpp"

namespace engine::session_detail {

// The tool the Storyteller uses to write a value marked `storyteller = true`.
inline constexpr std::string_view kSetValue = "engine.set_value";

// The tool the Storyteller uses to tell one player something privately, offered in group play
// only (BRIEF-S4-04).
inline constexpr std::string_view kWhisper = "engine.whisper";

// The tool the Storyteller uses to make an entity of a kind whose schema has `creatable = true`,
// offered only when some kind has it (BRIEF-S6-04, D-075).
inline constexpr std::string_view kCreate = "engine.create";

// The tool the Storyteller uses to read the cards of entities that are not present, by ID or by
// words; it changes nothing and is always offered, last of all (BRIEF-S6-06, D-077).
inline constexpr std::string_view kLook = "engine.look";

// The tool the thinker uses to hand over the turn's brief, which ends its part of the turn; always
// offered, after engine.look (BRIEF-S6-10, D-081).
inline constexpr std::string_view kNarrate = "engine.narrate";

// Whispers as a turn keeps them: (player, text), in the order made.
using Whispers = std::vector<std::pair<std::string, std::string>>;

// ---- Players (prompt.cpp) ----

// Group play: two or more player characters (design section 16).
bool is_group(const Game& game);

// Whether `id` is one of Game::players.
bool is_player(const Game& game, std::string_view id);

// A player's line as the model is sent it: "<player>: <line>" in group play, the line alone in a
// solo session. An opening or closing turn, whose `player` is empty, is sent as its line alone, with
// no ID in front (BRIEF-S6-13, choice 5).
std::string sent_line(const Game& game, const std::string& player, const std::string& line);

// The whispers of the turns of `transcript` from index `from` up to, not including, `to`, in the
// order made.
Whispers whispers_of(const std::vector<PlayedTurn>& transcript, std::size_t from, std::size_t to);

// ---- UTF-8 (utf8.cpp) ----
//
// A save refuses text that is not valid UTF-8 rather than changing it, so that a resume replays
// exactly (BRIEF-S1-05). The session keeps every text it logs valid before it logs it: it refuses
// such player input, and replaces ill-formed bytes in what it keeps from the model and in roll tags
// before they are used anywhere, so the log and the live session hold the same text.

// The offset of the first byte that does not start a well-formed UTF-8 sequence (Unicode 15,
// table 3-7: no overlong forms, no surrogates, nothing above U+10FFFF), or npos if `s` is valid.
std::size_t invalid_utf8_at(std::string_view s);

// `s` with each maximal ill-formed subsequence replaced by U+FFFD, Unicode's recommended practice
// and what nlohmann/json's replace handler does. Valid text comes back unchanged.
std::string to_valid_utf8(std::string_view s);

// Whether every text and reference inside `v` is valid UTF-8.
bool is_valid_utf8(const Value& v);

// ---- What the model is sent (prompt.cpp) ----

// A value the Storyteller may write with engine.set_value: marked `storyteller = true`, and not a
// list (the game builder refuses `storyteller` on lists; a list could not be set this way anyway).
bool is_writable(const ValueDecl& decl);

// What an earlier turn's narration is sent as when the Storyteller said nothing.
inline constexpr const char* kNoNarration = "(no narration)";

// The session's system text (BRIEF-S6-06, choice 4), the same for every call of the session, so
// that a continued save sends the same bytes: the game's instructions, how to act (with, for an
// experience with [session], kSessionTurns at its end: BRIEF-S6-13, choice 7), the players
// (BRIEF-S4-04), and "## The index" with the index line of each entity the session began with that
// has one: those of `began`, in the order of their IDs, as it holds them, or, when `began` is null,
// those of Game::entities (BRIEF-S6-13, choice 6). Every line ends in '\n'.
std::string system_text(const Game& game, const Store* began = nullptr);

// The sentence "## How to act" ends with for an experience with [session] (BRIEF-S6-13, choice 7).
inline constexpr std::string_view kSessionTurns =
    "A session opens and closes with a turn of its own: the engine tells you which, and what to do in it.";

// The sentence "## How to act" ends with, for every experience (BRIEF-S6-14, choice 7).
inline constexpr std::string_view kCorrectionsSentence =
    "When a player corrects a turn, the engine tells you at the start of the next turn: put it right in the story "
    "and with ordinary calls; the dice already rolled stand.";

// The part sent fresh each turn (BRIEF-S6-06, choice 5), the first text block of the newest player
// message: the current scene's ID; the cards of who is present; the index lines of the entities in
// `store` whose IDs are not in `began` (those the session began with), or "(Nothing yet.)"; the story
// so far (`summary`, or a placeholder while it is empty); when `record` names an entity of `store`,
// "## The last session's record" and its card (BRIEF-S6-13, choice 3); when there are any,
// `whispers`: those of the turns in the window (BRIEF-S4-04); and, when there are any, `told`: what
// the Storyteller has not yet been told of (told_section). Every line ends in '\n'.
std::string fresh_part(const Game& game, const Store& store, const std::string& scene,
                       const std::set<std::string>& began, const std::string& summary, const Whispers& whispers,
                       const std::vector<std::string>& told, const std::string& record);

// The IDs of Game::entities: what a save begins with, and every session of an experience with no
// [session] (BRIEF-S6-13, choice 6).
std::set<std::string> initial_ids(const Game& game);

// ---- Sessions (prompt.cpp; BRIEF-S6-13) ----

// The line the thinker is sent in place of a player's line in an opening turn (choice 3).
inline constexpr std::string_view kOpeningLine =
    "(The session opens, and no player has spoken. Open it: give the date and the time, what is due, and a "
    "short recap of the last session from its record. Then hand over the brief.)";

// The line the thinker is sent in place of a player's line in a closing turn (choice 4), naming the
// record kind of the game's [session]. The game must have one.
std::string closing_line(const Game& game);

// What the brief's Player line holds in an opening and a closing turn (choices 3 and 4).
inline constexpr std::string_view kOpeningPlayer = "none (the session opens)";
inline constexpr std::string_view kClosingPlayer = "none (the session closes)";

// What the thinker is told of the opening or closing action the engine ran before calling it, after
// the turn's instruction line and a blank line: "The engine ran <action> as the session opens: "
// (or "closes: ") and `outcome`, the content a tool result for the call would have had: its result
// and rolls, or, when its script failed, the reason (choice 3).
std::string session_action_text(const std::string& action, bool opening, const std::string& outcome);

// The end of a fresh part that tells the Storyteller of `told` (BRIEF-S6-12, choice 6):
// "\n## Told since the last turn\n", then "- <line>" for each, every line ending in '\n'; empty
// when there are none.
std::string told_section(const std::vector<std::string>& told);

// A correction as the next turn's fresh part tells it (BRIEF-S6-14, choice 7), without the leading
// "- ": "Turn <n>: corrected by <by>: <note>", with " (the turn was played again)" after <by> when it
// rewrote the turn.
std::string correction_told_line(int turn, const std::string& by, const std::string& note, bool rewrite);

// What the part sent fresh to a replay's thinker ends with, after its "Told since the last turn"
// (BRIEF-S6-14, choice 5): "\n## This turn is being played again\n<by> corrected it: <note>\n" and the
// line that asks for the turn again, every line ending in '\n'.
std::string played_again_section(const std::string& by, const std::string& note);

// The end of a fresh part that lists `whispers`: "\n## Whispers in the turns below\n", then
// "To <player>: <text>" for each, every line ending in '\n'; empty when there are none.
std::string whisper_section(const Whispers& whispers);

// The text of a summary call: the instructions, the story so far, and the `count` turns of
// `transcript` from index `from`, numbered from 1 at the save's start; in group play, each
// line's player and each turn's whispers as well. An opening or closing turn gives its instruction
// line alone, with no "Player" in front (BRIEF-S6-13, choice 5). Every line ends in '\n'.
std::string fold_prompt(const Game& game, const std::string& summary, const std::vector<PlayedTurn>& transcript,
                        std::size_t from, std::size_t count);

// One tool per action in ID order, then engine.set_value if any value in the schema is writable,
// then, in group play, engine.whisper, then engine.create if any kind is creatable, then always
// engine.look and, last of all, engine.narrate. engine.create, engine.look and engine.narrate carry
// an input schema in place of parameters (D-099).
std::vector<ToolDef> tool_defs(const Game& game);

// ---- The brief and the narrator (narrate.cpp; BRIEF-S6-10, D-081) ----

// The thinker's fields of a brief, as engine.narrate gives them (choice 3). An empty `subtext` or
// list leaves its section out of the brief.
struct BriefFields {
    std::string beat;
    std::vector<std::string> spoken;
    std::string subtext;
    std::vector<std::string> never;
};

// engine.narrate's tool definition (choice 3): its name, its description and its input schema.
ToolDef narrate_tool();

// Checks an engine.narrate call (choice 4), in this order: a parameter other than the four; no
// `beat`; `beat` or `subtext` not a text; `beat` empty once spaces are trimmed; `spoken` or
// `never` not a list of texts, or holding an item empty once spaces are trimmed. Returns "" and
// fills `out`, or returns the reason the call is rejected.
std::string read_narrate(const std::string& args_json, BriefFields& out);

// An action applied in the turn that every player may see (BRIEF-S7-07, choice 1), as the brief's
// Results lists it: its ID and the result exactly as AppliedAction::result_json holds it ("null" when
// the script returned nothing).
using AppliedResults = std::vector<std::pair<std::string, std::string>>;

// The brief (choice 8): the engine's lines (Scene, Present, Player, Results) from `store` as it is
// now, the turn's `scene`, the player's `line` as the window holds it and the turn's `results`;
// then a blank line and the thinker's fields under Beat, Spoken, Subtext and Never, each section
// but the last followed by a blank line and an empty one left out. Every line ends in '\n'.
std::string brief_text(const Game& game, const Store& store, const std::string& scene, const std::string& line,
                       const AppliedResults& results, const BriefFields& fields);

// The narrator's system text (choice 9): its built-in instructions, then, when Game::narrator is not
// empty, a blank line, "## The table's style" and that text.
std::string narrator_system(const Game& game);

// The message the thinker is sent, once in a turn, after a reply that hands over no brief (choice 6).
inline constexpr std::string_view kAskForBrief = "Hand over this turn's brief with engine.narrate.";

// ---- Cards, who is present, the index and the look-up (cards.cpp; BRIEF-S6-06, D-077) ----

// Who cites each entity: an entity's ID -> the IDs of the other entities of `store` that refer to it
// through a reference value or a list of references, in byte order, each once. An entity no other
// entity refers to has no entry.
using Citations = std::map<std::string, std::vector<std::string>>;
Citations citations_of(const Store& store);

// The card of `e` as `store` holds it (choice 1): "### <ID>"; the value its kind's schema names as
// `pronoun`, then `voice`, then every other value in the schema's order, as "<name> = <to_display>",
// each that some player but not every player may see (viewers_of_value) marked with who may; then
// "Storyteller only:" and the values no player may see, unmarked, in the same order, when there are
// any; then "Cited by: " and the IDs `cited` holds for it, when it holds any. Every line ends in '\n'.
std::string card(const Game& game, const Store& store, const Entity& e, const Citations& cited);

// Who is present (choice 2), in order, each once at its first place: `scene`; every entity its
// reference values and lists of references name, in its schema's order and each list's order; then
// every player character, in the order of Game::players. An ID that names no entity of `store` is
// left out, and what a present entity refers to is not present.
std::vector<std::string> present(const Game& game, const Store& store, const std::string& scene);

// The index line of `e` (choice 3), "- <ID>" or "- <ID>: <text>" and '\n', where the text is the
// value its kind's schema names as `index`, with line breaks as spaces and cut after its 120th
// character (code point), with "…" added when it is cut. Empty when its kind has `index = false`,
// or its `fade` value is true.
std::string index_line(const Game& game, const Entity& e);

// The text of an index line of `e` (choice 3), whether or not its kind is indexed or it has faded:
// the value its kind's schema names as `index`, with line breaks as spaces and cut after its 120th
// character, with "…" added when it is cut; empty when its kind names none or the value is empty.
// The brief's Scene line uses it (BRIEF-S6-10, choice 8).
std::string index_text(const Game& game, const Entity& e);

// Checks an engine.look call (choices 8 to 10): exactly one of `id` (a text) and `words` (a list
// of texts, holding at least one word) may be given, and nothing else. Returns "" and fills `id`
// or `words`, and `by_id`, or returns the reason the call is rejected.
std::string read_look(const std::string& args_json, bool& by_id, std::string& id, std::vector<std::string>& words);

// The words of `text` (choice 9): the runs of characters that are not ASCII white space or ASCII
// punctuation, with the ASCII letters A to Z made a to z.
std::vector<std::string> words_of(std::string_view text);

// What engine.look finds in `store` (choices 9 and 10): by ID, that entity's card; by words, the
// cards of every entity whose ID, index value and `alias` values hold every word of `words`, in
// byte order of ID, at most 20, then "and <N> more". Each card is followed by a blank line. When
// nothing is found, "nothing found under: " and the ID, or the words joined by spaces.
std::string look_text(const Game& game, const Store& store, bool by_id, const std::string& id,
                      const std::vector<std::string>& words);

// ---- The narration check (narration_check.cpp; BRIEF-S6-12, D-082) ----

// The words of `text` (choice 1): the maximal runs of characters that are ASCII letters, ASCII
// digits, or any character above U+007F but the punctuation U+2013, U+2014, U+2018, U+2019, U+201C,
// U+201D and U+2026. Every other character separates words. A byte that does not begin a well-formed
// UTF-8 sequence counts as one character above U+007F.
std::vector<std::string> check_words(std::string_view text);

// The words of `narration` that the check looks at (choice 2), each once, in the order of its first
// place in the narration where it is checked: names (two characters or more, beginning with an ASCII
// capital, and not the first word of a sentence or of a quotation) and numbers (ASCII digits only).
// Whether a word is the first of a sentence or a quotation is asked as if the marks * _ ` ~ # > and -
// were not there (BRIEF-S7-07, choice 4).
std::vector<std::string> checked_words(std::string_view narration);

// The narration check of one turn (choices 3 and 4): the checked words of `narration` found in a
// value of `store` that no player may see and in nothing a player may see, as "possible_leak"; then
// those found in no value of `store`, nowhere in `brief`, in none of `lines` (every player's line
// played in the save) and in none of `narrations` (the narration of every earlier turn that stands in
// the save: BRIEF-S7-07, choice 5), as "unrecorded". The players have seen every word of `lines` and
// `narrations`. A kind with no word gives no flag. The caller leaves out a turn with no narration or
// no brief.
std::vector<NarrationFlag> check_narration(const Game& game, const Store& store, std::string_view narration,
                                           std::string_view brief, const std::vector<std::string>& lines,
                                           const std::vector<std::string_view>& narrations);

// A flag as the next turn's fresh part tells it (choice 6), without the leading "- ": "Turn <n>: the
// narration check found words that may reveal a secret: <words>" for "possible_leak", and "... found
// words recorded nowhere: <words>" for "unrecorded", the words joined by ", ".
std::string told_line(int turn, const std::string& kind, const std::vector<std::string>& words);

// ---- Measuring size (prompt.cpp) ----
//
// The engine counts no tokens itself (D-031). The cautious estimate of a text is its length in bytes
// divided by 3, rounded up: ordinary English averages nearer four bytes a token.

std::int64_t estimate_bytes(std::size_t bytes);
std::int64_t estimate(std::string_view text);

// The estimate of every text block of every message, each block on its own.
std::int64_t estimate(const std::vector<Message>& messages);

// 50 for each tool, plus the estimate of its name, of its description and of its input schema.
std::int64_t estimate(const std::vector<ToolDef>& tools);

// ---- Tool calls (tool_calls.cpp) ----

// Checks a call's arguments against `action`'s parameters and converts them. Returns "" and fills
// `args`, or returns the reason the call is rejected.
std::string read_action_args(const ActionDecl& action, const std::string& args_json, const Store& store,
                             std::map<std::string, Value>& args);

// The entity whose player sees an applied call to `action` (design section 17), read from its arguments
// as a save holds them: for an action seen by its owner, what its owner parameter names; else empty.
std::string owner_in(const ActionDecl& action, const std::string& args_json);

// Checks an engine.set_value call and turns it into a Set operation, which the caller still has to
// apply. Returns "" and fills `op`, or returns the reason the call is rejected.
std::string read_set_value(const std::string& args_json, const Store& store, Op& op);

// Checks an engine.whisper call (BRIEF-S4-04): `player` must be one of Game::players and `text`
// more than white space. Returns "" and fills `player` and `text`, or returns the reason the call
// is rejected.
std::string read_whisper(const std::string& args_json, const Game& game, std::string& player, std::string& text);

// Checks an engine.create call (BRIEF-S6-04) and builds its Create operation with Store::make_create,
// every value not given filled in from its default; the caller still has to apply it. The kind must
// be creatable; each value given is converted by its declaration in byte order of the names, as
// engine.set_value reads `to`, a list as an action's list parameter is read. Returns "" and fills
// `op`, or returns the reason the call is rejected.
std::string read_create(const std::string& args_json, const Store& store, Op& op);

// The content of a tool result. Each is a JSON object; text that is not valid UTF-8 (from the model
// or a script error) has its ill-formed bytes replaced, since a result is sent but never saved.
std::string rejection_json(const std::string& reason);  // {"ok":false,"error":...}
std::string outcome_json(const ActionOutcome& outcome);  // {"ok":...,"result" or "error",...,"rolls":[...]}
std::string set_value_json();                            // {"ok":true}
std::string whisper_json();                              // {"ok":true}
std::string create_json(const std::string& id);          // {"ok":true,"id":...}
std::string look_json(const std::string& text);          // {"ok":true,"text":...}

// ---- Reading a save (read_save.cpp; BRIEF-S7-12) ----

// The game's entities as the files start them.
Store initial_store(const Game& game);

// Whether `id` names a scene in `store`.
bool is_scene(const Store& store, const std::string& id);

// The scene to play in after `before` (BRIEF-S6-04, choice 7): the scene the store names, where the
// game names a scene value and it names a scene; else `before`, unchanged.
std::string scene_after(const Game& game, const Store& store, const std::string& before);

// a + b, held at the largest 64-bit count instead of overflowing: a save may hold any count up to it.
std::int64_t plus(std::int64_t a, std::int64_t b);

// What the call of a usage line used in all: its whole prompt and its reply.
std::int64_t tokens_of(const LogRecord& usage);

// Adds the call of a usage line to `entries`: to the entry of its role and model, or as a new entry,
// last, when it is the first of them (BRIEF-S7-08, choice 3).
void add_usage(std::vector<RoleUsage>& entries, const LogRecord& usage);

// The latest turn's replay point (BRIEF-S6-14, choice 4), as a save holds it: just after the turn's first
// line and its fold, where a correction plays it again from.
struct SavedPoint {
    std::size_t position = 0;         // the log position
    Store store;                      // and the dice, as they were there
    Dice dice{};
    WaitingTurn::Kind kind = WaitingTurn::Kind::Player;
    std::string scene{};              // the scene the turn was played in
    std::vector<std::string> told{};  // what the turn's thinker was told under "Told since the last turn"
    std::string last_record{};        // the last entity made of the record kind before the turn
};

// A session as it stood when the last line of its save was written: all that Session::resume and
// read_chronicle need of the log and the snapshots.
struct SavedSession {
    Store store;
    Dice dice{};
    std::string scene{};
    std::vector<PlayedTurn> transcript{};
    std::string summary{};
    std::size_t folded = 0;             // turns of `transcript` the summary covers, from the first
    int latest_turn = 0;
    std::optional<WaitingTurn> waiting{};
    bool session_open = false;
    bool closing_made_record = false;   // the latest turn is a closing that made an entity of the record kind
    std::string last_record{};          // the last entity made of the record kind; empty if none
    std::set<std::string> began_with{};     // the entities there were when the latest session began
    std::optional<std::string> system{};    // the system text built then; none before the first opening
    std::vector<std::string> told{};        // what the next turn tells the Storyteller
    std::optional<std::int64_t> last_reported{};  // input + output of the thinker's last call
    std::size_t last_fresh_bytes = 0;       // size of the last turn's fresh part
    std::int64_t tokens_total = 0;          // the whole save's
    std::int64_t tokens_used = 0;           // what the ceiling counts (BRIEF-S7-08, choice 4)
    std::optional<SavedPoint> point{};      // when the session can restore it
    // What only read_chronicle needs: the turns `transcript` was made from, and every call of the save.
    std::vector<ChronicleTurn> turns{};
    std::vector<RoleUsage> usage{};
    std::vector<RoleUsage> older{};         // the calls saved before format 4, their whole input in `fresh`
};

// Reads the session `saved` holds. Throws SaveError, as Session::resume says it does, when the save was
// made from other experience files or does not replay exactly.
SavedSession read_saved(const Game& game, const LoadedSave& saved);

}  // namespace engine::session_detail
