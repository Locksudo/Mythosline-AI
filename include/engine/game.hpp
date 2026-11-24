// include/engine/game.hpp
#pragma once
#include <map>
#include <string>
#include <vector>
#include "engine/doc.hpp"
#include "engine/problem.hpp"
#include "engine/schema.hpp"
#include "engine/store.hpp"

namespace engine {

// An experience checked and turned into what a session needs.
struct Game {
    std::string name;
    std::string storyteller;                       // standing instructions for the model
    std::string start_scene;                       // scene ID
    std::string content_hash;
    std::map<std::string, std::string> owners;     // top-level directory -> owner (recorded, not enforced)
    Schema schema;
    std::map<std::string, ActionDecl> actions;     // by action ID
    std::vector<Entity> entities;                  // initial state, sorted by ID, defaults filled in
    std::map<std::string, std::string> scripts;    // relative path -> Lua source
};

// Checks everything about an experience except its scripts and test cases, and builds a Game.
// Appends every problem found to `problems`. The Game may be used only if none were appended.
Game build_game(const Experience& exp, std::vector<Problem>& problems);

}  // namespace engine
