// UTF-8 checks for the text a session logs (session_detail.hpp).
#include <cstddef>
#include <string>
#include <string_view>
#include <variant>

#include "session_detail.hpp"

namespace engine::session_detail {

namespace {

// The length (1 to 4) of the well-formed sequence that starts at s[i], or 0 if none does. `prefix`
// is then the length of the ill-formed subsequence there: the longest start of a well-formed
// sequence, and at least one byte. The ranges are Unicode's table 3-7.
std::size_t sequence_at(std::string_view s, std::size_t i, std::size_t& prefix) {
    const auto lead = static_cast<unsigned char>(s[i]);
    prefix = 1;
    if (lead < 0x80) return 1;
    std::size_t continuations = 0;
    unsigned char low = 0x80;  // the range of the first continuation byte; later ones are 80..BF
    unsigned char high = 0xBF;
    if (lead >= 0xC2 && lead <= 0xDF) {
        continuations = 1;
    } else if (lead == 0xE0) {
        continuations = 2;
        low = 0xA0;
    } else if ((lead >= 0xE1 && lead <= 0xEC) || lead == 0xEE || lead == 0xEF) {
        continuations = 2;
    } else if (lead == 0xED) {
        continuations = 2;
        high = 0x9F;
    } else if (lead == 0xF0) {
        continuations = 3;
        low = 0x90;
    } else if (lead >= 0xF1 && lead <= 0xF3) {
        continuations = 3;
    } else if (lead == 0xF4) {
        continuations = 3;
        high = 0x8F;
    } else {
        return 0;  // 80..C1 and F5..FF never start a sequence
    }
    for (std::size_t k = 1; k <= continuations; ++k) {
        if (i + k >= s.size()) return 0;
        const auto c = static_cast<unsigned char>(s[i + k]);
        if (c < low || c > high) return 0;
        low = 0x80;
        high = 0xBF;
        prefix = k + 1;
    }
    return continuations + 1;
}

}  // namespace

std::size_t invalid_utf8_at(std::string_view s) {
    std::size_t i = 0;
    while (i < s.size()) {
        std::size_t prefix = 0;
        const std::size_t n = sequence_at(s, i, prefix);
        if (n == 0) return i;
        i += n;
    }
    return std::string_view::npos;
}

std::string to_valid_utf8(std::string_view s) {
    if (invalid_utf8_at(s) == std::string_view::npos) return std::string(s);
    std::string out;
    out.reserve(s.size() + 8);
    std::size_t i = 0;
    while (i < s.size()) {
        std::size_t prefix = 0;
        const std::size_t n = sequence_at(s, i, prefix);
        if (n != 0) {
            out.append(s.substr(i, n));
            i += n;
        } else {
            out += "\xEF\xBF\xBD";  // U+FFFD REPLACEMENT CHARACTER
            i += prefix;
        }
    }
    return out;
}

bool is_valid_utf8(const Value& v) {
    if (const auto* text = std::get_if<std::string>(&v.data)) {
        return invalid_utf8_at(*text) == std::string_view::npos;
    }
    if (const auto* ref = std::get_if<Ref>(&v.data)) return invalid_utf8_at(ref->id) == std::string_view::npos;
    if (const auto* list = std::get_if<List>(&v.data)) {
        for (const Value& element : *list) {
            if (!is_valid_utf8(element)) return false;
        }
    }
    return true;
}

}  // namespace engine::session_detail
