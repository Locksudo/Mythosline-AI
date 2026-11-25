// Private to engine_session (BRIEF-S1-08): the parts of a turn that need no Session, so that
// session.cpp holds only the turn loop, starting and resuming. nlohmann/json stays in the .cpp files.
#pragma once
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/game.hpp"
#include "engine/model.hpp"
#include "engine/schema.hpp"
#include "engine/script_host.hpp"
#include "engine/store.hpp"
#include "engine/value.hpp"

namespace engine::session_detail {

// The tool the Storyteller uses to write a value marked `storyteller = true`.
inline constexpr std::string_view kSetValue = "engine.set_value";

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

// The session's system text (BRIEF-S2-05), the same for every call of the session: the game's
// instructions, every value of every entity as the session began (Game::entities), and how to act.
// Every line ends in '\n'.
std::string system_text(const Game& game);

// A turn's opening block, the first text block of its first user message: the scene's values now,
// the story so far (`summary`, or a placeholder while it is empty), and every value in `store` that
// differs from Game::entities, by ID then value name. Every line ends in '\n'.
std::string opening_block(const Game& game, const Store& store, const std::string& scene, const std::string& summary);

// The text of a summary call: the instructions, the story so far, and the `count` turns of
// `transcript` from index `from`, numbered from 1 at the session's start. Every line ends in '\n'.
std::string fold_prompt(const std::string& summary, const std::vector<std::pair<std::string, std::string>>& transcript,
                        std::size_t from, std::size_t count);

// One tool per action in ID order, then engine.set_value if any value in the schema is writable.
std::vector<ToolDef> tool_defs(const Game& game);

// ---- Measuring size (prompt.cpp) ----
//
// The engine counts no tokens itself (D-031). The cautious estimate of a text is its length in bytes
// divided by 3, rounded up: ordinary English averages nearer four bytes a token.

std::int64_t estimate_bytes(std::size_t bytes);
std::int64_t estimate(std::string_view text);

// The estimate of every text block of every message, each block on its own.
std::int64_t estimate(const std::vector<Message>& messages);

// 50 for each tool, plus the estimate of its name and of its description.
std::int64_t estimate(const std::vector<ToolDef>& tools);

// ---- Tool calls (tool_calls.cpp) ----

// Checks a call's arguments against `action`'s parameters and converts them. Returns "" and fills
// `args`, or returns the reason the call is rejected.
std::string read_action_args(const ActionDecl& action, const std::string& args_json, const Store& store,
                             std::map<std::string, Value>& args);

// Checks an engine.set_value call and turns it into a Set operation, which the caller still has to
// apply. Returns "" and fills `op`, or returns the reason the call is rejected.
std::string read_set_value(const std::string& args_json, const Store& store, Op& op);

// The content of a tool result. Each is a JSON object; text that is not valid UTF-8 (from the model
// or a script error) has its ill-formed bytes replaced, since a result is sent but never saved.
std::string rejection_json(const std::string& reason);  // {"ok":false,"error":...}
std::string outcome_json(const ActionOutcome& outcome);  // {"ok":...,"result" or "error",...,"rolls":[...]}
std::string set_value_json();                            // {"ok":true}

}  // namespace engine::session_detail
