// Private to engine_model: the parts of the Anthropic HTTP call that need no network, kept here so
// they are built and tested even with ENGINE_ANTHROPIC=OFF.
#pragma once
#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/anthropic_backend.hpp"

namespace engine::anthropic_detail {

// The Messages API version this backend speaks (sent as the anthropic-version header).
inline constexpr const char* api_version = "2026-10-21";

// Waiting on a retry-after header is capped at this many seconds.
inline constexpr int max_retry_after_seconds = 30;

// "<base_url>/v1/<path>", with any trailing '/' of base_url dropped first.
inline std::string api_url(std::string_view base_url, std::string_view path) {
    while (!base_url.empty() && base_url.back() == '/') base_url.remove_suffix(1);
    return std::string(base_url) + "/v1/" + std::string(path);
}

// Where a reply is asked for.
inline std::string messages_url(std::string_view base_url) {
    return api_url(base_url, "messages");
}

// Where a model's description is asked for. `model` is a name is_model_name allows, so it needs no
// escaping.
inline std::string model_url(std::string_view base_url, std::string_view model) {
    return api_url(base_url, "models/" + std::string(model));
}

// Why no call can be made with this key, in the words complete() throws, or "" when one can.
inline std::string key_problem(std::string_view api_key) {
    if (api_key.empty()) return "no Anthropic API key was given";
    if (api_key.find_first_of("\r\n") != std::string_view::npos)
        return "the Anthropic API key contains a line break";
    return {};
}

// HTTP 429 and every 5xx are worth trying again.
inline bool should_retry_status(long status) {
    return status == 429 || (status >= 500 && status <= 599);
}

// Seconds to wait before retry number `retry_index` (0 for the first retry). `retry_after` is the
// value of the reply's retry-after header, or empty when there was none. A whole number of seconds
// is honoured up to max_retry_after_seconds; anything else (absent, a date, a fraction) falls back
// to 1 second for the first retry and 4 seconds for every later one.
inline int retry_delay_seconds(int retry_index, std::string_view retry_after) {
    const auto blank = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!retry_after.empty() && blank(retry_after.front())) retry_after.remove_prefix(1);
    while (!retry_after.empty() && blank(retry_after.back())) retry_after.remove_suffix(1);
    bool digits = !retry_after.empty();
    int seconds = 0;
    for (char c : retry_after) {
        if (c < '0' || c > '9') {
            digits = false;
            break;
        }
        if (seconds <= max_retry_after_seconds) seconds = seconds * 10 + (c - '0');
    }
    if (digits) return seconds < max_retry_after_seconds ? seconds : max_retry_after_seconds;
    return retry_index == 0 ? 1 : 4;
}

// The API's error.message in an error body, or "" when the body is not JSON or carries none.
// Defined in anthropic_json.cpp, the one place that parses the API's JSON.
std::string error_message(std::string_view body);

// "Anthropic API error <status>: <error.message>", or "Anthropic API error <status>" when the body
// carries no message.
inline std::string status_error(long status, std::string_view body) {
    std::string out = "Anthropic API error " + std::to_string(status);
    const std::string message = error_message(body);
    if (!message.empty()) out += ": " + message;
    return out;
}

// ---- The key check (BRIEF-S7-05, choice 5) ----

// Whether `name` could be a model's: ASCII letters, digits, '.', '-' and '_' only, and at least one.
inline bool is_model_name(std::string_view name) {
    return !name.empty() && std::all_of(name.begin(), name.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' ||
               c == '-' || c == '_';
    });
}

// Each different name once, in the order first given.
inline std::vector<std::string> each_once(const std::vector<std::string>& names) {
    std::vector<std::string> out;
    for (const std::string& name : names) {
        if (std::find(out.begin(), out.end(), name) == out.end()) out.push_back(name);
    }
    return out;
}

// What the check says before anything is sent: a refusal of the key, or of the first name that cannot
// be a model's; nothing when the provider is to be asked.
inline std::optional<KeyCheck> refused_unsent(std::string_view api_key, const std::vector<std::string>& models) {
    if (std::string problem = key_problem(api_key); !problem.empty())
        return KeyCheck{KeyState::Refused, std::move(problem)};
    if (models.empty()) return KeyCheck{KeyState::Refused, "no model was named"};
    for (const std::string& model : models) {
        if (!is_model_name(model)) return KeyCheck{KeyState::Refused, "'" + model + "' is not a model's name"};
    }
    return std::nullopt;
}

// What the check makes of the answer about one model, once the tries are over.
inline KeyCheck key_check_of(long status, std::string_view body) {
    if (status == 200) return KeyCheck{KeyState::Accepted, {}};
    const bool refused = status >= 400 && status <= 499 && status != 429;
    return KeyCheck{refused ? KeyState::Refused : KeyState::Unreachable, status_error(status, body)};
}

}  // namespace engine::anthropic_detail
