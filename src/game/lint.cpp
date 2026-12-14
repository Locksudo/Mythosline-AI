// The rule file's patterns (design section 18, D-060): checking one, and matching a path or a
// file's name against one, by Unicode code point and one name at a time.
#include "builder.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace engine::game_detail {
namespace {

// UTF-8 `text` as code points. A byte that does not start a valid sequence (or one cut short,
// overlong, a surrogate or above U+10FFFF) becomes a unit of its own, outside Unicode's range, so
// that it matches only the same byte.
std::vector<char32_t> decode(std::string_view text) {
    std::vector<char32_t> out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        const auto b0 = static_cast<unsigned char>(text[i]);
        std::size_t len = 0;
        char32_t cp = 0;
        char32_t least = 0;
        if (b0 < 0x80) {
            len = 1;
            cp = b0;
        } else if ((b0 & 0xE0) == 0xC0) {
            len = 2;
            cp = b0 & 0x1F;
            least = 0x80;
        } else if ((b0 & 0xF0) == 0xE0) {
            len = 3;
            cp = b0 & 0x0F;
            least = 0x800;
        } else if ((b0 & 0xF8) == 0xF0) {
            len = 4;
            cp = b0 & 0x07;
            least = 0x10000;
        }
        bool ok = len != 0 && i + len <= text.size();
        for (std::size_t k = 1; ok && k < len; ++k) {
            const auto b = static_cast<unsigned char>(text[i + k]);
            if ((b & 0xC0) != 0x80) {
                ok = false;
            } else {
                cp = (cp << 6) | (b & 0x3F);
            }
        }
        if (ok && (cp < least || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))) ok = false;
        if (!ok) {
            out.push_back(0x110000 + b0);
            ++i;
            continue;
        }
        out.push_back(cp);
        i += len;
    }
    return out;
}

std::vector<std::string_view> split_names(std::string_view path) {
    std::vector<std::string_view> names;
    std::size_t start = 0;
    while (true) {
        const std::size_t slash = path.find('/', start);
        if (slash == std::string_view::npos) {
            names.push_back(path.substr(start));
            return names;
        }
        names.push_back(path.substr(start, slash - start));
        start = slash + 1;
    }
}

// One name against one name's pattern. A `*` that fails to match is retried one character further
// on, from the last `*` only: everything before it has already matched, whatever an earlier `*`
// took. So the work is at most the product of the two lengths.
bool name_matches(const std::vector<char32_t>& pattern, const std::vector<char32_t>& text) {
    constexpr std::size_t none = static_cast<std::size_t>(-1);
    std::size_t p = 0;
    std::size_t t = 0;
    std::size_t star = none;  // the last `*` met
    std::size_t resume = 0;   // where the text resumes after it
    while (t < text.size()) {
        if (p < pattern.size() && pattern[p] == U'*') {
            star = p++;
            resume = t;
        } else if (p < pattern.size() && (pattern[p] == U'?' || pattern[p] == text[t])) {
            ++p;
            ++t;
        } else if (star != none) {
            p = star + 1;
            t = ++resume;
        } else {
            return false;
        }
    }
    while (p < pattern.size() && pattern[p] == U'*') ++p;
    return p == pattern.size();
}

}  // namespace

std::string pattern_problem(std::string_view pattern, bool for_name) {
    if (pattern.empty()) return "it is empty";
    if (pattern.find('\\') != std::string_view::npos) return "it holds '\\'; names are separated by '/'";
    if (for_name) {
        if (pattern.find('/') != std::string_view::npos) return "it holds '/', which no file's name does";
        if (pattern == "." || pattern == "..") return "it is the name '" + std::string(pattern) + "'";
        return "";
    }
    if (pattern.front() == '/' || pattern.back() == '/') return "it begins or ends with '/'";
    for (std::string_view name : split_names(pattern)) {
        if (name.empty()) return "it holds an empty name ('//')";
        if (name == "." || name == "..") return "it holds the name '" + std::string(name) + "'";
    }
    return "";
}

bool matches(std::string_view pattern, std::string_view text) {
    const std::vector<std::string_view> pattern_names = split_names(pattern);
    const std::vector<std::string_view> text_names = split_names(text);
    if (pattern_names.size() != text_names.size()) return false;
    for (std::size_t i = 0; i < pattern_names.size(); ++i) {
        if (!name_matches(decode(pattern_names[i]), decode(text_names[i]))) return false;
    }
    return true;
}

std::size_t code_points(std::string_view text) {
    return decode(text).size();
}

}  // namespace engine::game_detail
