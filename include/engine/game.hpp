// include/engine/game.hpp
#pragma once
#include <cstdint>
#include <map>
#include <optional>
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
};

// A check that could not be made because it needed a file with problems (design section 18).
struct Note {
    SourcePos pos;            // where the check would have been made
    std::string depends_on;   // the file it needed, relative to the experience root
};

// Sorts by file, then line, then column, then depends_on (byte order), as sort_problems sorts.
void sort_notes(std::vector<Note>& notes);

// Checks everything about an experience except its scripts and test cases, and builds a Game.
// Appends every problem found to `problems`. The Game may be used only if none were appended.
//
// There is one way of building, the partial one (design section 18, D-026), whether or not `notes`
// is null. A file with a problem of its own is left out: its ID still resolves, but a check in
// another file that needs what it says is not made. In its place one note goes to `notes`, when it
// is not null, for each pair of files: in the file where the first such check would have been made,
// naming the file it needed. Every other check is made as usual. A note is never a problem.
Game build_game(const Experience& exp, std::vector<Problem>& problems, std::vector<Note>* notes = nullptr);

// The player characters whose players may see something whose audience is `audience` (design
// section 17), in the order of game.players. `holder` is the entity it belongs to: for a value,
// the entity that holds it; for an applied call to an action seen by its owner, the entity its
// owner parameter named. Everyone gives all of game.players; Storyteller gives none; Owner gives
// `holder` alone if it is one of game.players, else none.
std::vector<std::string> viewers_of(const Game& game, Audience audience, std::string_view holder);

// The owner of the file or directory at `path` (relative to the experience root, '/'
// separators): the owner game.owners names for the first name in the path. Null if none does.
const std::string* owner_of(const Game& game, std::string_view path);

}  // namespace engine
