// A model, an effort and a reply limit for each role (BRIEF-S6-11): the three options' values worked
// out into each role's settings, and the three Anthropic backends of a live session.
#include "roles.hpp"

#include <array>
#include <charconv>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "cli.hpp"

namespace engine::cli {

namespace {

constexpr int kMostReplyTokens = 1000000;

constexpr std::array<std::string_view, 3> kRoles = {"thinker", "narrator", "summary"};
constexpr std::array<std::string_view, 5> kEfforts = {"low", "medium", "high", "xhigh", "max"};

// One value as given, split at its first '=': "<value>" is for every role (`named` false), and
// "<role>=<value>" for the role named.
struct Given {
    bool named = false;
    std::string role;
    std::string value;
};

Given split(const std::string& text) {
    const std::size_t eq = text.find('=');
    if (eq == std::string::npos) return {false, std::string(), text};
    return {true, text.substr(0, eq), text.substr(eq + 1)};
}

bool is_role(std::string_view name) {
    for (std::string_view r : kRoles) {
        if (r == name) return true;
    }
    return false;
}

bool is_effort(std::string_view word) {
    for (std::string_view e : kEfforts) {
        if (e == word) return true;
    }
    return false;
}

// A whole number from 1 to kMostReplyTokens, digits only.
std::optional<int> read_reply_tokens(const std::string& text) {
    if (text.empty()) return std::nullopt;
    for (char c : text) {
        if (c < '0' || c > '9') return std::nullopt;
    }
    int n = 0;
    const char* end = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(text.data(), end, n);
    if (ec != std::errc() || ptr != end || n < 1 || n > kMostReplyTokens) return std::nullopt;
    return n;
}

// One option's name and its values, split, in the order given.
struct Option {
    const char* name;
    std::vector<Given> values;
};

std::vector<Given> split_all(const std::vector<std::string>& texts) {
    std::vector<Given> out;
    out.reserve(texts.size());
    for (const std::string& t : texts) out.push_back(split(t));
    return out;
}

std::string in_quotes(std::string_view option) {
    return "'" + std::string(option) + "'";
}

RoleSettings& settings_of(ChosenRoles& chosen, std::string_view role) {
    if (role == "thinker") return chosen.thinker;
    if (role == "narrator") return chosen.narrator;
    return chosen.summary;
}

// Sets `field` of every role to `value` (a value for every role), or of the role named.
template <typename T>
void apply(ChosenRoles& chosen, const Given& g, T RoleSettings::*field, const T& value) {
    if (!g.named) {
        chosen.thinker.*field = value;
        chosen.narrator.*field = value;
        chosen.summary.*field = value;
    } else {
        settings_of(chosen, g.role).*field = value;
    }
}

}  // namespace

ChosenRoles default_roles() {
    const std::string model = AnthropicConfig().model;  // claude-opus-5-5
    ChosenRoles d;
    d.thinker = RoleSettings{model, "medium", 16000};
    d.narrator = RoleSettings{model, "low", 16000};
    d.summary = RoleSettings{model, "medium", 1024};
    return d;
}

std::string choose_roles(const RoleOptions& given, ChosenRoles& chosen) {
    const std::array<Option, 3> options = {
        Option{"--model", split_all(given.model)},
        Option{"--effort", split_all(given.effort)},
        Option{"--reply-tokens", split_all(given.reply_tokens)},
    };
    const Option& model = options[0];
    const Option& effort = options[1];
    const Option& reply_tokens = options[2];

    // A role that does not exist.
    for (const Option& o : options) {
        for (const Given& g : o.values) {
            if (g.named && !is_role(g.role)) {
                return in_quotes(o.name) + " names no role " + in_quotes(g.role) +
                       ": the roles are thinker, narrator and summary";
            }
        }
    }

    // A role, or every role, given a value twice.
    for (const Option& o : options) {
        bool every = false;
        std::array<bool, kRoles.size()> seen{};
        for (const Given& g : o.values) {
            if (!g.named) {
                if (every) return in_quotes(o.name) + " is given twice for every role";
                every = true;
                continue;
            }
            for (std::size_t r = 0; r < kRoles.size(); ++r) {
                if (kRoles[r] != g.role) continue;
                if (seen[r]) return in_quotes(o.name) + " is given twice for the " + g.role;
                seen[r] = true;
            }
        }
    }

    // The values themselves.
    for (const Given& g : model.values) {
        if (g.value.empty()) return "'--model' needs a model ID";
    }
    for (const Given& g : effort.values) {
        if (!is_effort(g.value)) return "'--effort' must be low, medium, high, xhigh or max, not " + in_quotes(g.value);
    }
    for (const Given& g : reply_tokens.values) {
        if (!read_reply_tokens(g.value)) {
            return "'--reply-tokens' must be a whole number from 1 to 1000000, not " + in_quotes(g.value);
        }
    }

    // The defaults, then each value for every role, then each value for one role, so that a value for
    // one role wins whatever the order they were given in.
    ChosenRoles out = default_roles();
    for (const bool named : {false, true}) {
        for (const Given& g : model.values) {
            if (g.named == named) apply(out, g, &RoleSettings::model, g.value);
        }
        for (const Given& g : effort.values) {
            if (g.named == named) apply(out, g, &RoleSettings::effort, g.value);
        }
        for (const Given& g : reply_tokens.values) {
            if (g.named == named) apply(out, g, &RoleSettings::reply_tokens, *read_reply_tokens(g.value));
        }
    }
    chosen = std::move(out);
    return "";
}

AnthropicConfig role_config(const std::string& api_key, const RoleSettings& role) {
    AnthropicConfig config;
    config.api_key = api_key;
    config.model = role.model;
    config.effort = role.effort;
    return config;
}

RoleBackends::RoleBackends(const std::string& api_key, const ChosenRoles& chosen)
    : thinker_(role_config(api_key, chosen.thinker)),
      narrator_(role_config(api_key, chosen.narrator)),
      summary_(role_config(api_key, chosen.summary)) {}

ModelRoles RoleBackends::roles() {
    ModelRoles r;
    r.thinker = &thinker_;
    r.narrator = &narrator_;
    r.summary = &summary_;
    return r;
}

AnthropicUsage RoleBackends::usage() const {
    return add_usage(add_usage(thinker_.usage(), narrator_.usage()), summary_.usage());
}

}  // namespace engine::cli
