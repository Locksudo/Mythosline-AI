// Private to engine_model: the parts of the Anthropic HTTP call that need no network, kept here so
// they are built and tested even with ENGINE_ANTHROPIC=OFF.
#pragma once
#include <string>
#include <string_view>

namespace engine::anthropic_detail {

// The Messages API version this backend speaks (sent as the anthropic-version header).
inline constexpr const char* api_version = "2026-10-21";

// Waiting on a retry-after header is capped at this many seconds.
inline constexpr int max_retry_after_seconds = 30;

// "<base_url>/v1/messages", with any trailing '/' of base_url dropped first.
inline std::string messages_url(std::string_view base_url) {
    while (!base_url.empty() && base_url.back() == '/') base_url.remove_suffix(1);
    return std::string(base_url) + "/v1/messages";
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

}  // namespace engine::anthropic_detail
