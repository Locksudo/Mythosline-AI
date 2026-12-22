// Helpers shared by the tests of chronicle, describe and check-key (BRIEF-S7-12): the program run in-process
// from its command line, and lines of JSON read back.
#pragma once
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "turns.hpp"

namespace turns_test {

// What a run of `mythosline` came to.
struct Ran {
    int code = 0;
    std::string out;
    std::string err;
};

inline Ran mythosline(const std::vector<std::string>& args) {
    StringOutput out;
    StringOutput err;
    const int code = run_command_line(args, out, err);
    return Ran{code, out.text, err.text};
}

// Text cut into its lines, each of which ends in '\n'.
inline std::vector<std::string> lines_in(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) out.push_back(line);
    CHECK(text.empty() || text.back() == '\n');
    return out;
}

inline std::vector<json> messages_in(const std::string& text) {
    std::vector<json> out;
    for (const std::string& line : lines_in(text)) {
        out.push_back(json::parse(line, nullptr, false));
        CHECK(out.back().is_object());
    }
    return out;
}

// `got`, line by line, against the file tests/cli/expected/<name>.
inline void check_expected(const std::string& got, const std::string& name) {
    check_lines(lines_in(got), lines_in(file_text("expected/" + name)));
}

// Sets ANTHROPIC_API_KEY for this process, or with an empty `key` removes it.
inline void set_api_key(const std::string& key) {
#ifdef _WIN32
    _putenv_s("ANTHROPIC_API_KEY", key.c_str());
#else
    if (key.empty()) {
        unsetenv("ANTHROPIC_API_KEY");
    } else {
        setenv("ANTHROPIC_API_KEY", key.c_str(), 1);
    }
#endif
}

}  // namespace turns_test
