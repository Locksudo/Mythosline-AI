// The narration check (BRIEF-S6-12, design section 17, D-082): after a turn's narration is sent, and
// with no model call, the words in it that look like names, and its numbers, are looked for in the
// store, the brief, the players' own lines and earlier narration. A word found only in what no player
// may see is a possible leak; one found nowhere is unrecorded. The check catches names and figures,
// not paraphrase, and ordinary capitalised words give false alarms; nothing is held back because of
// it. Reading past the marks some models put around words, and earlier narration, are BRIEF-S7-07's
// (D-111).
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "session_detail.hpp"

namespace engine::session_detail {

namespace {

// One character of a text: its code point and where its bytes are.
struct Char {
    std::uint32_t cp = 0;
    std::size_t begin = 0;  // its first byte
    std::size_t end = 0;    // one past its last byte
};

// The character of `text` that starts at byte `i`. A byte that does not begin a well-formed UTF-8
// sequence is one character of its own, U+FFFD, so that every byte belongs to exactly one character.
Char char_at(std::string_view text, std::size_t i) {
    const auto b = static_cast<unsigned char>(text[i]);
    if (b < 0x80) return Char{b, i, i + 1};
    const std::size_t need = b >= 0xF0 ? 4 : b >= 0xE0 ? 3 : b >= 0xC0 ? 2 : 1;
    if (need == 1 || i + need > text.size() || invalid_utf8_at(text.substr(i, need)) != std::string_view::npos) {
        return Char{0xFFFD, i, i + 1};
    }
    std::uint32_t cp = b & (need == 2 ? 0x1F : need == 3 ? 0x0F : 0x07);
    for (std::size_t k = 1; k < need; ++k) cp = (cp << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3F);
    return Char{cp, i, i + need};
}

// The characters of `text`, in order.
std::vector<Char> chars_of(std::string_view text) {
    std::vector<Char> out;
    for (std::size_t i = 0; i < text.size(); i = out.back().end) out.push_back(char_at(text, i));
    return out;
}

bool is_ascii_letter(std::uint32_t cp) {
    return (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z');
}

bool is_ascii_digit(std::uint32_t cp) {
    return cp >= '0' && cp <= '9';
}

// Choice 1: a character that belongs to a word.
bool is_word_char(std::uint32_t cp) {
    if (is_ascii_letter(cp) || is_ascii_digit(cp)) return true;
    if (cp <= 0x7F) return false;
    switch (cp) {
        case 0x2013:  // en dash
        case 0x2014:  // em dash
        case 0x2018:  // left single quotation mark
        case 0x2019:  // right single quotation mark
        case 0x201C:  // left double quotation mark
        case 0x201D:  // right double quotation mark
        case 0x2026:  // horizontal ellipsis
            return false;
        default:
            return true;
    }
}

// One word of a text: where its characters are in the text's list of characters.
struct Word {
    std::size_t first = 0;  // index of its first character
    std::size_t count = 0;  // how many characters it has
};

std::vector<Word> words_in(const std::vector<Char>& chars) {
    std::vector<Word> out;
    std::size_t i = 0;
    while (i < chars.size()) {
        if (!is_word_char(chars[i].cp)) {
            ++i;
            continue;
        }
        const std::size_t first = i;
        while (i < chars.size() && is_word_char(chars[i].cp)) ++i;
        out.push_back(Word{first, i - first});
    }
    return out;
}

std::string text_of(std::string_view text, const std::vector<Char>& chars, const Word& w) {
    const std::size_t begin = chars[w.first].begin;
    const std::size_t end = chars[w.first + w.count - 1].end;
    return std::string(text.substr(begin, end - begin));
}

bool is_line_break(std::uint32_t cp) {
    return cp == '\n' || cp == '\r';
}

// Choice 2: what may stand between the first word of a sentence and what begins the sentence.
// "Spaces" are taken to be the space and the tab.
bool may_open_sentence(std::uint32_t cp) {
    return cp == ' ' || cp == '\t' || cp == '"' || cp == 0x201C || cp == 0x2018 || cp == '(' || cp == '[';
}

// BRIEF-S7-07, choice 4: a mark some models write for bold or italic type, a heading, a quotation or
// a list. For whether a word begins a sentence or a quotation, it is passed over as if it were not
// there; it separates words as any other character does.
bool is_mark(std::uint32_t cp) {
    return cp == '*' || cp == '_' || cp == '`' || cp == '~' || cp == '#' || cp == '>' || cp == '-';
}

bool ends_sentence(std::uint32_t cp) {
    return cp == '.' || cp == '!' || cp == '?' || cp == ':';
}

// Whether the word starting at character `first` is the first word of a sentence: nothing but
// spaces, line breaks, opening quotation marks or brackets, and marks stands between it and the start
// of the text, a line break, or one of . ! ? and :.
bool begins_sentence(const std::vector<Char>& chars, std::size_t first) {
    std::size_t i = first;
    while (i > 0) {
        const std::uint32_t cp = chars[i - 1].cp;
        if (is_line_break(cp) || ends_sentence(cp)) return true;
        if (!may_open_sentence(cp) && !is_mark(cp)) return false;
        --i;
    }
    return true;
}

// Whether an opening quotation mark stands right before the word starting at character `first`, or
// before the marks right before it: U+201C, U+2018, or an ASCII '"' that is the first, third, fifth
// and so on in the text. `quotes_before[i]` is how many ASCII '"' stand before character i.
bool begins_quotation(const std::vector<Char>& chars, const std::vector<std::size_t>& quotes_before,
                      std::size_t first) {
    std::size_t i = first;
    while (i > 0 && is_mark(chars[i - 1].cp)) --i;
    if (i == 0) return false;
    const std::uint32_t cp = chars[i - 1].cp;
    if (cp == 0x201C || cp == 0x2018) return true;
    // The quotation mark itself is number quotes_before[i - 1] + 1: an opening one when that is odd.
    return cp == '"' && quotes_before[i - 1] % 2 == 0;
}

// A value's texts as the state feed writes it: an integer in digits, a boolean as true or false, a
// text as it is, a reference as its ID, and a list item by item.
void value_texts(const Value& v, std::vector<std::string>& out) {
    if (const auto* i = std::get_if<std::int64_t>(&v.data)) {
        out.push_back(std::to_string(*i));
    } else if (const auto* b = std::get_if<bool>(&v.data)) {
        out.push_back(*b ? "true" : "false");
    } else if (const auto* s = std::get_if<std::string>(&v.data)) {
        out.push_back(*s);
    } else if (const auto* r = std::get_if<Ref>(&v.data)) {
        out.push_back(r->id);
    } else if (const auto* list = std::get_if<List>(&v.data)) {
        for (const Value& item : *list) value_texts(item, out);
    }
}

// Calls `f` with each word of `text` (choice 1), in order, as a view into `text`. It reads the text
// once and copies nothing, since the check reads every text of the store each turn.
template <typename F>
void for_each_word(std::string_view text, F f) {
    std::size_t start = std::string_view::npos;  // where the word being read began
    std::size_t i = 0;
    while (i < text.size()) {
        const Char c = char_at(text, i);
        const bool in_word = is_word_char(c.cp);
        if (in_word && start == std::string_view::npos) start = i;
        if (!in_word && start != std::string_view::npos) {
            f(text.substr(start, i - start));
            start = std::string_view::npos;
        }
        i = c.end;
    }
    if (start != std::string_view::npos) f(text.substr(start));
}

// Where a checked word was found (choice 3).
struct Found {
    bool seen = false;          // in a value some player may see, a player's line or earlier narration
    bool storyteller = false;   // in a value no player may see
    bool recorded = false;      // in any value, the brief, a player's line or earlier narration
};

// The checked words, each with where it was found; looked up by a view, with no copy.
using FoundMap = std::map<std::string, Found, std::less<>>;

// What `found` holds for each word of `text` that is a checked word, in order.
void hits_in(FoundMap& found, std::string_view text, std::vector<Found*>& hits) {
    for_each_word(text, [&](std::string_view w) {
        const auto hit = found.find(w);
        if (hit != found.end()) hits.push_back(&hit->second);
    });
}

}  // namespace

std::vector<std::string> check_words(std::string_view text) {
    std::vector<std::string> out;
    for_each_word(text, [&out](std::string_view w) { out.emplace_back(w); });
    return out;
}

std::vector<std::string> checked_words(std::string_view narration) {
    const std::vector<Char> chars = chars_of(narration);
    std::vector<std::size_t> quotes_before(chars.size() + 1, 0);
    for (std::size_t i = 0; i < chars.size(); ++i) {
        quotes_before[i + 1] = quotes_before[i] + (chars[i].cp == '"' ? 1 : 0);
    }

    std::vector<std::string> out;
    for (const Word& w : words_in(chars)) {
        bool number = true;
        for (std::size_t i = w.first; i < w.first + w.count; ++i) number = number && is_ascii_digit(chars[i].cp);
        const std::uint32_t lead = chars[w.first].cp;
        const bool name = !number && w.count >= 2 && lead >= 'A' && lead <= 'Z' &&
                          !begins_sentence(chars, w.first) && !begins_quotation(chars, quotes_before, w.first);
        if (!number && !name) continue;
        std::string text = text_of(narration, chars, w);
        bool taken = false;
        for (const std::string& seen : out) taken = taken || seen == text;
        if (!taken) out.push_back(std::move(text));
    }
    return out;
}

std::vector<NarrationFlag> check_narration(const Game& game, const Store& store, std::string_view narration,
                                           std::string_view brief, const std::vector<std::string>& lines,
                                           const std::vector<std::string_view>& narrations) {
    const std::vector<std::string> checked = checked_words(narration);
    std::vector<NarrationFlag> flags;
    if (checked.empty()) return flags;

    FoundMap found;
    for (const std::string& w : checked) found.emplace(w, Found{});

    // Every value of every entity in the store. Who may see a value is asked only of a value that
    // holds a checked word, so that a large store costs little more than reading its texts once.
    std::vector<std::string> texts;
    std::vector<Found*> hits;
    for (const std::string& id : store.ids()) {
        const Entity* entity = store.find(id);
        if (entity == nullptr) continue;
        for (const auto& [name, value] : entity->values) {
            texts.clear();
            hits.clear();
            value_texts(value, texts);
            for (const std::string& t : texts) hits_in(found, t, hits);
            if (hits.empty()) continue;
            const bool seen = !viewers_of_value(game, store, *entity, name).empty();
            for (Found* f : hits) {
                f->recorded = true;
                if (seen) {
                    f->seen = true;
                } else {
                    f->storyteller = true;
                }
            }
        }
    }
    // The brief records a word but shows it to no player; a player's own line and earlier narration do
    // both.
    hits.clear();
    hits_in(found, brief, hits);
    for (Found* f : hits) f->recorded = true;
    hits.clear();
    for (const std::string& line : lines) hits_in(found, line, hits);
    for (const std::string_view earlier : narrations) hits_in(found, earlier, hits);
    for (Found* f : hits) {
        f->recorded = true;
        f->seen = true;
    }

    NarrationFlag leak{"possible_leak", {}};
    NarrationFlag unrecorded{"unrecorded", {}};
    for (const std::string& w : checked) {
        const Found& f = found.at(w);
        if (f.storyteller && !f.seen) {
            leak.words.push_back(w);
        } else if (!f.recorded) {
            unrecorded.words.push_back(w);
        }
    }
    if (!leak.words.empty()) flags.push_back(std::move(leak));
    if (!unrecorded.words.empty()) flags.push_back(std::move(unrecorded));
    return flags;
}

std::string told_line(int turn, const std::string& kind, const std::vector<std::string>& words) {
    std::string out = "Turn " + std::to_string(turn) + ": the narration check found words ";
    out += kind == "possible_leak" ? "that may reveal a secret: " : "recorded nowhere: ";
    for (std::size_t i = 0; i < words.size(); ++i) {
        if (i > 0) out += ", ";
        out += words[i];
    }
    return out;
}

}  // namespace engine::session_detail
