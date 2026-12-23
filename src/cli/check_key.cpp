// `mythosline check-key` (BRIEF-S7-12; design section 13, D-113): asks the provider whether it accepts the
// API key, and whether the key may use the roles' models, and says so on one line that begins with
// `accepted`, `refused` or `unreachable`. It sends no prompt, and never prints the key.
#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include "cli.hpp"
#include "engine/anthropic_backend.hpp"
#include "roles.hpp"

namespace engine::cli {

namespace {

const char* word_of(KeyState state) {
    switch (state) {
        case KeyState::Accepted:
            return "accepted";
        case KeyState::Refused:
            return "refused";
        case KeyState::Unreachable:
            return "unreachable";
    }
    return "";  // not reached
}

}  // namespace

int run_check_key(const ChosenRoles& roles, const AskAboutKey& ask, Output& out) {
    KeyCheck check{KeyState::Refused, "ANTHROPIC_API_KEY is not set"};
    const char* key = std::getenv("ANTHROPIC_API_KEY");
    if (key != nullptr && *key != '\0') {
        std::vector<std::string> models;  // each different one once, in the order of the roles
        for (const RoleSettings* role : {&roles.thinker, &roles.narrator, &roles.summary}) {
            if (std::find(models.begin(), models.end(), role->model) == models.end()) models.push_back(role->model);
        }
        AnthropicConfig config;
        config.api_key = key;
        check = ask(config, models);
    }
    if (check.state == KeyState::Accepted) {
        out.line(word_of(check.state));
        return 0;
    }
    // The provider's words, on the one line this prints.
    std::replace_if(
        check.reason.begin(), check.reason.end(), [](char c) { return c == '\n' || c == '\r'; }, ' ');
    out.line(std::string(word_of(check.state)) + ": " + check.reason);
    return 1;
}

}  // namespace engine::cli
