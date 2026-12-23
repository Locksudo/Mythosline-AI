// Private to the command-line program: the messages of the front-end API (design section 15) that both
// serve and chronicle write (BRIEF-S7-12), so that a story read back has the shapes of one being played.
// Each builder gives the message as every viewer is sent it, with its fields in their order. What only
// one of the two sends is built in its own file. It includes nlohmann/json, so only .cpp files include it.
#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <json.hpp>

#include "cli.hpp"
#include "engine/game.hpp"
#include "engine/problem.hpp"
#include "engine/session.hpp"
#include "engine/store.hpp"
#include "engine/value.hpp"

namespace engine::cli {

using ojson = nlohmann::ordered_json;  // fields in the order they are set

// The version of the message set: it goes up when a change could break a front-end. It was 1 in
// stage three, 2 from stage four, which addresses every message, names the player of every turn and
// filters the state feed, and is 3 from stage six, which numbers turns, sends entities made in play
// and widens the state feed through a list (design section 15).
inline constexpr int kProtocol = 3;

// What a session that stops for no known reason says.
inline constexpr const char* kUnexpected = "the session stopped on an unexpected error";

// ---- Writing ----

// `j` on one line: compact, with non-ASCII text written as UTF-8 and any ill-formed UTF-8 replaced, so
// that nothing can stop it being written, then a line feed. A JSON string escapes a line feed, so it
// never spans two lines.
std::string json_line(const ojson& j);

// One message, all in one write, flushed at once.
void send(Output& out, const ojson& message);

// ---- Parts of messages ----

// {"type":…}
ojson message(const char* type);
// A message for players: its type, then its viewer, set for each copy.
ojson addressed(const char* type);

// A value as plain JSON: an integer as a number, a boolean as true or false, text as a string, a
// reference as a string holding its ID, and a list as an array of its elements written the same way.
ojson value_json(const Value& v);

// {"used":…,"ceiling":…,"spent":…,"total":…}: what the ceiling counts (Session::tokens_used), one
// session's tokens, every call counted and across resumes, or the whole save's in an experience with no
// [session]; the ceiling in force, or null; whether the ceiling is reached; and the whole save's tokens.
ojson budget_json(std::int64_t used, std::optional<std::int64_t> ceiling, std::int64_t total);

// What calls used (design section 15, D-113): one object for each entry, of one role and one model.
ojson usage_json(const std::vector<RoleUsage>& usage);

// The turn that was put back and waits for a retry (BRIEF-S7-10, choice 3), or null. While an opening is
// due (`opening`) nothing waits here: the engine plays it by itself, whether or not it was put back
// before.
ojson waiting_json(const std::optional<WaitingTurn>& waiting, bool opening);

// `viewer`'s own status lines (design section 15, D-085): [{"label":…,"text":…}, …] from
// visible_status, in experience.toml's order; an empty list when there are none.
ojson status_json(const Game& game, const Store& store, const std::string& viewer, const std::string& scene);

// ---- Messages ----

// The state feed for `viewer`, filtered by audience and widened through a list (design section
// 17): every value that player may see, by entity ID in the store's order and by value name in the
// entity's order, leaving out any entity with none.
ojson state_message(const Game& game, const Store& store, const std::string& viewer);
// The same with every value there is, for the Storyteller's view (design section 17).
ojson whole_state_message(const Store& store, const std::string& viewer);

// The first message of a turn: a session's opening; its closing, with a null turn for a close with no
// [session]; or a player's line.
ojson opening_message(int turn);
ojson closing_message(std::optional<int> turn);
ojson turn_start_message(int turn, const std::string& player, const std::string& text);

// An applied call to an action.
ojson action_message(const AppliedAction& action);
// The players who may see `action`, by its declaration in the experience's files and whatever the
// changes it caused, which go by their values'; none when no action of that name is declared, or when it
// is seen by its owner and its owner parameter names no player character.
std::vector<std::string> viewers_of_action(const Game& game, const AppliedAction& action);

// Something the Storyteller told one player. `heard_by` names that player in the Storyteller's view
// alone: to the player it is the viewer.
ojson whisper_message(const std::string& text, const std::string& heard_by = {});

// A turn's end, as far as both send it.
ojson turn_end_message(int turn, const std::string& narration);

// A narration flag (design section 15, D-082), which names no viewer: it is for whoever runs the session.
ojson flag_message(int turn, const NarrationFlag& flag);

// A correction of turn `turn` by the player of `by`.
ojson correction_message(int turn, const std::string& by, const std::string& note);

// kind is "bad_message" (one line refused; the session carries on) or "failed" (the session ends).
ojson error_message(const char* kind, const std::string& text);

// ---- Starting ----

// Something that cannot start: the problems, if any, each as format_problem prints it, then `text`, on
// `err`; and one failed error holding `text`, and `reason`'s word, on `out`, in place of the first
// message. Returns 1.
int not_started(Output& out, Output& err, StartReason reason, const std::vector<Problem>& problems,
                const std::string& text) noexcept;

// The experience in `root`, checked and fit to run; or nothing, when it is not there or has problems,
// having said so as not_started does.
std::optional<CheckedExperience> runnable_experience(const std::filesystem::path& root, Output& out, Output& err);

// ---- Helpers ----

// Whether `viewer` is one of `viewers`.
bool among(const std::vector<std::string>& viewers, std::string_view viewer);

// Calls `f`, and swallows anything it throws: for what is written once writing has already failed.
template <typename F>
void quietly(F f) noexcept {
    try {
        f();
    } catch (...) {  // nothing more can be said
    }
}

}  // namespace engine::cli
