// include/engine/session.hpp
#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "engine/dice.hpp"
#include "engine/game.hpp"
#include "engine/model.hpp"
#include "engine/save.hpp"
#include "engine/script_host.hpp"
#include "engine/store.hpp"

namespace engine {

struct SessionOptions {
    std::string start_scene;    // empty: the game's start scene
    int max_tokens = 4096;      // the fixed limit on each model call
    int retry_limit = 3;        // rejected or failed tool calls allowed in one turn
    int max_model_calls = 8;    // model calls allowed in one turn
};

struct TurnResult {
    std::string narration;                  // for the player
    std::vector<std::string> notices;       // engine messages for the player
    std::vector<std::string> call_results;  // the content of every ToolResult this turn, in order
    int applied_calls = 0;
    int rejected_calls = 0;
    int model_calls = 0;
};

// Loads every action's script into `host` and checks that each `run` function's parameter names
// are exactly the action's declared parameter names. Returns problems.
std::vector<Problem> load_scripts(const Game& game, ScriptHost& host);

class Session {
public:
    // A new session. If `save_dir` is not empty, a save is created there (seeded dice only).
    // Throws std::runtime_error if the game's scripts do not load.
    Session(const Game& game, ModelBackend& model, Dice dice, SessionOptions opts = {},
            const std::filesystem::path& save_dir = {});

    // Continues the session saved in `save_dir`. Throws SaveError if the save cannot be read,
    // was made from different experience files, or does not replay exactly.
    static Session resume(const Game& game, ModelBackend& model,
                          const std::filesystem::path& save_dir, SessionOptions opts = {});

    TurnResult play_turn(const std::string& player_input);

    const Store& store() const;
    const std::string& scene() const;

    Session(Session&&) noexcept;
    Session& operator=(Session&&) noexcept;

private:
    // Used by resume(): a session over an already rebuilt store and dice, with no save opened yet.
    Session(const Game& game, ModelBackend& model, SessionOptions opts, Store store, Dice dice);

    const Game* game_;
    ModelBackend* model_;
    SessionOptions opts_;
    Store store_;
    Dice dice_;
    ScriptHost scripts_;
    std::string scene_;
    std::vector<std::pair<std::string, std::string>> transcript_;  // (player, narration) per turn
    std::optional<SaveWriter> save_;
};

}  // namespace engine
