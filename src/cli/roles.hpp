// Private to the command-line program: a model, an effort and a limit on a reply's length for each
// of the session's three roles (BRIEF-S6-11; design sections 11 and 13, D-091 item 11).
//
// play and serve take --model, --effort and --reply-tokens, each any number of times, each value
// either `<value>`, for every role, or `<role>=<value>`, for one role. A value for one role wins over
// a value for every role, whatever their order. The experience names no model: which model runs is
// the host's choice.
#pragma once
#include <string>
#include <vector>

#include "engine/anthropic_backend.hpp"
#include "engine/session.hpp"

namespace engine::cli {

// What the command line chose for one role (design section 13), defaults filled in.
struct RoleSettings {
    std::string model;
    std::string effort;
    int reply_tokens = 0;
};

// What the command line chose for each role (design section 13), defaults filled in.
struct ChosenRoles {
    RoleSettings thinker;
    RoleSettings narrator;
    RoleSettings summary;
};

// The values of --model, --effort and --reply-tokens as given, each list in the order given.
struct RoleOptions {
    std::vector<std::string> model;
    std::vector<std::string> effort;
    std::vector<std::string> reply_tokens;
};

// The defaults (BRIEF-S6-11, choice 2; D-097): Claude Opus 5.6 for every role; medium effort for the
// thinker and the summary and low for the narrator; a reply limit of 16000 for the thinker and the
// narrator, which reason before they answer, and 1024 for the summary.
ChosenRoles default_roles();

// Works out each role's settings from the options, the defaults filled in where none is given, into
// `chosen`. Returns "" or the reason for a usage error, without the "mythosline: " in front. The mistakes
// are looked for in this order, each kind in every option (--model, then --effort, then
// --reply-tokens) and each option's values in the order given, before the next kind:
//   '<option>' names no role '<role>': the roles are thinker, narrator and summary
//   '<option>' is given twice for the <role>   /   '<option>' is given twice for every role
//   '--model' needs a model ID                                        (an empty model)
//   '--effort' must be low, medium, high, xhigh or max, not '<value>'
//   '--reply-tokens' must be a whole number from 1 to 1000000, not '<value>'
// `chosen` is left as it was when a mistake is found.
std::string choose_roles(const RoleOptions& given, ChosenRoles& chosen);

// One role's AnthropicConfig: the key, and the role's model and effort; the rest left as they are.
AnthropicConfig role_config(const std::string& api_key, const RoleSettings& role);

// The three Anthropic backends of a live session (BRIEF-S6-11, choice 4): one for each role, each with
// the same key and its own role's model and effort, even when all three are configured alike. The
// reply limits are SessionOptions' (open_session sets them from PlayOptions::roles).
class RoleBackends {
public:
    RoleBackends(const std::string& api_key, const ChosenRoles& chosen);
    RoleBackends(const RoleBackends&) = delete;
    RoleBackends& operator=(const RoleBackends&) = delete;

    // For the session: each backend for its role. They live as long as this object.
    ModelRoles roles();
    // The three backends' tallies added up (add_usage), read when called, for the Model use: line.
    AnthropicUsage usage() const;

private:
    AnthropicBackend thinker_;
    AnthropicBackend narrator_;
    AnthropicBackend summary_;
};

}  // namespace engine::cli
