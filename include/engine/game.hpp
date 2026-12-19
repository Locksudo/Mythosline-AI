// include/engine/game.hpp
#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>
#include "engine/doc.hpp"
#include "engine/problem.hpp"
#include "engine/schema.hpp"
#include "engine/store.hpp"

namespace engine {

// The default context budget per call, in tokens, when neither experience.toml nor the program
// sets one (design section 14).
inline constexpr std::int64_t kDefaultContextTokens = 60000;   // D-035

// What experience.toml's [budget] table sets. Each is empty when the key is left out.
struct Budget {
    std::optional<std::int64_t> context_tokens;   // at least 1000
    std::optional<std::int64_t> session_tokens;   // at least 1
};

// One rule of an experience's rule file, lint.toml (design section 18, D-060): a house style the
// experience states as data. A rule applies to every entity file whose path from the experience
// root matches `files`, and says what each must hold; a file that does not is given a warning.
// Patterns are wildcards: `*` stands for any run of characters within one name and `?` for any one
// character, compared by Unicode code point; every other character stands for itself.
struct LintRule {
    int line = 1;                                    // the line of its [[rule]] in lint.toml
    std::string files;                               // the pattern of the paths it covers
    std::vector<std::string> require;                // values each file must set itself
    std::optional<std::string> name;                 // the pattern each file's name (without .toml) must match
    std::map<std::string, std::int64_t> max_length;  // text value -> most characters (code points), at least 1
    std::map<std::string, std::int64_t> max_items;   // list value -> most items, at least 0
    std::string message;                             // shown with each warning it gives; empty if none
};

// experience.toml's `scene`: the reference value that holds the current scene (design section 8).
struct SceneValue {
    std::string of;     // an entity's ID
    std::string value;  // the name of one of its reference values
};

// experience.toml's [[status]]: one status line (design section 15, D-085).
struct StatusDecl {
    std::string label;
    std::string of;      // an entity's ID, "player" (each player's own character) or "scene" (the current scene)
    std::string value;   // the name of the value it shows
};

// experience.toml's [session] (design section 16, D-083).
struct SessionDecl {
    std::string opening;  // an action's ID, run with no model call when a session opens
    std::string closing;  // an action's ID, run with no model call when it closes
    std::string record;   // the kind each session's record is made as; creatable
};

// An experience checked and turned into what a session needs.
struct Game {
    std::string name;
    std::string storyteller;                       // standing instructions for the model
    std::string start_scene;                       // scene ID
    std::string content_hash;
    // An entry at the top level of the experience (a directory or a file) -> its owner. Every file
    // belongs to the owner of the entry at the top level that holds it (owner_of).
    std::map<std::string, std::string> owners;
    Schema schema;
    std::map<std::string, ActionDecl> actions;     // by action ID
    std::vector<Entity> entities;                  // initial state, sorted by ID, defaults filled in
    std::map<std::string, std::string> scripts;    // relative path -> Lua source
    Budget budget;                                  // from experience.toml's [budget]
    std::vector<std::string> players;               // the player characters' IDs, in experience.toml's order
    // The rules of lint.toml, in the order they are written; none if there is no lint.toml or it
    // has any problem (design section 18).
    std::vector<LintRule> lint_rules;
    std::optional<SceneValue> scene;  // empty when experience.toml names none
    std::string narrator{};                  // the table's style, for the narrator (D-081); may be empty
    std::vector<StatusDecl> status{};        // in experience.toml's order
    std::optional<SessionDecl> session{};    // empty when experience.toml has no [session]
};

// A check that could not be made because it needed a file with problems (design section 18).
struct Note {
    SourcePos pos;            // where the check would have been made
    std::string depends_on;   // the file it needed, relative to the experience root
};

// Sorts by file, then line, then column, then depends_on (byte order), as sort_problems sorts.
void sort_notes(std::vector<Note>& notes);

// Something in an experience that is probably a mistake but does not stop it working (design
// section 18, D-060). validate prints it as "<file>:<line>:<column>: warning: <message>".
struct Warning {
    SourcePos pos;
    std::string message;
};

// Checks everything about an experience except its scripts and test cases, and builds a Game.
// Appends every problem found to `problems`. The Game may be used only if none were appended.
// lint.toml, if there is one, is read into Game::lint_rules, and its problems are reported as any
// file's: a key it does not know, a pattern it cannot use, or a value name that no schema declares
// (a note instead, when a schema file with problems might declare it).
//
// There is one way of building, the partial one (design section 18, D-026), whether or not `notes`
// is null. A file with a problem of its own is left out: its ID still resolves, but a check in
// another file that needs what it says is not made. In its place one note goes to `notes`, when it
// is not null, for each pair of files: in the file where the first such check would have been made,
// naming the file it needed. Every other check is made as usual. A note is never a problem.
Game build_game(const Experience& exp, std::vector<Problem>& problems, std::vector<Note>* notes = nullptr);

// Every warning of the built game `game` of `exp` (design section 18, D-060): the seven fixed
// warnings and every breach of a rule of lint.toml. `with_problems` holds every file with a problem
// of its own, found by the loader, build_game or load_scripts. No warning is given in a file with a
// problem; and the two that look across the whole experience, "nothing refers to this entity" and
// "no test case calls this action", are given only when no file has a problem, since a file left
// out of the build could make them wrong. Sorted by file, then line, then column, then message.
//
// 1. "nothing refers to this entity", at 1:1 of an entity's file that no other file names: as a
//    reference value or an item of a list of references, as `start`, in `players`, or as the name
//    of a value a schema declares. Test cases do not count; schemas and actions are never given it.
// 2. "no action uses this script", at 1:1 of a script that no action's `script` names.
// 3. "no test case calls this action", at 1:1 of an action file whose ID no test case's canned
//    replies call.
// 4. "empty text", at a text value, or a text item of a list, written as empty or as spaces only
//    (spaces, tabs and line ends) in an entity's file. A schema's text is its declarations, so a
//    schema file is not given it: an empty default is how a schema says a text starts empty.
// 5. "no owner for '<entry>'", at experience.toml's owners table, for each entry at the top level
//    that the table does not name; only when experience.toml has an owners table.
// 6. "names no entity '<word>'" (from stage six; D-091, item 9), for each ID-shaped word that is
//    the ID of no entity in the experience (Game::entities; one whose file a partial build left out
//    still counts, as its ID still resolves): in the `storyteller` and `narrator` texts of
//    experience.toml, at the key's line and column; and in each text value of an entity's file (a
//    value its kind's schema declares as a text) at the value's position, and each text item of a
//    list (one it declares as a list of texts) at the item's. Each distinct word once for each text
//    it appears in. Schema files, action files, scripts, test cases and lint.toml are not read for
//    it, nor is an entity a partial build left out. In a text, a run of lower-case ASCII letters,
//    digits, underscores and dots, taken whole, with any dots at its ends dropped, is ID-shaped when
//    it is exactly two names joined by one dot, each a lower-case letter followed by lower-case
//    letters, digits and underscores, and the first is a kind the schema declares: so
//    "character.marcus." at the end of a sentence is "character.marcus", "e.g." is ID-shaped only if
//    "e" is a declared kind, and "rules.schema.fact" is not ID-shaped. An entity made in play is not
//    known here, so a text that names one is given it.
// 7. "no pronoun: '<value>' is empty" or "no pronoun: '<value>' is left out" (from stage six;
//    D-091, item 17), for each entity of a kind whose schema names a `pronoun` value, when the
//    entity's value, as built (its own, or the schema's default), is empty once spaces, tabs and
//    line ends are trimmed: "is empty" at the value's position when the file writes it, and "is
//    left out" at 1:1 when it does not. Such a person is shown in the brief with no pronoun.
// Both 6 and 7 are, like the others, not given in a file with a problem of its own; neither looks
// across the whole experience in the way 1 and 3 do, so both are given while other files have
// problems.
// A breach of a rule: in the entity file concerned, ending " (lint.toml:<line>)" and then, if the
// rule has a message, ": <message>": "missing '<value>'" at 1:1, for a value the file does not set
// itself; "the name '<name>' does not match '<pattern>'" at 1:1; "'<value>' is <n> characters
// long, more than <max>" at a text value; "'<value>' has <n> items, more than <max>" at a list.
std::vector<Warning> find_warnings(const Experience& exp, const Game& game,
                                   const std::set<std::string>& with_problems);

// The player characters whose players may see something whose audience is `audience` (design
// section 17), in the order of game.players. `holder` is the entity it belongs to: for a value,
// the entity that holds it; for an applied call to an action seen by its owner, the entity its
// owner parameter named. Everyone gives all of game.players; Storyteller gives none; Owner gives
// `holder` alone if it is one of game.players, else none.
std::vector<std::string> viewers_of(const Game& game, Audience audience, std::string_view holder);

// The player characters whose players may see the value `value` of `entity` as `store` now holds
// it (design section 17): viewers_of for its audience, and, when that gives none and the entity's
// kind names a `seen_through` list, each player whose character's list in `store` holds a
// reference to the entity. In the order of game.players, each once. None for an undeclared value.
std::vector<std::string> viewers_of_value(const Game& game, const Store& store, const Entity& entity,
                                          std::string_view value);

// One status line as one player is shown it.
struct StatusLine {
    std::string label;
    std::string entity;  // the entity whose value it shows
    std::string value;   // the value's name
    std::string text;    // the value turned to text
};

// The status lines of `player` (one of game.players), in the order of game.status, from `store`:
// `of = "player"` stands for `player` and `of = "scene"` for `scene`. A line whose entity is not
// in the store, or does not hold the value, is left out. Who may see each line is not decided
// here: a caller that filters by audience asks viewers_of_value.
//
// The text (design section 15): an integer in digits (with '-' for a negative number), a boolean
// as "yes" or "no", a text or a reference as it is, and a list's items, each turned to text the
// same way, joined by ", "; an empty list is the empty text.
std::vector<StatusLine> status_lines(const Game& game, const Store& store, std::string_view player,
                                     std::string_view scene);

// The owner of the file or directory at `path` (relative to the experience root, '/'
// separators): the owner game.owners names for the first name in the path. Null if none does.
const std::string* owner_of(const Game& game, std::string_view path);

}  // namespace engine
