// Helpers shared by stage six's tests of cards and the look-up (BRIEF-S6-06): what a look-up's
// result says, and the headings of a text of cards. Links nlohmann/json to read a result.
#pragma once
#include <string>
#include <string_view>
#include <vector>

#include <json.hpp>

#include "made.hpp"

namespace made_test {

// The text of an engine.look result, {"ok":true,"text":...}; "" with a failed check otherwise.
inline std::string look_result(const std::string& content) {
    nlohmann::json j;
    try {
        j = nlohmann::json::parse(content);
    } catch (const nlohmann::json::exception&) {
        CHECK(false);
        return "";
    }
    const bool ok = j.is_object() && j.size() == 2 && j.value("ok", false) && j.contains("text") &&
                    j.at("text").is_string();
    CHECK(ok);
    if (!ok) {
        std::cerr << "    not a look-up's result: " << content << '\n';
        return "";
    }
    return j.at("text").get<std::string>();
}

inline bool ends_with(std::string_view text, std::string_view end) {
    return text.size() >= end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
}

// The IDs of the cards in a text of cards, in order: each line that begins "### ".
inline Lines headings(const std::string& cards) {
    Lines out;
    for (const std::string& line : lines_of(cards)) {
        if (starts_with(line, "### ")) out.push_back(line.substr(4));
    }
    return out;
}

// Two texts that must be equal, shown in full when they are not.
inline void check_text(const std::string& got, const std::string& expected, const char* expr, const char* file,
                       int line) {
    if (got == expected) return;
    engine_test::fail(expr, file, line);
    std::cerr << "    got:\n" << got << "\n    expected:\n" << expected << '\n';
}

}  // namespace made_test

#define CHECK_TEXT(got, expected) \
    ::made_test::check_text((got), (expected), #got " == " #expected, __FILE__, __LINE__)
